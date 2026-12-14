#include "HttpClient.h"

#include <curl/curl.h>

#include <mutex>

namespace orchard {

namespace {

struct CurlGlobalInit {
  CurlGlobalInit() { curl_global_init(CURL_GLOBAL_DEFAULT); }
  ~CurlGlobalInit() { curl_global_cleanup(); }
};

void ensureCurlInit() {
  static CurlGlobalInit instance;
}

/// One easy handle per thread, reset (not destroyed) for every request so its
/// connection cache survives: the playlist, init segment, license and media
/// segments then share sockets instead of paying a TLS handshake each. The
/// handle is destroyed with its thread, so a thread created per track cannot
/// leak sockets or file descriptors.
struct ThreadCurl {
  CURL* handle = nullptr;
  ThreadCurl() {
    ensureCurlInit();
    handle = curl_easy_init();
  }
  ~ThreadCurl() {
    if (handle) curl_easy_cleanup(handle);
  }
};

CURL* threadCurlHandle() {
  static thread_local ThreadCurl curl;
  return curl.handle;
}

/// Process-wide libcurl caches. A new worker thread is created for every
/// track/seek, so per-thread easy handles alone would pay a fresh DNS + TLS
/// handshake for every song. The share handle keeps the connection cache and
/// TLS session cache alive across those short-lived handles.
struct ShareLock {
  std::mutex mutex;
};

void shareLockCallback(CURL*, curl_lock_data, curl_lock_access, void* userdata) {
  static_cast<ShareLock*>(userdata)->mutex.lock();
}

void shareUnlockCallback(CURL*, curl_lock_data, void* userdata) {
  static_cast<ShareLock*>(userdata)->mutex.unlock();
}

CURLSH* sharedCurlShare() {
  static CURLSH* share = [] {
    ensureCurlInit();
    CURLSH* s = curl_share_init();
    if (!s) return s;
    // Deliberately process-lifetime: detached workers may still be unwinding
    // while the application exits; the OS reclaims this tiny object.
    auto* lock = new ShareLock;
    curl_share_setopt(s, CURLSHOPT_USERDATA, lock);
    curl_share_setopt(s, CURLSHOPT_LOCKFUNC, &shareLockCallback);
    curl_share_setopt(s, CURLSHOPT_UNLOCKFUNC, &shareUnlockCallback);
    curl_share_setopt(s, CURLSHOPT_SHARE, CURL_LOCK_DATA_CONNECT);
    curl_share_setopt(s, CURLSHOPT_SHARE, CURL_LOCK_DATA_DNS);
    curl_share_setopt(s, CURLSHOPT_SHARE, CURL_LOCK_DATA_SSL_SESSION);
    return s;
  }();
  return share;
}

size_t writeCallback(char* ptr, size_t size, size_t nmemb, void* userdata) {
  auto* buf = static_cast<std::vector<uint8_t>*>(userdata);
  const size_t bytes = size * nmemb;
  buf->insert(buf->end(), reinterpret_cast<const uint8_t*>(ptr),
              reinterpret_cast<const uint8_t*>(ptr) + bytes);
  return bytes;
}

int progressCallback(void* clientp, curl_off_t, curl_off_t, curl_off_t, curl_off_t) {
  const auto* cancel = static_cast<const std::atomic<bool>*>(clientp);
  return (cancel && cancel->load(std::memory_order_relaxed)) ? 1 : 0;
}

HttpResponse performRequest(const std::string& url,
                            const std::string& method,
                            const std::string* postBody,
                            const HttpClient::HeaderList& headers,
                            const std::atomic<bool>* cancelFlag,
                            bool hasRange,
                            uint64_t rangeOffset,
                            uint64_t rangeLength) {
  ensureCurlInit();
  HttpResponse resp;

  CURL* curl = threadCurlHandle();
  if (!curl) {
    resp.error = "curl_easy_init failed";
    return resp;
  }
  // Keeps the connection cache but clears every per-request option.
  curl_easy_reset(curl);
  if (CURLSH* share = sharedCurlShare()) {
    curl_easy_setopt(curl, CURLOPT_SHARE, share);
  }

  curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
  curl_easy_setopt(curl, CURLOPT_TCP_KEEPALIVE, 1L);
  curl_easy_setopt(curl, CURLOPT_MAXCONNECTS, 8L);
  curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
  // A stalled request must not keep a cancelled playback worker alive for
  // long: the cancellation callback aborts it. The total timeout is only the
  // last resort for a server that never answers, so it is generous enough for
  // a slow mobile link; low-speed detection aborts a truly dead transfer much
  // sooner. The old 12 s cap turned a short Wi-Fi drop in the middle of a
  // song into a failed segment and stopped playback.
  curl_easy_setopt(curl, CURLOPT_TIMEOUT, 20L);
  curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 8L);
  curl_easy_setopt(curl, CURLOPT_LOW_SPEED_LIMIT, 1L);
  curl_easy_setopt(curl, CURLOPT_LOW_SPEED_TIME, 10L);
  curl_easy_setopt(curl, CURLOPT_ACCEPT_ENCODING, "");
  curl_easy_setopt(curl, CURLOPT_USERAGENT,
                   "Mozilla/5.0 (X11; Linux x86_64) AppleWebKit/537.36 "
                   "(KHTML, like Gecko) Chrome/130.0.0.0 Safari/537.36");
  curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, writeCallback);
  curl_easy_setopt(curl, CURLOPT_WRITEDATA, &resp.body);

  if (cancelFlag) {
    curl_easy_setopt(curl, CURLOPT_NOPROGRESS, 0L);
    curl_easy_setopt(curl, CURLOPT_XFERINFOFUNCTION, progressCallback);
    curl_easy_setopt(curl, CURLOPT_XFERINFODATA, const_cast<std::atomic<bool>*>(cancelFlag));
  }

  std::string rangeStr;
  if (hasRange && rangeLength > 0) {
    rangeStr = std::to_string(rangeOffset) + "-" + std::to_string(rangeOffset + rangeLength - 1);
    curl_easy_setopt(curl, CURLOPT_RANGE, rangeStr.c_str());
  }

  struct curl_slist* headerList = nullptr;
  for (const auto& [k, v] : headers) {
    const std::string line = k + ": " + v;
    headerList = curl_slist_append(headerList, line.c_str());
  }
  if (headerList) {
    curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headerList);
  }

  if (postBody) {
    // POST is curl's own mode; PUT and PATCH need an explicit method so the
    // body is still sent with the right verb.
    if (method == "POST") {
      curl_easy_setopt(curl, CURLOPT_POST, 1L);
    } else {
      curl_easy_setopt(curl, CURLOPT_CUSTOMREQUEST, method.c_str());
    }
    curl_easy_setopt(curl, CURLOPT_POSTFIELDS, postBody->c_str());
    curl_easy_setopt(curl, CURLOPT_POSTFIELDSIZE, static_cast<long>(postBody->size()));
  } else if (method != "GET") {
    curl_easy_setopt(curl, CURLOPT_CUSTOMREQUEST, method.c_str());
  }

  const CURLcode rc = curl_easy_perform(curl);
  curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &resp.statusCode);
  if (rc != CURLE_OK) {
    resp.error = curl_easy_strerror(rc);
  }

  if (headerList) curl_slist_free_all(headerList);
  return resp;
}

}  // namespace

HttpResponse HttpClient::get(const std::string& url,
                             const HeaderList& headers,
                             const std::atomic<bool>* cancelFlag,
                             bool hasRange,
                             uint64_t rangeOffset,
                             uint64_t rangeLength) {
  return performRequest(url, "GET", nullptr, headers, cancelFlag, hasRange, rangeOffset,
                        rangeLength);
}

HttpResponse HttpClient::postJson(const std::string& url,
                                  const std::string& jsonBody,
                                  const HeaderList& headers,
                                  const std::atomic<bool>* cancelFlag) {
  return performRequest(url, "POST", &jsonBody, headers, cancelFlag, false, 0, 0);
}

HttpResponse HttpClient::putJson(const std::string& url,
                                 const std::string& jsonBody,
                                 const HeaderList& headers,
                                 const std::atomic<bool>* cancelFlag) {
  return performRequest(url, "PUT", &jsonBody, headers, cancelFlag, false, 0, 0);
}

HttpResponse HttpClient::del(const std::string& url,
                             const HeaderList& headers,
                             const std::atomic<bool>* cancelFlag) {
  return performRequest(url, "DELETE", nullptr, headers, cancelFlag, false, 0, 0);
}

}  // namespace orchard

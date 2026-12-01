#include "HttpClient.h"

#include <curl/curl.h>

namespace orchard {

namespace {

struct CurlGlobalInit {
  CurlGlobalInit() { curl_global_init(CURL_GLOBAL_DEFAULT); }
  // Handles are intentionally kept for the lifetime of each thread: libcurl
  // reuses their connection cache (TLS session, DNS, keep-alive), which is what
  // turns a track start from six handshakes into reused sockets. Tearing a
  // handle down here would invalidate connections still held by worker threads.
  ~CurlGlobalInit() = default;
};

void ensureCurlInit() {
  static CurlGlobalInit instance;
}

/// One easy handle per thread, reset (not destroyed) for every request. The
/// handle keeps its connection cache, so the playlist, init segment, license
/// and media segments share sockets instead of paying a TLS handshake each.
CURL* threadCurlHandle() {
  static thread_local CURL* handle = curl_easy_init();
  return handle;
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

  curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
  curl_easy_setopt(curl, CURLOPT_TCP_KEEPALIVE, 1L);
  curl_easy_setopt(curl, CURLOPT_MAXCONNECTS, 8L);
  curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
  // A stalled request must not keep a cancelled playback worker alive for
  // long: the UI joins that worker when the user switches tracks.
  curl_easy_setopt(curl, CURLOPT_TIMEOUT, 12L);
  curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 5L);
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
    curl_easy_setopt(curl, CURLOPT_POST, 1L);
    curl_easy_setopt(curl, CURLOPT_POSTFIELDS, postBody->c_str());
    curl_easy_setopt(curl, CURLOPT_POSTFIELDSIZE, static_cast<long>(postBody->size()));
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
  return performRequest(url, nullptr, headers, cancelFlag, hasRange, rangeOffset, rangeLength);
}

HttpResponse HttpClient::postJson(const std::string& url,
                                  const std::string& jsonBody,
                                  const HeaderList& headers,
                                  const std::atomic<bool>* cancelFlag) {
  return performRequest(url, &jsonBody, headers, cancelFlag, false, 0, 0);
}

}  // namespace orchard

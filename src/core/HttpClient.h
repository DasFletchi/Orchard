#pragma once

#include <atomic>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace orchard {

struct HttpResponse {
  long statusCode = 0;
  std::vector<uint8_t> body;
  std::string error;

  bool ok() const { return error.empty() && statusCode >= 200 && statusCode < 300; }
  std::string text() const {
    return std::string(reinterpret_cast<const char*>(body.data()), body.size());
  }
};

/**
 * Thread-safe libcurl helper supporting cancellation, custom headers, byte ranges, and JSON POST.
 */
class HttpClient {
 public:
  using HeaderList = std::vector<std::pair<std::string, std::string>>;

  static HttpResponse get(const std::string& url,
                          const HeaderList& headers = {},
                          const std::atomic<bool>* cancelFlag = nullptr,
                          bool hasRange = false,
                          uint64_t rangeOffset = 0,
                          uint64_t rangeLength = 0);

  static HttpResponse postJson(const std::string& url,
                               const std::string& jsonBody,
                               const HeaderList& headers = {},
                               const std::atomic<bool>* cancelFlag = nullptr);

  static HttpResponse putJson(const std::string& url,
                              const std::string& jsonBody,
                              const HeaderList& headers = {},
                              const std::atomic<bool>* cancelFlag = nullptr);

  static HttpResponse del(const std::string& url,
                          const HeaderList& headers = {},
                          const std::atomic<bool>* cancelFlag = nullptr);
};

}  // namespace orchard

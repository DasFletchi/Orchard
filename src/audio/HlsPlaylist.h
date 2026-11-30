#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace orchard {

struct HlsSegment {
  std::string url;
  double durationSec = 0.0;
  bool hasByteRange = false;
  uint64_t byteOffset = 0;
  uint64_t byteLength = 0;
};

struct HlsKeyInfo {
  std::string keyFormat;
  std::string uri;
  std::vector<uint8_t> psshBox;
};

struct HlsMediaPlaylist {
  std::string initUrl;
  bool initHasByteRange = false;
  uint64_t initByteOffset = 0;
  uint64_t initByteLength = 0;
  double totalDurationSec = 0.0;
  std::vector<HlsKeyInfo> widevineKeys;
  std::vector<HlsSegment> segments;
};

/**
 * Minimal HLS m3u8 parser tailored for Apple Music master and media playlists.
 */
class HlsPlaylist {
 public:
  /// Picks the best AAC / audio stream URL from an HLS master playlist, or returns
  /// empty if the input is already a media playlist. Optionally reports the
  /// selected variant's BANDWIDTH so the UI can name the real bitrate.
  static std::string selectBestVariantUrl(const std::string& m3u8Text,
                                          const std::string& baseUrl,
                                          int* bandwidthOut = nullptr);

  static HlsMediaPlaylist parseMediaPlaylist(const std::string& m3u8Text,
                                             const std::string& baseUrl);

  static std::string resolveUrl(const std::string& baseUrl, const std::string& ref);
};

}  // namespace orchard

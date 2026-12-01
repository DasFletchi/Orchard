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
  /// True for a CENC key that names no key system (`METHOD=ISO-23001-7` or
  /// `SAMPLE-AES-CTR` without KEYFORMAT). Web playback often signals its
  /// Widevine asset that way; FairPlay always names its KEYFORMAT.
  bool untyped = false;
};

struct HlsMediaPlaylist {
  std::string initUrl;
  bool initHasByteRange = false;
  uint64_t initByteOffset = 0;
  uint64_t initByteLength = 0;
  double totalDurationSec = 0.0;
  std::vector<HlsKeyInfo> widevineKeys;
  /// `METHOD=ISO-23001-7`/`SAMPLE-AES-CTR` keys without a KEYFORMAT. Only
  /// usable when the init segment says `cenc`, never for a `cbcs` stream.
  std::vector<HlsKeyInfo> untypedKeys;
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

  /// Collects every Widevine `#EXT-X-KEY` / `#EXT-X-SESSION-KEY` entry of a
  /// master or media playlist. Apple puts the PSSH of a track into the master's
  /// session key, so parsing only the media playlist loses it.
  static std::vector<HlsKeyInfo> parseWidevineKeys(const std::string& m3u8Text);

  /// Collects CENC keys that carry no KEYFORMAT. Apple's web playback uses
  /// these for Widevine, but they are ambiguous until the init segment proves
  /// the `cenc` scheme, so they are kept apart from `widevineKeys`.
  static std::vector<HlsKeyInfo> parseUntypedKeys(const std::string& m3u8Text);

  /// Wraps a 16-byte KID into the 52-byte Widevine PSSH box MusicKit uses.
  /// Lets playback start when the stream carries the key only in `tenc`.
  static std::vector<uint8_t> psshFromKeyId(const std::vector<uint8_t>& keyId);

  /// Base64 payload Apple expects in the `uri` of a license request. The
  /// playlist names its key as `data:…;base64,<payload>` or `skd://<payload>`;
  /// the web player sends that payload itself, prefixed with `data:;base64,`.
  static std::string keyUriPayload(const std::string& uri);

  static std::string resolveUrl(const std::string& baseUrl, const std::string& ref);
};

}  // namespace orchard

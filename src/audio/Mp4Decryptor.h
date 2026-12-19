#pragma once

#include <atomic>
#include <cstdint>
#include <string>
#include <vector>

#include "WidevineCdmHost.h"

namespace orchard {

struct Mp4InitInfo {
  uint32_t timescale = 44100;
  uint32_t sampleRate = 44100;
  uint16_t channelCount = 2;
  uint32_t defaultSampleDuration = 1024;
  uint32_t defaultSampleSize = 0;

  /// Raw AudioSpecificConfig extracted from `esds` (used as GStreamer `codec_data`).
  std::vector<uint8_t> audioSpecificConfig;

  /// Widevine PSSH box extracted from `moov` (empty if provided via HLS playlist instead).
  std::vector<uint8_t> widevinePssh;

  WidevineCdmHost::Scheme scheme = WidevineCdmHost::Scheme::Unencrypted;
  uint8_t defaultPerSampleIvSize = 0;
  std::vector<uint8_t> defaultKeyId;
  std::vector<uint8_t> defaultConstantIv;
  uint32_t cryptByteBlock = 1;
  uint32_t skipByteBlock = 9;
};

struct DecryptedAudioFrame {
  std::vector<uint8_t> data;
  uint64_t ptsNs = 0;
  uint64_t durationNs = 0;
};

/**
 * Parses Apple Music CMAF / fMP4 initialization and media segments,
 * feeding encrypted audio samples through `WidevineCdmHost::decryptSample`.
 */
class Mp4Decryptor {
 public:
  static bool parseInitSegment(const uint8_t* data,
                               size_t size,
                               Mp4InitInfo* outInfo,
                               std::string* errorOut = nullptr);

  /// Decrypts all samples of a media segment. `keyMissingOut` is set when the
  /// CDM lacks a usable key, so the caller can renew the licence and retry.
  static bool decryptMediaSegment(const uint8_t* data,
                                  size_t size,
                                  const Mp4InitInfo& initInfo,
                                  WidevineCdmHost& cdm,
                                  std::vector<DecryptedAudioFrame>* outFrames,
                                  std::string* errorOut = nullptr,
                                  const std::atomic<bool>* cancel = nullptr,
                                  bool* keyMissingOut = nullptr);
};

}  // namespace orchard

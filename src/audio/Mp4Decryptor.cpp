#include "Mp4Decryptor.h"

#include <algorithm>
#include <cstring>

namespace orchard {

namespace {

inline uint16_t readU16(const uint8_t* p) {
  return (static_cast<uint16_t>(p[0]) << 8) | p[1];
}

inline uint32_t readU32(const uint8_t* p) {
  return (static_cast<uint32_t>(p[0]) << 24) | (static_cast<uint32_t>(p[1]) << 16) |
         (static_cast<uint32_t>(p[2]) << 8) | p[3];
}

inline int32_t readI32(const uint8_t* p) {
  return static_cast<int32_t>(readU32(p));
}

inline uint64_t readU64(const uint8_t* p) {
  return (static_cast<uint64_t>(readU32(p)) << 32) | readU32(p + 4);
}

inline uint32_t fourcc(const char s[5]) {
  return (static_cast<uint32_t>(static_cast<uint8_t>(s[0])) << 24) |
         (static_cast<uint32_t>(static_cast<uint8_t>(s[1])) << 16) |
         (static_cast<uint32_t>(static_cast<uint8_t>(s[2])) << 8) |
         static_cast<uint32_t>(static_cast<uint8_t>(s[3]));
}

struct BoxSlice {
  uint32_t type = 0;
  size_t boxOffset = 0;
  size_t boxSize = 0;
  const uint8_t* payload = nullptr;
  size_t payloadSize = 0;
};

template <typename Fn>
void iterateBoxes(const uint8_t* base, size_t baseOffset, size_t len, Fn&& cb) {
  size_t pos = 0;
  while (pos + 8 <= len) {
    uint64_t boxSize = readU32(base + pos);
    const uint32_t boxType = readU32(base + pos + 4);
    size_t headerSize = 8;
    if (boxSize == 1) {
      if (pos + 16 > len) break;
      boxSize = readU64(base + pos + 8);
      headerSize = 16;
    } else if (boxSize == 0) {
      boxSize = len - pos;
    }
    if (boxSize < headerSize || pos + boxSize > len) break;

    BoxSlice slice;
    slice.type = boxType;
    slice.boxOffset = baseOffset + pos;
    slice.boxSize = static_cast<size_t>(boxSize);
    slice.payload = base + pos + headerSize;
    slice.payloadSize = static_cast<size_t>(boxSize) - headerSize;
    cb(slice);

    pos += static_cast<size_t>(boxSize);
  }
}

bool isWidevineSystemId(const uint8_t* p) {
  static constexpr uint8_t kWidevineUuid[16] = {
      0xed, 0xef, 0x8b, 0xa9, 0x79, 0xd6, 0x4a, 0xce,
      0xa3, 0xc8, 0x27, 0xdc, 0xd5, 0x1d, 0x21, 0xed};
  return std::memcmp(p, kWidevineUuid, 16) == 0;
}

void parseEsds(const uint8_t* data, size_t len, Mp4InitInfo* out) {
  // FullBox (4 bytes version+flags) followed by MP4 ES_Descriptor tags.
  if (len < 6) return;
  size_t pos = 4;

  auto readDescLen = [&](size_t& p) -> uint32_t {
    uint32_t val = 0;
    for (int i = 0; i < 4 && p < len; ++i) {
      uint8_t b = data[p++];
      val = (val << 7) | (b & 0x7f);
      if ((b & 0x80) == 0) break;
    }
    return val;
  };

  while (pos + 2 <= len) {
    const uint8_t tag = data[pos++];
    const uint32_t dlen = readDescLen(pos);
    if (pos + dlen > len) break;
    if (tag == 0x03) {
      // ES_Descriptor: skip 2-byte ES_ID + 1-byte flags (+ optional fields)
      if (dlen < 3) break;
      const uint8_t flags = data[pos + 2];
      pos += 3;
      if (flags & 0x80) pos += 2;
      if (flags & 0x40) {
        if (pos < len) pos += 1 + data[pos];
      }
      if (flags & 0x20) pos += 2;
      continue;
    }
    if (tag == 0x04) {
      // DecoderConfigDescriptor: skip 13 bytes fixed header, recurse into child descriptors
      if (dlen < 13) break;
      pos += 13;
      continue;
    }
    if (tag == 0x05) {
      // DecoderSpecificInfo = AudioSpecificConfig
      out->audioSpecificConfig.assign(data + pos, data + pos + dlen);
      return;
    }
    pos += dlen;
  }
}

void parseTenc(const uint8_t* data, size_t len, Mp4InitInfo* out) {
  if (len < 24) return;
  const uint8_t version = data[0];
  const uint8_t cryptSkip = data[5];
  if (version >= 1) {
    out->cryptByteBlock = (cryptSkip >> 4) & 0x0f;
    out->skipByteBlock = cryptSkip & 0x0f;
  }
  const uint8_t isProtected = data[6];
  out->defaultPerSampleIvSize = data[7];
  out->defaultKeyId.assign(data + 8, data + 24);
  if (isProtected != 0 && out->scheme == WidevineCdmHost::Scheme::Unencrypted) {
    out->scheme = WidevineCdmHost::Scheme::Cenc;
  }
  if (out->defaultPerSampleIvSize == 0 && len >= 25) {
    const uint8_t constIvSize = data[24];
    if (static_cast<size_t>(25) + constIvSize <= len) {
      out->defaultConstantIv.assign(data + 25, data + 25 + constIvSize);
    }
  }
}

void parseSinf(const uint8_t* data, size_t len, Mp4InitInfo* out) {
  iterateBoxes(data, 0, len, [&](const BoxSlice& b) {
    if (b.type == fourcc("schm") && b.payloadSize >= 12) {
      const uint32_t schemeType = readU32(b.payload + 4);
      if (schemeType == fourcc("cbcs")) {
        out->scheme = WidevineCdmHost::Scheme::Cbcs;
      } else if (schemeType == fourcc("cenc")) {
        out->scheme = WidevineCdmHost::Scheme::Cenc;
      }
    } else if (b.type == fourcc("schi")) {
      iterateBoxes(b.payload, 0, b.payloadSize, [&](const BoxSlice& sb) {
        if (sb.type == fourcc("tenc")) {
          parseTenc(sb.payload, sb.payloadSize, out);
        }
      });
    }
  });
}

void parseAudioSampleEntry(const uint8_t* data, size_t len, Mp4InitInfo* out) {
  // AudioSampleEntry header is 28 bytes after the box header.
  if (len < 28) return;
  out->channelCount = readU16(data + 16);
  out->sampleRate = readU32(data + 24) >> 16;
  iterateBoxes(data + 28, 0, len - 28, [&](const BoxSlice& b) {
    if (b.type == fourcc("esds")) {
      parseEsds(b.payload, b.payloadSize, out);
    } else if (b.type == fourcc("sinf")) {
      parseSinf(b.payload, b.payloadSize, out);
    }
  });
}

void parseMoovRecursive(const uint8_t* data, size_t baseOffset, size_t len, Mp4InitInfo* out) {
  iterateBoxes(data, baseOffset, len, [&](const BoxSlice& b) {
    if (b.type == fourcc("pssh") && b.payloadSize >= 20) {
      if (isWidevineSystemId(b.payload + 4)) {
        out->widevinePssh.assign(data + (b.boxOffset - baseOffset),
                                 data + (b.boxOffset - baseOffset) + b.boxSize);
      }
    } else if (b.type == fourcc("mdhd") && b.payloadSize >= 20) {
      const uint8_t version = b.payload[0];
      if (version == 0 && b.payloadSize >= 16) {
        out->timescale = readU32(b.payload + 12);
      } else if (version == 1 && b.payloadSize >= 24) {
        out->timescale = readU32(b.payload + 20);
      }
    } else if (b.type == fourcc("trex") && b.payloadSize >= 24) {
      out->defaultSampleDuration = readU32(b.payload + 12);
      out->defaultSampleSize = readU32(b.payload + 16);
    } else if (b.type == fourcc("stsd") && b.payloadSize >= 8) {
      iterateBoxes(b.payload + 8, 0, b.payloadSize - 8, [&](const BoxSlice& entry) {
        if (entry.type == fourcc("mp4a") || entry.type == fourcc("enca")) {
          parseAudioSampleEntry(entry.payload, entry.payloadSize, out);
        }
      });
    } else if (b.type == fourcc("trak") || b.type == fourcc("mdia") ||
               b.type == fourcc("minf") || b.type == fourcc("stbl") ||
               b.type == fourcc("mvex")) {
      parseMoovRecursive(b.payload, b.boxOffset + (b.boxSize - b.payloadSize), b.payloadSize, out);
    }
  });
}

struct ParsedSencSample {
  std::vector<uint8_t> iv;
  std::vector<WidevineCdmHost::Subsample> subsamples;
};

struct TrunSample {
  uint32_t duration = 0;
  uint32_t size = 0;
};

struct TrafData {
  bool hasDataOffset = false;
  int32_t dataOffset = 0;
  bool defaultBaseIsMoof = false;
  uint64_t baseDataOffset = 0;
  bool hasBaseDataOffset = false;
  uint32_t defaultSampleDuration = 0;
  uint32_t defaultSampleSize = 0;
  uint64_t baseDecodeTime = 0;
  std::vector<TrunSample> samples;
  std::vector<ParsedSencSample> sencSamples;
};

void parseSenc(const uint8_t* data,
               size_t len,
               uint8_t ivSize,
               std::vector<ParsedSencSample>* out) {
  if (len < 8) return;
  const uint32_t flags = readU32(data) & 0x00ffffff;
  const uint32_t sampleCount = readU32(data + 4);
  const bool hasSubsamples = (flags & 0x02) != 0;
  size_t pos = 8;

  out->clear();
  out->reserve(sampleCount);
  for (uint32_t i = 0; i < sampleCount; ++i) {
    ParsedSencSample s;
    if (ivSize > 0) {
      if (pos + ivSize > len) break;
      s.iv.assign(data + pos, data + pos + ivSize);
      pos += ivSize;
    }
    if (hasSubsamples) {
      if (pos + 2 > len) break;
      const uint16_t subCount = readU16(data + pos);
      pos += 2;
      s.subsamples.reserve(subCount);
      for (uint16_t j = 0; j < subCount; ++j) {
        if (pos + 6 > len) break;
        WidevineCdmHost::Subsample sub;
        sub.clearBytes = readU16(data + pos);
        sub.cipherBytes = readU32(data + pos + 2);
        s.subsamples.push_back(sub);
        pos += 6;
      }
    }
    out->push_back(std::move(s));
  }
}

void parseTrun(const uint8_t* data, size_t len, const TrafData& trafDefaults, TrafData* traf) {
  if (len < 8) return;
  const uint32_t flags = readU32(data) & 0x00ffffff;
  const uint32_t sampleCount = readU32(data + 4);
  size_t pos = 8;

  if (flags & 0x0001) {
    if (pos + 4 > len) return;
    traf->hasDataOffset = true;
    traf->dataOffset = readI32(data + pos);
    pos += 4;
  }
  if (flags & 0x0004) pos += 4;  // first_sample_flags

  const bool hasDuration = (flags & 0x0100) != 0;
  const bool hasSize = (flags & 0x0200) != 0;
  const bool hasFlags = (flags & 0x0400) != 0;
  const bool hasCts = (flags & 0x0800) != 0;

  traf->samples.reserve(sampleCount);
  for (uint32_t i = 0; i < sampleCount; ++i) {
    TrunSample s;
    s.duration = trafDefaults.defaultSampleDuration;
    s.size = trafDefaults.defaultSampleSize;
    if (hasDuration) {
      if (pos + 4 > len) break;
      s.duration = readU32(data + pos);
      pos += 4;
    }
    if (hasSize) {
      if (pos + 4 > len) break;
      s.size = readU32(data + pos);
      pos += 4;
    }
    if (hasFlags) pos += 4;
    if (hasCts) pos += 4;
    traf->samples.push_back(s);
  }
}

}  // namespace

bool Mp4Decryptor::parseInitSegment(const uint8_t* data,
                                    size_t size,
                                    Mp4InitInfo* outInfo,
                                    std::string* errorOut) {
  if (!data || size == 0 || !outInfo) {
    if (errorOut) *errorOut = "Empty init segment";
    return false;
  }

  bool foundMoov = false;
  iterateBoxes(data, 0, size, [&](const BoxSlice& b) {
    if (b.type == fourcc("moov")) {
      foundMoov = true;
      parseMoovRecursive(b.payload, b.boxOffset + (b.boxSize - b.payloadSize), b.payloadSize, outInfo);
    }
  });

  if (!foundMoov) {
    if (errorOut) *errorOut = "Missing moov box in init segment";
    return false;
  }

  // Some packagers emit `pssh` next to `moov` rather than inside it.
  if (outInfo->widevinePssh.empty()) {
    iterateBoxes(data, 0, size, [&](const BoxSlice& b) {
      if (b.type == fourcc("pssh") && b.payloadSize >= 24 && isWidevineSystemId(b.payload + 4)) {
        outInfo->widevinePssh.assign(data + b.boxOffset, data + b.boxOffset + b.boxSize);
      }
    });
  }
  return true;
}

bool Mp4Decryptor::decryptMediaSegment(const uint8_t* data,
                                       size_t size,
                                       const Mp4InitInfo& initInfo,
                                       WidevineCdmHost& cdm,
                                       std::vector<DecryptedAudioFrame>* outFrames,
                                       std::string* errorOut,
                                       const std::atomic<bool>* cancel,
                                       bool* keyMissingOut) {
  if (keyMissingOut) *keyMissingOut = false;
  if (!data || size == 0 || !outFrames) {
    if (errorOut) *errorOut = "Empty media segment";
    return false;
  }

  outFrames->clear();
  const uint32_t timescale = initInfo.timescale > 0 ? initInfo.timescale : 44100;

  std::vector<BoxSlice> topBoxes;
  iterateBoxes(data, 0, size, [&](const BoxSlice& b) { topBoxes.push_back(b); });

  for (size_t idx = 0; idx < topBoxes.size(); ++idx) {
    const auto& box = topBoxes[idx];
    if (box.type != fourcc("moof")) continue;

    TrafData traf;
    traf.defaultSampleDuration = initInfo.defaultSampleDuration;
    traf.defaultSampleSize = initInfo.defaultSampleSize;

    iterateBoxes(box.payload, 0, box.payloadSize, [&](const BoxSlice& child) {
      if (child.type != fourcc("traf")) return;
      iterateBoxes(child.payload, 0, child.payloadSize, [&](const BoxSlice& tb) {
        if (tb.type == fourcc("tfhd") && tb.payloadSize >= 8) {
          const uint32_t flags = readU32(tb.payload) & 0x00ffffff;
          traf.defaultBaseIsMoof = (flags & 0x020000) != 0;
          size_t pos = 8;
          if (flags & 0x01 && pos + 8 <= tb.payloadSize) {
            traf.hasBaseDataOffset = true;
            traf.baseDataOffset = readU64(tb.payload + pos);
            pos += 8;
          }
          if (flags & 0x02) pos += 4;  // sample_description_index
          if (flags & 0x08 && pos + 4 <= tb.payloadSize) {
            traf.defaultSampleDuration = readU32(tb.payload + pos);
            pos += 4;
          }
          if (flags & 0x10 && pos + 4 <= tb.payloadSize) {
            traf.defaultSampleSize = readU32(tb.payload + pos);
            pos += 4;
          }
        } else if (tb.type == fourcc("tfdt") && tb.payloadSize >= 8) {
          const uint8_t version = tb.payload[0];
          if (version == 1 && tb.payloadSize >= 12) {
            traf.baseDecodeTime = readU64(tb.payload + 4);
          } else {
            traf.baseDecodeTime = readU32(tb.payload + 4);
          }
        } else if (tb.type == fourcc("trun")) {
          parseTrun(tb.payload, tb.payloadSize, traf, &traf);
        } else if (tb.type == fourcc("senc")) {
          parseSenc(tb.payload, tb.payloadSize, initInfo.defaultPerSampleIvSize, &traf.sencSamples);
        }
      });
    });

    size_t samplePos = 0;
    if (traf.hasBaseDataOffset) {
      samplePos = static_cast<size_t>(traf.baseDataOffset) +
                  (traf.hasDataOffset ? traf.dataOffset : 0);
    } else if (traf.defaultBaseIsMoof || traf.hasDataOffset) {
      samplePos = box.boxOffset + static_cast<size_t>(traf.dataOffset);
    } else if (idx + 1 < topBoxes.size() && topBoxes[idx + 1].type == fourcc("mdat")) {
      samplePos = topBoxes[idx + 1].boxOffset +
                  (topBoxes[idx + 1].boxSize - topBoxes[idx + 1].payloadSize);
    }

    uint64_t decodeTicks = traf.baseDecodeTime;
    for (size_t sIdx = 0; sIdx < traf.samples.size(); ++sIdx) {
      // A track switch/seek must not leave the new worker waiting behind the
      // old worker's whole 430-frame CDM loop. Check between samples so the
      // CDM mutex is released immediately when the generation is cancelled.
      if (cancel && cancel->load(std::memory_order_relaxed)) {
        if (errorOut) *errorOut = "cancelled";
        return false;
      }
      const auto& samp = traf.samples[sIdx];
      if (samplePos + samp.size > size) {
        if (errorOut) *errorOut = "Sample exceeds media segment bounds";
        return false;
      }

      std::vector<uint8_t> iv = initInfo.defaultConstantIv;
      std::vector<WidevineCdmHost::Subsample> subsamples;
      if (sIdx < traf.sencSamples.size()) {
        if (!traf.sencSamples[sIdx].iv.empty()) {
          iv = traf.sencSamples[sIdx].iv;
        }
        subsamples = traf.sencSamples[sIdx].subsamples;
      }
      if (iv.size() == 8) {
        iv.resize(16, 0);
      }
      if (subsamples.empty() && initInfo.scheme != WidevineCdmHost::Scheme::Unencrypted) {
        subsamples.push_back({0, samp.size});
      }

      const uint64_t ptsNs = (decodeTicks * 1000000000ULL) / timescale;
      const uint64_t durNs = (static_cast<uint64_t>(samp.duration) * 1000000000ULL) / timescale;

      std::vector<uint8_t> plain;
      bool keyMissing = false;
      if (!cdm.decryptSample(data + samplePos, samp.size, initInfo.scheme, initInfo.defaultKeyId, iv,
                             subsamples, initInfo.cryptByteBlock, initInfo.skipByteBlock,
                             static_cast<int64_t>(ptsNs / 1000ULL), &plain, errorOut,
                             &keyMissing)) {
        if (keyMissingOut) *keyMissingOut = keyMissing;
        return false;
      }

      outFrames->push_back({std::move(plain), ptsNs, durNs});
      samplePos += samp.size;
      decodeTicks += samp.duration;
    }
  }
  return true;
}

}  // namespace orchard

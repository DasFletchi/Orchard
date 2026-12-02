#include "HlsPlaylist.h"

#include <QByteArray>
#include <QUrl>

#include <algorithm>
#include <locale>
#include <sstream>

namespace orchard {

namespace {

std::string trim(std::string s) {
  while (!s.empty() && (s.back() == '\r' || s.back() == '\n' || s.back() == ' ' || s.back() == '\t'))
    s.pop_back();
  size_t i = 0;
  while (i < s.size() && (s[i] == ' ' || s[i] == '\t')) ++i;
  return s.substr(i);
}

std::string extractAttr(const std::string& line, const std::string& key) {
  const std::string needle = key + "=";
  size_t pos = line.find(needle);
  while (pos != std::string::npos) {
    if (pos == 0 || line[pos - 1] == ',' || line[pos - 1] == ':' || line[pos - 1] == ' ') break;
    pos = line.find(needle, pos + 1);
  }
  if (pos == std::string::npos) return {};
  pos += needle.size();
  if (pos < line.size() && line[pos] == '"') {
    ++pos;
    const size_t end = line.find('"', pos);
    return end == std::string::npos ? line.substr(pos) : line.substr(pos, end - pos);
  }
  const size_t end = line.find(',', pos);
  return end == std::string::npos ? line.substr(pos) : line.substr(pos, end - pos);
}

bool parseByteRange(const std::string& val, uint64_t& lastEnd, uint64_t* offset, uint64_t* len) {
  const size_t at = val.find('@');
  if (at == std::string::npos) {
    *len = std::stoull(val);
    *offset = lastEnd;
  } else {
    *len = std::stoull(val.substr(0, at));
    *offset = std::stoull(val.substr(at + 1));
  }
  lastEnd = *offset + *len;
  return true;
}

std::vector<uint8_t> decodeWidevineKeyUri(const std::string& uri) {
  const std::string b64 = HlsPlaylist::keyUriPayload(uri);
  if (b64.empty()) return {};
  const QByteArray raw = QByteArray::fromBase64(QByteArray::fromStdString(b64));
  if (raw.size() >= 32 && raw.mid(4, 4) == "pssh") {
    return std::vector<uint8_t>(reinterpret_cast<const uint8_t*>(raw.constData()),
                                reinterpret_cast<const uint8_t*>(raw.constData()) + raw.size());
  }
  if (raw.size() == 16) {
    return HlsPlaylist::psshFromKeyId(
        std::vector<uint8_t>(reinterpret_cast<const uint8_t*>(raw.constData()),
                             reinterpret_cast<const uint8_t*>(raw.constData()) + 16));
  }
  return {};
}

bool isCencMethod(const std::string& method) {
  return method.find("ISO-23001-7") != std::string::npos ||
         method.find("SAMPLE-AES-CTR") != std::string::npos;
}

void appendUntypedKey(const std::string& line, std::vector<HlsKeyInfo>* out) {
  if (!isCencMethod(extractAttr(line, "METHOD"))) return;
  const std::string fmt = extractAttr(line, "KEYFORMAT");
  // A named key format belongs to Widevine, PlayReady or FairPlay, not here.
  if (!fmt.empty() && fmt != "identity") return;
  const std::string uri = extractAttr(line, "URI");
  if (uri.empty()) return;
  HlsKeyInfo k;
  k.uri = uri;
  k.psshBox = decodeWidevineKeyUri(uri);
  if (!k.psshBox.empty()) out->push_back(std::move(k));
}

void appendWidevineKey(const std::string& line, std::vector<HlsKeyInfo>* out) {
  const std::string fmt = extractAttr(line, "KEYFORMAT");
  const std::string uri = extractAttr(line, "URI");
  if (uri.empty()) return;
  if (fmt.find("edef8ba9-79d6-4ace-a3c8-27dcd51d21ed") == std::string::npos &&
      fmt.find("widevine") == std::string::npos) {
    return;  // FairPlay (`com.apple.streamingkeydelivery`) and friends stay untouched.
  }
  HlsKeyInfo k;
  k.keyFormat = fmt;
  k.uri = uri;
  k.psshBox = decodeWidevineKeyUri(uri);
  out->push_back(std::move(k));
}

}  // namespace

std::string HlsPlaylist::resolveUrl(const std::string& baseUrl, const std::string& ref) {
  const QUrl base(QString::fromStdString(baseUrl));
  return base.resolved(QUrl(QString::fromStdString(ref))).toString().toStdString();
}

std::string HlsPlaylist::selectBestVariantUrl(const std::string& m3u8Text,
                                              const std::string& baseUrl,
                                              int* bandwidthOut) {
  std::istringstream ss(m3u8Text);
  std::string line;
  int bestBandwidth = -1;
  std::string bestUrl;

  bool expectUrl = false;
  int currentBandwidth = 0;

  while (std::getline(ss, line)) {
    line = trim(line);
    if (line.empty()) continue;

    if (line.rfind("#EXT-X-STREAM-INF:", 0) == 0) {
      const std::string bw = extractAttr(line, "BANDWIDTH");
      const std::string codecs = extractAttr(line, "CODECS");
      currentBandwidth = bw.empty() ? 0 : std::stoi(bw);
      // Prefer standard AAC (`mp4a`) over video/ac-3 when selecting stereo audio variants.
      if (codecs.find("avc1") != std::string::npos || codecs.find("hvc1") != std::string::npos) {
        currentBandwidth = 1;
      }
      expectUrl = true;
    } else if (line.rfind("#EXT-X-MEDIA:", 0) == 0) {
      const std::string type = extractAttr(line, "TYPE");
      const std::string uri = extractAttr(line, "URI");
      if (type == "AUDIO" && !uri.empty() && bestUrl.empty()) {
        bestUrl = resolveUrl(baseUrl, uri);
      }
    } else if (line[0] != '#' && expectUrl) {
      if (currentBandwidth >= bestBandwidth) {
        bestBandwidth = currentBandwidth;
        bestUrl = resolveUrl(baseUrl, line);
      }
      expectUrl = false;
    }
  }
  if (bandwidthOut) *bandwidthOut = bestBandwidth;
  return bestUrl;
}

HlsMediaPlaylist HlsPlaylist::parseMediaPlaylist(const std::string& m3u8Text,
                                                 const std::string& baseUrl) {
  HlsMediaPlaylist out;
  std::istringstream ss(m3u8Text);
  std::string line;

  out.widevineKeys = parseWidevineKeys(m3u8Text);
  out.untypedKeys = parseUntypedKeys(m3u8Text);

  double pendingDur = 0.0;
  bool pendingRange = false;
  uint64_t pendingOffset = 0;
  uint64_t pendingLen = 0;
  uint64_t lastSegEnd = 0;
  uint64_t lastInitEnd = 0;

  while (std::getline(ss, line)) {
    line = trim(line);
    if (line.empty()) continue;

    if (line.rfind("#EXT-X-MAP:", 0) == 0) {
      const std::string uri = extractAttr(line, "URI");
      if (!uri.empty()) {
        out.initUrl = resolveUrl(baseUrl, uri);
      }
      const std::string br = extractAttr(line, "BYTERANGE");
      if (!br.empty()) {
        out.initHasByteRange = parseByteRange(br, lastInitEnd, &out.initByteOffset, &out.initByteLength);
      }
    } else if (line.rfind("#EXTINF:", 0) == 0) {
      const size_t comma = line.find(',');
      const std::string num =
          comma == std::string::npos ? line.substr(8) : line.substr(8, comma - 8);
      if (!num.empty()) {
        // std::stod follows the process C locale. On a German desktop Qt may
        // install a comma-decimal locale, which parses "9.98458" as 9 and
        // silently turns every seek into a 1 s-per-segment timeline error.
        // Parse with the classic locale instead.
        std::istringstream durStream(num);
        durStream.imbue(std::locale::classic());
        double parsed = 0.0;
        if (durStream >> parsed) pendingDur = parsed;
      }
    } else if (line.rfind("#EXT-X-BYTERANGE:", 0) == 0) {
      pendingRange = parseByteRange(line.substr(17), lastSegEnd, &pendingOffset, &pendingLen);
    } else if (line[0] != '#') {
      HlsSegment seg;
      seg.url = resolveUrl(baseUrl, line);
      seg.durationSec = pendingDur;
      seg.hasByteRange = pendingRange;
      seg.byteOffset = pendingOffset;
      seg.byteLength = pendingLen;
      out.totalDurationSec += pendingDur;
      out.segments.push_back(std::move(seg));

      pendingDur = 0.0;
      pendingRange = false;
    }
  }
  return out;
}

HlsPlaylist::KeyKind HlsPlaylist::keyKind(const std::string& m3u8Text) {
  bool sawUnsupported = false;
  std::istringstream ss(m3u8Text);
  std::string line;
  while (std::getline(ss, line)) {
    line = trim(line);
    if (line.rfind("#EXT-X-KEY:", 0) != 0 && line.rfind("#EXT-X-SESSION-KEY:", 0) != 0) {
      continue;
    }
    const std::string method = extractAttr(line, "METHOD");
    if (method.empty() || method == "NONE") continue;
    const std::string fmt = extractAttr(line, "KEYFORMAT");
    const bool namesWidevine =
        fmt.empty() || fmt == "identity" ||
        fmt.find("edef8ba9-79d6-4ace-a3c8-27dcd51d21ed") != std::string::npos ||
        fmt.find("widevine") != std::string::npos;
    // A CENC method alone is not enough: a named PlayReady key also uses
    // ISO-23001-7, but neither the Widevine nor the untyped extractor can use
    // it. Only call it Widevine when its key format is actually extractable.
    if (isCencMethod(method) ? namesWidevine
                             : (fmt.find("edef8ba9-79d6-4ace-a3c8-27dcd51d21ed") !=
                                    std::string::npos ||
                                fmt.find("widevine") != std::string::npos)) {
      return KeyKind::Widevine;
    }
    sawUnsupported = true;
  }
  return sawUnsupported ? KeyKind::Unsupported : KeyKind::None;
}

int HlsPlaylist::assetPreference(const std::string& flavor, const std::string& url) {
  auto lower = [](std::string value) {
    for (char& c : value) {
      if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    }
    return value;
  };
  const std::string f = lower(flavor);
  const std::string u = lower(url);
  if (f.find("ctr") != std::string::npos || u.find(".ctrp.") != std::string::npos) return 2;
  if (f.find("cbc") != std::string::npos) return 0;
  return 1;
}

std::vector<HlsKeyInfo> HlsPlaylist::parseWidevineKeys(const std::string& m3u8Text) {
  std::vector<HlsKeyInfo> keys;
  std::istringstream ss(m3u8Text);
  std::string line;
  while (std::getline(ss, line)) {
    line = trim(line);
    if (line.rfind("#EXT-X-KEY:", 0) == 0 || line.rfind("#EXT-X-SESSION-KEY:", 0) == 0) {
      appendWidevineKey(line, &keys);
    }
  }
  return keys;
}

std::vector<HlsKeyInfo> HlsPlaylist::parseUntypedKeys(const std::string& m3u8Text) {
  std::vector<HlsKeyInfo> keys;
  std::istringstream ss(m3u8Text);
  std::string line;
  while (std::getline(ss, line)) {
    line = trim(line);
    if (line.rfind("#EXT-X-KEY:", 0) == 0 || line.rfind("#EXT-X-SESSION-KEY:", 0) == 0) {
      appendUntypedKey(line, &keys);
    }
  }
  return keys;
}

std::string HlsPlaylist::keyUriPayload(const std::string& uri) {
  // Apple Music names a key either as `data:…;base64,<payload>` or as
  // `skd://<payload>`.
  const size_t b64Pos = uri.find("base64,");
  std::string payload;
  if (b64Pos != std::string::npos) {
    payload = uri.substr(b64Pos + 7);
  } else if (uri.rfind("skd://", 0) == 0) {
    payload = uri.substr(6);
  } else {
    return {};
  }

  // The URI is a URL attribute: tolerate the URL-safe alphabet and percent
  // escapes, and hand back standard base64 that can be sent to Apple and
  // decoded here alike. `QByteArray::fromPercentEncoding` is not used because
  // it also turns '+' into a space, which would corrupt the payload.
  std::string normalized;
  normalized.reserve(payload.size());
  auto hexValue = [](char c) -> int {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
  };
  for (size_t i = 0; i < payload.size(); ++i) {
    const char c = payload[i];
    if (c == '%' && i + 2 < payload.size()) {
      const int hi = hexValue(payload[i + 1]);
      const int lo = hexValue(payload[i + 2]);
      if (hi >= 0 && lo >= 0) {
        normalized.push_back(static_cast<char>(hi * 16 + lo));
        i += 2;
        continue;
      }
    }
    if (c == '-') {
      normalized.push_back('+');
    } else if (c == '_') {
      normalized.push_back('/');
    } else {
      normalized.push_back(c);
    }
  }
  return normalized;
}

std::vector<uint8_t> HlsPlaylist::psshFromKeyId(const std::vector<uint8_t>& keyId) {
  if (keyId.size() != 16) return {};
  // Some packagers leave `tenc` at the all-zero KID for clear content; a PSSH
  // built from it would only produce a rejected license request.
  if (std::all_of(keyId.begin(), keyId.end(), [](uint8_t b) { return b == 0; })) return {};
  // `pssh` v0: 4 size + 'pssh' + 4 version/flags + 16 system id + 4 data size + 20 data,
  // i.e. 52 bytes total with one 16-byte KID.
  std::vector<uint8_t> pssh = {
      0x00, 0x00, 0x00, 0x34, 'p',  's',  's',  'h',  0x00, 0x00, 0x00, 0x00, 0xed,
      0xef, 0x8b, 0xa9, 0x79, 0xd6, 0x4a, 0xce, 0xa3, 0xc8, 0x27, 0xdc, 0xd5, 0x1d,
      0x21, 0xed, 0x00, 0x00, 0x00, 0x14, 0x08, 0x01, 0x12, 0x10};
  pssh.insert(pssh.end(), keyId.begin(), keyId.end());
  return pssh;
}

}  // namespace orchard

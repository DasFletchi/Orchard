#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace orchard {

/**
 * The Apple Music license request, as the web player sends it.
 *
 * Keeping the payload construction here (instead of inside the playback
 * worker) lets the wire format be unit-tested without an Apple account.
 */

/// `uri` field: `data:;base64,<playlist key uri payload>`. When the playlist
/// exposes no usable payload, the PSSH the CDM built its challenge from is
/// named instead so challenge and uri always describe the same asset.
std::string widevineLicenseUri(const std::string& keyUri,
                               const std::vector<uint8_t>& pssh);

/// JSON body for `POST …/acquireWebPlaybackLicense`.
std::string widevineLicenseBody(const std::vector<uint8_t>& challenge,
                                const std::string& uri,
                                const std::string& adamId,
                                bool isLibrary);

/// One license request variant. Apple's refusal statuses (-1001/-1003) do not
/// say which field it disliked, so a refused license is retried with the other
/// plausible combinations: the PSSH payload instead of the key URI payload, and
/// the ids the player already knows instead of the one webPlayback echoed back.
struct LicenseAttempt {
  std::string uri;
  std::string adamId;
  bool isLibrary = false;
};

/// Ordered, de-duplicated attempts. The first one is what the web player sends.
std::vector<LicenseAttempt> widevineLicenseAttempts(
    const std::string& keyUri, const std::vector<uint8_t>& pssh,
    const std::string& playbackAdamId, const std::string& inputSongId,
    const std::string& catalogId, bool isLibrary);

}  // namespace orchard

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

/// The key URI exactly as the playlist names it (`data:text/plain;base64,…`
/// or `skd://…`). The direct download clients forward this string untouched;
/// only the web player rewrites it to `data:;base64,…`. Empty for anything
/// that is not a key reference.
std::string widevineLicenseUriVerbatim(const std::string& keyUri);

/// JSON body for `POST …/acquireWebPlaybackLicense`.
std::string widevineLicenseBody(const std::vector<uint8_t>& challenge,
                                const std::string& uri,
                                const std::string& adamId,
                                bool isLibrary);

/// Decodes the base64 `license` field of a license endpoint response. Returns
/// false and fills `errorOut` when the HTTP status is not 2xx, the license is
/// missing or empty, or Apple reported a refusal status/code.
bool widevineLicenseBytesFromResponse(int statusCode,
                                      const std::string& body,
                                      std::vector<uint8_t>* licenseOut,
                                      std::string* errorOut = nullptr);

/// One license request variant. Apple's refusal statuses (-1001/-1003) do not
/// say which field it disliked, so a refused license is retried with the other
/// plausible combinations: the key URI as Apple named it, and the ids the
/// player already knows. Reusing the same CDM challenge is safe — the license
/// server only reads the challenge, it does not bind it to the refused body.
struct LicenseAttempt {
  enum class Kind {
    NormalizedUri,  ///< `data:;base64,<payload>`, what the web player sends
    VerbatimUri,    ///< the playlist string untouched
    LibraryIdFalse, ///< library id, but isLibrary=false (purchase adam id)
    InputId,        ///< the id the user pressed play on
    CatalogId,      ///< a library row's catalog id, always isLibrary=false
    PsshUri,        ///< only when the playlist named no key URI
  };

  Kind kind = Kind::NormalizedUri;
  std::string uri;
  std::string adamId;
  bool isLibrary = false;
};

/// Ordered, de-duplicated attempts. `playbackWasLibrary` is true when the
/// stream came from a `universalLibraryId` webPlayback request: Apple licenses
/// a purchase under the id webPlayback echoed back, but with isLibrary=false,
/// while a saved catalog row is licensed under its catalog id. `inputIsLibrary`
/// describes the row the user pressed play on, so its id is never sent as a
/// catalog id when it is a `library-songs` id.
std::vector<LicenseAttempt> widevineLicenseAttempts(
    const std::string& keyUri, const std::vector<uint8_t>& pssh,
    const std::string& playbackAdamId, const std::string& inputSongId,
    const std::string& catalogId, bool playbackWasLibrary, bool inputIsLibrary);

}  // namespace orchard

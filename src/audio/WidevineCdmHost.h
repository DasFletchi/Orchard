#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace orchard {

/**
 * Native in-process wrapper around Google Widevine CDM (`libwidevinecdm.so`).
 * Implements Chromium's `cdm::Host_10` / `cdm::Host_11` ABI so Apple Music
 * Widevine licenses and `cenc`/`cbcs` audio samples can be decrypted directly
 * without spawning a Chromium or Electron subprocess.
 */
class WidevineCdmHost {
 public:
  WidevineCdmHost();
  ~WidevineCdmHost();

  WidevineCdmHost(const WidevineCdmHost&) = delete;
  WidevineCdmHost& operator=(const WidevineCdmHost&) = delete;

  /// Searches standard Linux browser/app paths (Sidra, Chrome, Brave, Orchard cache)
  /// for a compatible `libwidevinecdm.so`. Returns empty string if none found.
  static std::string findSystemWidevineLibrary();

  /// Loads `libwidevinecdm.so`, initializes CDM module v4 and creates CDM_10 instance.
  bool initialize(const std::string& cdmLibraryPath,
                  const std::string& storageDir,
                  std::string* errorOut = nullptr);

  void shutdown();
  bool isInitialized() const;
  std::string cdmVersion() const;

  /// Sets the Apple Music Widevine service certificate before opening a session.
  bool setServerCertificate(const std::vector<uint8_t>& certificate,
                            std::string* errorOut = nullptr);

  /// Opens a temporary CENC/CBCS session from a Widevine PSSH box and produces
  /// the binary license challenge payload to POST to `acquireWebPlaybackLicense`.
  bool createLicenseRequest(const std::vector<uint8_t>& psshBox,
                            std::string* sessionIdOut,
                            std::vector<uint8_t>* challengeOut,
                            std::string* errorOut = nullptr);

  /// Installs the binary license returned by Apple Music into the active session.
  bool updateSession(const std::string& sessionId,
                     const std::vector<uint8_t>& licenseResponse,
                     std::string* errorOut = nullptr);

  /// Closes a session once the track is finished or replaced.
  void closeSession(const std::string& sessionId);

  struct Subsample {
    uint32_t clearBytes = 0;
    uint32_t cipherBytes = 0;
  };

  enum class Scheme { Unencrypted, Cenc, Cbcs };

  /// Decrypts a single fMP4 audio sample in-process. `keyMissingOut` is set
  /// when the CDM has no usable key (for example after the licence expired),
  /// so callers can renew the licence and retry instead of failing playback.
  bool decryptSample(const uint8_t* data,
                     uint32_t size,
                     Scheme scheme,
                     const std::vector<uint8_t>& keyId,
                     const std::vector<uint8_t>& iv,
                     const std::vector<Subsample>& subsamples,
                     uint32_t cryptByteBlock,
                     uint32_t skipByteBlock,
                     int64_t timestampUs,
                     std::vector<uint8_t>* decryptedOut,
                     std::string* errorOut = nullptr,
                     bool* keyMissingOut = nullptr);

 private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

}  // namespace orchard

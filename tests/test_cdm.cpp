#include <iostream>
#include <vector>

#include "../src/audio/WidevineCdmHost.h"

int main() {
  const std::string cdmPath = orchard::WidevineCdmHost::findSystemWidevineLibrary();
  if (cdmPath.empty()) {
    std::cerr << "No libwidevinecdm.so found on system\n";
    return 1;
  }
  std::cout << "Found Widevine CDM: " << cdmPath << "\n";

  orchard::WidevineCdmHost host;
  std::string err;
  if (!host.initialize(cdmPath, "/tmp/orchard-cdm-test-storage", &err)) {
    std::cerr << "Initialize failed: " << err << "\n";
    return 2;
  }
  std::cout << "Initialized Widevine CDM version: " << host.cdmVersion() << "\n";

  // Standard 52-byte Apple Music Widevine PSSH structure (dummy 16-byte KID for challenge gen test)
  const std::vector<uint8_t> pssh = {
      0x00, 0x00, 0x00, 0x34, 'p',  's',  's',  'h',  0x00, 0x00, 0x00, 0x00, 0xed,
      0xef, 0x8b, 0xa9, 0x79, 0xd6, 0x4a, 0xce, 0xa3, 0xc8, 0x27, 0xdc, 0xd5, 0x1d,
      0x21, 0xed, 0x00, 0x00, 0x00, 0x14, 0x08, 0x01, 0x12, 0x10, 0x11, 0x22, 0x33,
      0x44, 0x55, 0x66, 0x77, 0x88, 0x99, 0xaa, 0xbb, 0xcc, 0xdd, 0xee, 0xff, 0x00};

  std::string sessionId;
  std::vector<uint8_t> challenge;
  if (!host.createLicenseRequest(pssh, &sessionId, &challenge, &err)) {
    std::cerr << "CreateLicenseRequest failed: " << err << "\n";
    return 3;
  }
  std::cout << "Generated sessionId=" << sessionId << " challengeBytes=" << challenge.size()
            << "\n";
  host.closeSession(sessionId);
  host.shutdown();
  return 0;
}

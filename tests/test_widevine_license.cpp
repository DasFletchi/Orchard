#include <QByteArray>
#include <QCoreApplication>
#include <QJsonDocument>
#include <QJsonObject>

#include <cassert>
#include <cstdio>
#include <string>
#include <vector>

#include "audio/WidevineLicense.h"

namespace {

std::string base64(const std::vector<uint8_t>& bytes) {
  return QByteArray(reinterpret_cast<const char*>(bytes.data()),
                    static_cast<qsizetype>(bytes.size()))
      .toBase64()
      .toStdString();
}

}  // namespace

int main(int argc, char* argv[]) {
  QCoreApplication app(argc, argv);

  const std::vector<uint8_t> pssh = {0x00, 0x00, 0x00, 0x34, 'p', 's', 's', 'h',
                                     0x00, 0x00, 0x00, 0x00};

  // The playlist payload is forwarded as standard base64, not as the raw URI.
  assert(orchard::widevineLicenseUri("data:text/plain;base64,AAECAw==", pssh) ==
         "data:;base64,AAECAw==");
  // `skd://` payloads are normalized (percent escapes, URL-safe alphabet).
  assert(orchard::widevineLicenseUri("skd://QUJD%2B", pssh) == "data:;base64,QUJD+");
  assert(orchard::widevineLicenseUri("skd://QU-D_", pssh) == "data:;base64,QU+D/");
  // Without a usable key URI the PSSH the CDM used is named instead.
  assert(orchard::widevineLicenseUri("https://example.com/key", pssh) ==
         "data:;base64," + base64(pssh));

  const std::vector<uint8_t> challenge = {0x01, 0x02, 0x03};
  const std::string body = orchard::widevineLicenseBody(
      challenge, "data:;base64,AAECAw==", "1440833098", false);
  const QJsonObject json = QJsonDocument::fromJson(QByteArray::fromStdString(body)).object();
  assert(json.value(QStringLiteral("challenge")).toString() ==
         QString::fromStdString(base64(challenge)));
  assert(json.value(QStringLiteral("uri")).toString() ==
         QStringLiteral("data:;base64,AAECAw=="));
  assert(json.value(QStringLiteral("key-system")).toString() ==
         QStringLiteral("com.widevine.alpha"));
  assert(json.value(QStringLiteral("adamId")).toString() == QStringLiteral("1440833098"));
  assert(!json.value(QStringLiteral("isLibrary")).toBool());
  assert(json.value(QStringLiteral("user-initiated")).toBool());
  // A fresh license request carries no renewal header/field.
  assert(!json.contains(QStringLiteral("X-Apple-Renewal")));
  assert(json.size() == 6);

  // License responses (used by initial licensing and silent renewal after a
  // long pause) decode the base64 `license` field and surface Apple refusals.
  std::vector<uint8_t> licenseBytes = {0xff};
  std::string licenseErr;
  assert(orchard::widevineLicenseBytesFromResponse(
      200, R"({"license":"AQID"})", &licenseBytes, &licenseErr));
  assert((licenseBytes == std::vector<uint8_t>{0x01, 0x02, 0x03}));
  assert(!orchard::widevineLicenseBytesFromResponse(
      403, R"({"status":-1003,"errorCode":-42585,"message":"nope"})",
      &licenseBytes, &licenseErr));
  assert(licenseBytes.empty());
  assert(licenseErr.find("HTTP 403") != std::string::npos);
  assert(licenseErr.find("status -1003") != std::string::npos);
  assert(licenseErr.find("code -42585") != std::string::npos);
  assert(licenseErr.find("nope") != std::string::npos);
  assert(!orchard::widevineLicenseBytesFromResponse(
      200, R"({"status":-1021})", &licenseBytes, &licenseErr));
  assert(licenseErr.find("status -1021") != std::string::npos);
  assert(!orchard::widevineLicenseBytesFromResponse(
      200, R"({"license":""})", &licenseBytes, &licenseErr));
  assert(licenseBytes.empty());
  assert(!orchard::widevineLicenseBytesFromResponse(
      200, R"({"license":"!"})", &licenseBytes, &licenseErr));
  assert(licenseBytes.empty());

  // The direct clients forward Apple's key URI untouched; anything else is no
  // key reference at all.
  assert(orchard::widevineLicenseUriVerbatim("data:text/plain;base64,AAECAw==") ==
         "data:text/plain;base64,AAECAw==");
  assert(orchard::widevineLicenseUriVerbatim("skd://ESIzRFVmd4iZqrvM3e7/AA==") ==
         "skd://ESIzRFVmd4iZqrvM3e7/AA==");
  assert(orchard::widevineLicenseUriVerbatim("https://example.com/key").empty());

  // Retry matrix for a library stream: the web player's shape first, then
  // Apple's own URI, then the id as a purchase adam id, then the catalog id,
  // then the id the row was opened under.
  const std::string keyUri = "data:text/plain;base64,AAECAw==";
  const auto matrix = orchard::widevineLicenseAttempts(
      keyUri, pssh, "111", "222", "333", /*playbackWasLibrary=*/true,
      /*inputIsLibrary=*/true);
  assert(matrix.size() == 5);
  // The echoed library id is a purchase adam id: catalog first, library flag after.
  assert(matrix[0].kind == orchard::LicenseAttempt::Kind::LibraryIdFalse);
  assert(matrix[0].uri == "data:;base64,AAECAw==");
  assert(matrix[0].adamId == "111");
  assert(!matrix[0].isLibrary);
  assert(matrix[1].kind == orchard::LicenseAttempt::Kind::NormalizedUri);
  assert(matrix[1].adamId == "111");
  assert(matrix[1].isLibrary);
  assert(matrix[2].kind == orchard::LicenseAttempt::Kind::VerbatimUri);
  assert(matrix[2].uri == "data:text/plain;base64,AAECAw==");
  assert(matrix[2].isLibrary);
  assert(matrix[3].kind == orchard::LicenseAttempt::Kind::CatalogId);
  assert(matrix[3].adamId == "333");
  assert(!matrix[3].isLibrary);
  assert(matrix[4].kind == orchard::LicenseAttempt::Kind::InputId);
  assert(matrix[4].adamId == "222");
  // A `library-songs` id keeps isLibrary=true; as a catalog id Apple only
  // answers -1003.
  assert(matrix[4].isLibrary);

  // A library row streamed through its catalog id: the row's own library id is
  // still a library id, never a catalog one.
  const auto catalogRow = orchard::widevineLicenseAttempts(
      keyUri, pssh, "333", "i.ABC", "333", /*playbackWasLibrary=*/false,
      /*inputIsLibrary=*/true);
  assert(catalogRow.size() == 3);
  assert(catalogRow[2].kind == orchard::LicenseAttempt::Kind::InputId);
  assert(catalogRow[2].adamId == "i.ABC");
  assert(catalogRow[2].isLibrary);

  // A catalog row is licensed under the id Apple echoed, without a library
  // variant; equal ids collapse, and without a key URI the PSSH is named.
  const auto catalog =
      orchard::widevineLicenseAttempts(keyUri, pssh, "111", "111", "", false, false);
  assert(catalog.size() == 2);
  assert(catalog[0].kind == orchard::LicenseAttempt::Kind::NormalizedUri);
  assert(!catalog[0].isLibrary);
  assert(catalog[1].kind == orchard::LicenseAttempt::Kind::VerbatimUri);

  const auto noKey =
      orchard::widevineLicenseAttempts("", pssh, "111", "111", "", false, false);
  assert(noKey.size() == 1);
  assert(noKey[0].kind == orchard::LicenseAttempt::Kind::PsshUri);
  assert(noKey[0].uri == "data:;base64," + base64(pssh));

  assert(orchard::widevineLicenseAttempts(keyUri, pssh, "", "", "", false, false).empty());

  std::printf("widevine license request ok\n");
  return 0;
}

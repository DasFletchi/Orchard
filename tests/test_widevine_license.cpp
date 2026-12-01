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

  // Retry matrix: the web player's variant first, then the PSSH spelling, then
  // the ids the player already knew, then the catalog id of a library row.
  const std::string keyUri = "data:text/plain;base64,AAECAw==";
  const auto matrix = orchard::widevineLicenseAttempts(
      keyUri, pssh, "111", "222", "333", /*isLibrary=*/true);
  assert(matrix.size() == 4);
  assert(matrix[0].uri == "data:;base64,AAECAw==");
  assert(matrix[0].adamId == "111");
  assert(matrix[0].isLibrary);
  assert(matrix[1].uri == "data:;base64," + base64(pssh));
  assert(matrix[1].adamId == "111");
  assert(matrix[2].adamId == "222");
  assert(matrix[3].adamId == "333");
  assert(!matrix[3].isLibrary);

  // Equal ids collapse to one attempt, and a catalog row has no catalog variant.
  const auto deduped = orchard::widevineLicenseAttempts(keyUri, pssh, "111", "111", "", false);
  assert(deduped.size() == 2);
  assert(deduped[1].uri == "data:;base64," + base64(pssh));
  assert(orchard::widevineLicenseAttempts(keyUri, pssh, "", "", "", false).empty());

  std::printf("widevine license request ok\n");
  return 0;
}

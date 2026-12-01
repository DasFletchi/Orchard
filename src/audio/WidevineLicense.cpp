#include "WidevineLicense.h"

#include <QByteArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QString>

#include "HlsPlaylist.h"

namespace orchard {

namespace {

QByteArray toBase64(const std::vector<uint8_t>& bytes) {
  return QByteArray(reinterpret_cast<const char*>(bytes.data()),
                    static_cast<qsizetype>(bytes.size()))
      .toBase64();
}

}  // namespace

std::string widevineLicenseUri(const std::string& keyUri,
                               const std::vector<uint8_t>& pssh) {
  const std::string payload = HlsPlaylist::keyUriPayload(keyUri);
  if (!payload.empty()) return "data:;base64," + payload;
  return "data:;base64," + toBase64(pssh).toStdString();
}

std::string widevineLicenseBody(const std::vector<uint8_t>& challenge,
                                const std::string& uri,
                                const std::string& adamId,
                                bool isLibrary) {
  QJsonObject body;
  body[QStringLiteral("challenge")] = QString::fromLatin1(toBase64(challenge));
  body[QStringLiteral("key-system")] = QStringLiteral("com.widevine.alpha");
  body[QStringLiteral("uri")] = QString::fromStdString(uri);
  body[QStringLiteral("adamId")] = QString::fromStdString(adamId);
  body[QStringLiteral("isLibrary")] = isLibrary;
  body[QStringLiteral("user-initiated")] = true;
  return QJsonDocument(body).toJson(QJsonDocument::Compact).toStdString();
}

}  // namespace orchard

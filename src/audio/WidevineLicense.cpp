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

std::vector<LicenseAttempt> widevineLicenseAttempts(
    const std::string& keyUri, const std::vector<uint8_t>& pssh,
    const std::string& playbackAdamId, const std::string& inputSongId,
    const std::string& catalogId, bool isLibrary) {
  const std::string psshUri = widevineLicenseUri({}, pssh);
  const std::string keyUriData = widevineLicenseUri(keyUri, pssh);

  std::vector<LicenseAttempt> out;
  auto add = [&out](LicenseAttempt attempt) {
    if (attempt.adamId.empty() || attempt.uri.empty()) return;
    for (const auto& existing : out) {
      if (existing.uri == attempt.uri && existing.adamId == attempt.adamId &&
          existing.isLibrary == attempt.isLibrary) {
        return;
      }
    }
    out.push_back(std::move(attempt));
  };

  // What the web player sends.
  add({keyUriData, playbackAdamId, isLibrary});
  // Same asset, but named as the PSSH inside the CDM challenge.
  add({psshUri, playbackAdamId, isLibrary});
  // The id the user actually pressed play on (catalog id for catalog rows).
  add({keyUriData, inputSongId, isLibrary});
  // A library row also has a catalog id: Apple licenses that under the catalog id.
  if (isLibrary) add({keyUriData, catalogId, false});
  return out;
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

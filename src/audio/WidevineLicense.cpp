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

std::string widevineLicenseUriVerbatim(const std::string& keyUri) {
  const bool dataUri =
      keyUri.rfind("data:", 0) == 0 && keyUri.find(";base64,") != std::string::npos;
  if (dataUri || keyUri.rfind("skd://", 0) == 0) return keyUri;
  return {};
}

std::vector<LicenseAttempt> widevineLicenseAttempts(
    const std::string& keyUri, const std::vector<uint8_t>& pssh,
    const std::string& playbackAdamId, const std::string& inputSongId,
    const std::string& catalogId, bool playbackWasLibrary, bool inputIsLibrary) {
  const std::string normalized = widevineLicenseUri(keyUri, pssh);
  const std::string verbatim = widevineLicenseUriVerbatim(keyUri);
  const bool hasKeyUri = !HlsPlaylist::keyUriPayload(keyUri).empty();

  std::vector<LicenseAttempt> out;
  auto add = [&out](LicenseAttempt::Kind kind, const std::string& uri, const std::string& adamId,
                    bool isLibrary) {
    if (adamId.empty() || uri.empty()) return;
    for (const auto& existing : out) {
      if (existing.uri == uri && existing.adamId == adamId &&
          existing.isLibrary == isLibrary) {
        return;
      }
    }
    out.push_back({kind, uri, adamId, isLibrary});
  };

  // Without a key URI the challenge's PSSH is the only asset name available.
  const std::string& webPlayerUri = normalized;
  const LicenseAttempt::Kind webPlayerKind =
      hasKeyUri ? LicenseAttempt::Kind::NormalizedUri : LicenseAttempt::Kind::PsshUri;

  // webPlayback may echo no id at all; the row the user pressed play on is the
  // next-best name.
  const std::string baseId = playbackAdamId.empty() ? inputSongId : playbackAdamId;

  // A library stream that is really a purchase: the echoed id is the purchase
  // adam id, and Apple licenses it as a catalog asset. The library flag only
  // earns the documented -1003 refusal, so it is tried after this one.
  if (playbackWasLibrary) {
    add(LicenseAttempt::Kind::LibraryIdFalse, webPlayerUri, baseId, false);
  }
  // What the web player sends: `data:;base64,<payload>` and the echoed id.
  add(webPlayerKind, webPlayerUri, baseId, playbackWasLibrary);
  // What the direct download clients send: Apple's own key URI, untouched.
  if (!verbatim.empty() && verbatim != normalized) {
    add(LicenseAttempt::Kind::VerbatimUri, verbatim, baseId, playbackWasLibrary);
  }
  // A library row also knows its catalog id; that is the id a working client
  // licenses a saved catalog song under.
  if (!catalogId.empty()) {
    add(LicenseAttempt::Kind::CatalogId, webPlayerUri, catalogId, false);
  }
  // The id the user pressed play on, when webPlayback returned a different one.
  // A `library-songs` id keeps isLibrary=true; sending it as a catalog id only
  // earns the documented -1003 refusal.
  if (!inputSongId.empty() && inputSongId != baseId && inputSongId != catalogId) {
    add(LicenseAttempt::Kind::InputId, webPlayerUri, inputSongId, inputIsLibrary);
  }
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

bool widevineLicenseBytesFromResponse(int statusCode,
                                      const std::string& body,
                                      std::vector<uint8_t>* licenseOut,
                                      std::string* errorOut) {
  if (licenseOut) licenseOut->clear();
  const QJsonObject json =
      QJsonDocument::fromJson(QByteArray::fromStdString(body)).object();
  const QString licenseB64 = json.value(QStringLiteral("license")).toString();
  if (statusCode >= 200 && statusCode < 300 && !licenseB64.isEmpty()) {
    const QByteArray bytes = QByteArray::fromBase64(licenseB64.toLatin1());
    if (!bytes.isEmpty()) {
      if (licenseOut) {
        licenseOut->assign(reinterpret_cast<const uint8_t*>(bytes.constData()),
                           reinterpret_cast<const uint8_t*>(bytes.constData()) + bytes.size());
      }
      return true;
    }
  }

  if (errorOut) {
    const int licStatus = json.value(QStringLiteral("status")).toInt();
    const int licErrorCode = json.value(QStringLiteral("errorCode")).toInt();
    const QString licMessage = json.value(QStringLiteral("message")).toString();
    QString reason = QStringLiteral("Widevine license request failed (HTTP %1").arg(statusCode);
    if (licStatus != 0) reason += QStringLiteral(", status %1").arg(licStatus);
    if (licErrorCode != 0) reason += QStringLiteral(", code %1").arg(licErrorCode);
    if (!licMessage.isEmpty()) reason += QStringLiteral(": %1").arg(licMessage);
    reason += QLatin1Char(')');
    const QString bodySnippet = QString::fromStdString(body).simplified().left(160);
    if (licMessage.isEmpty() && licErrorCode == 0 && !bodySnippet.isEmpty()) {
      reason += QStringLiteral(" — %1").arg(bodySnippet);
    }
    *errorOut = reason.toStdString();
  }
  return false;
}

}  // namespace orchard

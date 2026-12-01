#include "TokenStore.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMetaObject>
#include <QPointer>
#include <QProcess>
#include <QRegularExpression>
#include <QStandardPaths>

#include <thread>

#include "HttpClient.h"

namespace orchard {

TokenStore::TokenStore(QObject* parent) : QObject(parent) {}

QString TokenStore::configFilePath() const {
  const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation);
  QDir().mkpath(dir);
  return dir + QStringLiteral("/session.json");
}

bool TokenStore::loadFromDisk() {
  QFile f(configFilePath());
  if (!f.open(QIODevice::ReadOnly)) return false;

  const QJsonObject obj = QJsonDocument::fromJson(f.readAll()).object();
  developerToken_ = obj.value(QStringLiteral("developerToken")).toString();
  musicUserToken_ = obj.value(QStringLiteral("musicUserToken")).toString();
  const QString sf = obj.value(QStringLiteral("storefront")).toString();
  if (!sf.isEmpty()) storefront_ = sf;
  return true;
}

bool TokenStore::saveToDisk() const {
  const QString path = configFilePath();
  QFile f(path);
  if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) return false;

  QJsonObject obj;
  obj[QStringLiteral("developerToken")] = developerToken_;
  obj[QStringLiteral("musicUserToken")] = musicUserToken_;
  obj[QStringLiteral("storefront")] = storefront_;

  f.write(QJsonDocument(obj).toJson(QJsonDocument::Compact));
  f.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner);
  return true;
}

void TokenStore::clearUserSession() {
  musicUserToken_.clear();
  saveToDisk();
  emit credentialsChanged();
}

void TokenStore::setMusicUserToken(const QString& token) {
  musicUserToken_ = token.trimmed();
  saveToDisk();
  emit credentialsChanged();
}

void TokenStore::setStorefront(const QString& sf) {
  if (!sf.isEmpty() && sf != storefront_) {
    storefront_ = sf.toLower();
    saveToDisk();
  }
}

namespace {

QString fetchPublicDeveloperToken(QString* errorOut) {
  const HttpResponse home = HttpClient::get("https://music.apple.com");
  if (!home.ok()) {
    if (errorOut) *errorOut = QStringLiteral("music.apple.com nicht erreichbar");
    return {};
  }

  const QString html = QString::fromUtf8(
      reinterpret_cast<const char*>(home.body.data()), static_cast<qsizetype>(home.body.size()));

  const QRegularExpression scriptRe(QStringLiteral(R"((assets/index[^"']+\.js))"));
  const auto scriptMatch = scriptRe.match(html);
  if (!scriptMatch.hasMatch()) {
    if (errorOut) *errorOut = QStringLiteral("Konnte Apple-JS-Bundle nicht ermitteln");
    return {};
  }

  const std::string jsUrl = "https://music.apple.com/" + scriptMatch.captured(1).toStdString();
  const HttpResponse jsResp = HttpClient::get(jsUrl);
  if (!jsResp.ok()) {
    if (errorOut) *errorOut = QStringLiteral("Fehler beim Laden des Apple-JS-Bundles");
    return {};
  }

  const QString jsText = QString::fromUtf8(
      reinterpret_cast<const char*>(jsResp.body.data()), static_cast<qsizetype>(jsResp.body.size()));
  const QRegularExpression jwtRe(
      QStringLiteral(R"((eyJ0eXAiOiJKV1QiLCJhbGciOiJFUzI1NiIs[^"'\s]+\.[A-Za-z0-9_-]+\.[A-Za-z0-9_-]+))"));
  const auto jwtMatch = jwtRe.match(jsText);
  if (!jwtMatch.hasMatch()) {
    if (errorOut) *errorOut = QStringLiteral("Kein MusicKit-Developer-Token gefunden");
    return {};
  }
  return jwtMatch.captured(1);
}

/// Apple rotates the public MusicKit JWT regularly. Re-downloading Apple's
/// multi-megabyte JS bundle on every launch just to grab the same token is
/// wasted startup time, so only refresh once the token is close to expiry.
bool developerTokenIsFresh(const QString& token, qint64 minRemainingSeconds = 12 * 3600) {
  const QStringList parts = token.split(QLatin1Char('.'));
  if (parts.size() < 2) return false;

  const QByteArray payload = QByteArray::fromBase64(
      parts.at(1).toLatin1(),
      QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals);
  const QJsonObject claims = QJsonDocument::fromJson(payload).object();
  const double expiresAt = claims.value(QStringLiteral("exp")).toDouble(0);
  return expiresAt > static_cast<double>(QDateTime::currentSecsSinceEpoch() + minRemainingSeconds);
}

}  // namespace

bool TokenStore::refreshDeveloperTokenSync(QString* errorOut) {
  const QString tok = fetchPublicDeveloperToken(errorOut);
  if (tok.isEmpty()) return false;
  developerToken_ = tok;
  saveToDisk();
  emit credentialsChanged();
  return true;
}

void TokenStore::refreshDeveloperTokenAsync(bool force) {
  if (!force && developerTokenIsFresh(developerToken_)) return;

  QPointer<TokenStore> self(this);
  std::thread([self]() {
    QString err;
    const QString tok = fetchPublicDeveloperToken(&err);
    if (!QCoreApplication::instance()) return;
    QMetaObject::invokeMethod(
        QCoreApplication::instance(),
        [self, tok, err]() {
          if (!self) return;
          if (!tok.isEmpty()) {
            self->developerToken_ = tok;
            self->saveToDisk();
            emit self->credentialsChanged();
          } else if (!err.isEmpty()) {
            emit self->loginFailed(err);
          }
        },
        Qt::QueuedConnection);
  }).detach();
}

bool TokenStore::authHelperAvailable() const {
  return !findAuthHelperBinary().isEmpty();
}

QString TokenStore::findAuthHelperBinary() {
  const QString appDir = QCoreApplication::applicationDirPath();
  const QStringList candidates = {
      appDir + QStringLiteral("/orchard-auth"),
      appDir + QStringLiteral("/../auth/orchard-auth"),
      QStringLiteral("/usr/local/bin/orchard-auth"),
      QStringLiteral("/usr/bin/orchard-auth"),
  };
  for (const auto& c : candidates) {
    if (QFileInfo::exists(c) && QFileInfo(c).isExecutable()) {
      return c;
    }
  }
  return QStandardPaths::findExecutable(QStringLiteral("orchard-auth"));
}

void TokenStore::launchInteractiveLogin() {
  const QString bin = findAuthHelperBinary();
  if (bin.isEmpty()) {
    emit loginFailed(QStringLiteral("Anmeldehelfer nicht gefunden. Den Music-Token kannst du "
                                   "in den Einstellungen unter „Erweitert“ einfügen."));
    return;
  }

  auto* proc = new QProcess(this);
  connect(proc, &QProcess::errorOccurred, this, [this, proc](QProcess::ProcessError error) {
    if (error != QProcess::FailedToStart) return;
    proc->deleteLater();
    emit loginFailed(QStringLiteral("Der Anmeldehelfer konnte nicht gestartet werden."));
  });
  connect(proc, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this,
          [this, proc](int exitCode, QProcess::ExitStatus) {
            const QString out = QString::fromUtf8(proc->readAllStandardOutput());
            const QString err = QString::fromUtf8(proc->readAllStandardError()).trimmed();
            proc->deleteLater();

            const QRegularExpression tokRe(QStringLiteral(R"(MEDIA_USER_TOKEN=([^\r\n]+))"));
            const auto m = tokRe.match(out);
            if (m.hasMatch()) {
              setMusicUserToken(m.captured(1));
              return;
            }
            if (exitCode != 0) {
              emit loginFailed(err.isEmpty() ? QStringLiteral("Anmeldung abgebrochen.") : err);
            } else {
              emit loginFailed(QStringLiteral("Anmeldung abgebrochen."));
            }
          });
  QStringList args;
  if (!developerToken_.isEmpty()) {
    args << developerToken_;
  }
  proc->start(bin, args);
}

}  // namespace orchard

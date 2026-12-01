#pragma once

#include <QObject>
#include <QString>

namespace orchard {

/**
 * Manages the Apple Music session tokens (`developerToken` fetched dynamically from
 * music.apple.com and `musicUserToken` stored with 0600 permissions) plus storefront.
 */
class TokenStore final : public QObject {
  Q_OBJECT

 public:
  explicit TokenStore(QObject* parent = nullptr);

  bool loadFromDisk();
  bool saveToDisk() const;
  void clearUserSession();

  QString developerToken() const { return developerToken_; }
  QString musicUserToken() const { return musicUserToken_; }
  QString storefront() const { return storefront_; }
  bool isSignedIn() const { return !musicUserToken_.isEmpty() && !developerToken_.isEmpty(); }

  /// Whether the standalone login helper exists in this installation.
  bool authHelperAvailable() const;

  void setMusicUserToken(const QString& token);
  void setStorefront(const QString& sf);

  /// Fetches/refreshes the public MusicKit JWT from music.apple.com.
  bool refreshDeveloperTokenSync(QString* errorOut = nullptr);
  void refreshDeveloperTokenAsync(bool force = false);

  /// Launches the standalone `orchard-auth` helper process to sign in via Apple ID.
  void launchInteractiveLogin();

 signals:
  void credentialsChanged();
  void loginFailed(const QString& error);

 private:
  QString configFilePath() const;
  static QString findAuthHelperBinary();

  QString developerToken_;
  QString musicUserToken_;
  QString storefront_ = QStringLiteral("de");
};

}  // namespace orchard

#pragma once

#include <QObject>
#include <QString>

class QSocketNotifier;

namespace orchard {

/**
 * Lightweight Discord Rich Presence client talking directly over the local
 * Unix domain IPC socket (`/run/user/<uid>/discord-ipc-0..9`).
 */
class DiscordRpc final : public QObject {
  Q_OBJECT

 public:
  inline static constexpr const char* kDefaultClientId = "1578008798839185529";

  explicit DiscordRpc(QObject* parent = nullptr);
  ~DiscordRpc() override;

  void setEnabled(bool enabled);
  void setClientId(const QString& clientId);
  bool isEnabled() const { return enabled_; }
  QString clientId() const { return clientId_; }
  QString statusText() const { return statusText_; }

  void updateListening(const QString& title,
                       const QString& artist,
                       const QString& album,
                       const QString& artworkUrl,
                       qint64 positionMs,
                       qint64 durationMs,
                       bool playing);
  void clearActivity();

 signals:
  void statusChanged();

 private:
  bool ensureConnected();
  void disconnectSocket();
  bool sendFrame(uint32_t opcode, const QByteArray& jsonPayload);
  bool readFrame(uint32_t* opcode, QByteArray* payload, int timeoutMs);
  void onSocketReadable();
  void setStatus(const QString& status);

  int fd_ = -1;
  QSocketNotifier* notifier_ = nullptr;
  bool handshaken_ = false;
  bool ready_ = false;
  QByteArray pendingActivity_;
  bool enabled_ = true;
  QString clientId_ = QString::fromLatin1(kDefaultClientId);
  QString statusText_ = QStringLiteral("Ready");
  int nonce_ = 1;
};

}  // namespace orchard

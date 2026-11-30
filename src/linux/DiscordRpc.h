#pragma once

#include <QObject>
#include <QString>

namespace orchard {

/**
 * Lightweight Discord Rich Presence client talking directly over the local
 * Unix domain IPC socket (`/run/user/<uid>/discord-ipc-0..9`).
 */
class DiscordRpc final : public QObject {
  Q_OBJECT

 public:
  explicit DiscordRpc(QObject* parent = nullptr);
  ~DiscordRpc() override;

  void setEnabled(bool enabled);
  void setClientId(const QString& clientId);
  bool isEnabled() const { return enabled_; }
  QString clientId() const { return clientId_; }

  void updateListening(const QString& title,
                       const QString& artist,
                       const QString& album,
                       const QString& artworkUrl,
                       qint64 positionMs,
                       qint64 durationMs,
                       bool playing);
  void clearActivity();

 private:
  bool ensureConnected();
  void disconnectSocket();
  void drainSocket();
  bool sendFrame(uint32_t opcode, const QByteArray& jsonPayload);

  int fd_ = -1;
  bool handshaken_ = false;
  bool enabled_ = true;
  QString clientId_;
  int nonce_ = 1;
};

}  // namespace orchard

#include "DiscordRpc.h"

#include <QCoreApplication>
#include <QJsonDocument>
#include <QJsonObject>

#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <cstring>

namespace orchard {

DiscordRpc::DiscordRpc(QObject* parent) : QObject(parent) {
  const char* env = std::getenv("ORCHARD_DISCORD_CLIENT_ID");
  if (env && env[0] != '\0') {
    clientId_ = QString::fromUtf8(env);
  }
}

DiscordRpc::~DiscordRpc() { disconnectSocket(); }

void DiscordRpc::setEnabled(bool enabled) {
  if (enabled_ == enabled) return;
  enabled_ = enabled;
  if (!enabled_) {
    clearActivity();
    disconnectSocket();
  }
}

void DiscordRpc::setClientId(const QString& clientId) {
  const QString trimmed = clientId.trimmed();
  if (trimmed == clientId_) return;
  clientId_ = trimmed;
  disconnectSocket();
}

void DiscordRpc::disconnectSocket() {
  if (fd_ >= 0) {
    ::close(fd_);
    fd_ = -1;
  }
  handshaken_ = false;
}

void DiscordRpc::drainSocket() {
  if (fd_ < 0) return;
  char buf[1024];
  while (::read(fd_, buf, sizeof(buf)) > 0) {
  }
}

bool DiscordRpc::sendFrame(uint32_t opcode, const QByteArray& jsonPayload) {
  if (fd_ < 0) return false;
  drainSocket();

  uint32_t header[2] = {opcode, static_cast<uint32_t>(jsonPayload.size())};
  if (::write(fd_, header, sizeof(header)) != sizeof(header)) {
    disconnectSocket();
    return false;
  }
  if (!jsonPayload.isEmpty()) {
    const ssize_t n = ::write(fd_, jsonPayload.constData(), static_cast<size_t>(jsonPayload.size()));
    if (n != jsonPayload.size()) {
      disconnectSocket();
      return false;
    }
  }
  return true;
}

bool DiscordRpc::ensureConnected() {
  if (!enabled_ || clientId_.isEmpty()) return false;
  if (fd_ >= 0 && handshaken_) return true;
  disconnectSocket();

  const char* runtimeDir = std::getenv("XDG_RUNTIME_DIR");
  const QString base = runtimeDir ? QString::fromUtf8(runtimeDir)
                                  : QStringLiteral("/run/user/%1").arg(::getuid());

  for (int i = 0; i < 6; ++i) {
    const QString sockPath = QStringLiteral("%1/discord-ipc-%2").arg(base).arg(i);
    int s = ::socket(AF_UNIX, SOCK_STREAM | SOCK_NONBLOCK, 0);
    if (s < 0) continue;

    sockaddr_un addr{};
    addr.sun_family = AF_UNIX;
    const QByteArray pathBytes = sockPath.toUtf8();
    if (static_cast<size_t>(pathBytes.size()) >= sizeof(addr.sun_path)) {
      ::close(s);
      continue;
    }
    std::memcpy(addr.sun_path, pathBytes.constData(), static_cast<size_t>(pathBytes.size()) + 1);

    if (::connect(s, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) == 0) {
      fd_ = s;
      break;
    }
    ::close(s);
  }

  if (fd_ < 0) return false;

  QJsonObject hs;
  hs[QStringLiteral("v")] = 1;
  hs[QStringLiteral("client_id")] = clientId_;
  if (!sendFrame(0, QJsonDocument(hs).toJson(QJsonDocument::Compact))) {
    return false;
  }
  handshaken_ = true;
  return true;
}

void DiscordRpc::updateListening(const QString& title,
                                 const QString& artist,
                                 const QString& album,
                                 const QString& artworkUrl,
                                 qint64 positionMs,
                                 qint64 durationMs,
                                 bool playing) {
  if (!enabled_ || clientId_.isEmpty() || !playing || title.isEmpty()) {
    clearActivity();
    return;
  }
  if (!ensureConnected()) return;

  const qint64 nowSec = std::chrono::duration_cast<std::chrono::seconds>(
                            std::chrono::system_clock::now().time_since_epoch())
                            .count();

  QJsonObject activity;
  activity[QStringLiteral("type")] = 2;  // Listening
  activity[QStringLiteral("details")] = title;
  activity[QStringLiteral("state")] = artist;

  if (!artworkUrl.isEmpty() || !album.isEmpty()) {
    QJsonObject assets;
    if (!artworkUrl.isEmpty()) assets[QStringLiteral("large_image")] = artworkUrl;
    if (!album.isEmpty()) assets[QStringLiteral("large_text")] = album;
    activity[QStringLiteral("assets")] = assets;
  }

  if (durationMs > 0) {
    QJsonObject ts;
    const qint64 startSec = nowSec - (positionMs / 1000);
    ts[QStringLiteral("start")] = startSec;
    ts[QStringLiteral("end")] = startSec + (durationMs / 1000);
    activity[QStringLiteral("timestamps")] = ts;
  }

  QJsonObject args;
  args[QStringLiteral("pid")] = static_cast<qint64>(QCoreApplication::applicationPid());
  args[QStringLiteral("activity")] = activity;

  QJsonObject payload;
  payload[QStringLiteral("cmd")] = QStringLiteral("SET_ACTIVITY");
  payload[QStringLiteral("args")] = args;
  payload[QStringLiteral("nonce")] = QString::number(nonce_++);

  sendFrame(1, QJsonDocument(payload).toJson(QJsonDocument::Compact));
}

void DiscordRpc::clearActivity() {
  if (fd_ < 0 || !handshaken_) return;
  QJsonObject args;
  args[QStringLiteral("pid")] = static_cast<qint64>(QCoreApplication::applicationPid());

  QJsonObject payload;
  payload[QStringLiteral("cmd")] = QStringLiteral("SET_ACTIVITY");
  payload[QStringLiteral("args")] = args;
  payload[QStringLiteral("nonce")] = QString::number(nonce_++);

  sendFrame(1, QJsonDocument(payload).toJson(QJsonDocument::Compact));
}

}  // namespace orchard

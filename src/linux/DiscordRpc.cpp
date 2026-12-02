#include "DiscordRpc.h"

#include <QCoreApplication>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSocketNotifier>

#include <poll.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <cstring>

namespace orchard {

namespace {

bool looksLikeClientId(const QString& id) {
  static const QRegularExpression re(QStringLiteral("^[0-9]{15,22}$"));
  return re.match(id).hasMatch();
}

}  // namespace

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
    setStatus(QStringLiteral("Aus"));
  } else {
    // A previous connection may have died while the switch was off.
    disconnectSocket();
    setStatus(QStringLiteral("Bereit"));
  }
}

void DiscordRpc::setClientId(const QString& clientId) {
  const QString trimmed = clientId.trimmed();
  if (trimmed == clientId_) return;
  clientId_ = trimmed;
  disconnectSocket();
  if (clientId_.isEmpty()) {
    setStatus(QStringLiteral("Application-ID fehlt"));
  } else if (!looksLikeClientId(clientId_)) {
    setStatus(QStringLiteral("Application-ID ungültig"));
  } else {
    setStatus(QStringLiteral("Bereit"));
  }
}

void DiscordRpc::setStatus(const QString& status) {
  if (statusText_ == status) return;
  statusText_ = status;
  emit statusChanged();
}

void DiscordRpc::disconnectSocket() {
  if (notifier_) {
    notifier_->setEnabled(false);
    notifier_->deleteLater();
    notifier_ = nullptr;
  }
  if (fd_ >= 0) {
    ::close(fd_);
    fd_ = -1;
  }
  handshaken_ = false;
  ready_ = false;
  pendingActivity_.clear();
}

bool DiscordRpc::sendFrame(uint32_t opcode, const QByteArray& jsonPayload) {
  if (fd_ < 0) return false;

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

bool DiscordRpc::readFrame(uint32_t* opcode, QByteArray* payload, int timeoutMs) {
  if (fd_ < 0) return false;

  const auto deadline = std::chrono::steady_clock::now() +
                        std::chrono::milliseconds(timeoutMs);
  const auto remaining = [&]() {
    const auto left = std::chrono::duration_cast<std::chrono::milliseconds>(
                          deadline - std::chrono::steady_clock::now())
                          .count();
    return static_cast<int>(std::max<qint64>(0, left));
  };

  const auto readExact = [&](char* dst, size_t len) {
    size_t got = 0;
    while (got < len) {
      const ssize_t n = ::recv(fd_, dst + got, len - got, 0);
      if (n > 0) {
        got += static_cast<size_t>(n);
        continue;
      }
      if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
        const int left = remaining();
        if (left <= 0) return false;
        pollfd pfd{fd_, POLLIN, 0};
        if (::poll(&pfd, 1, left) <= 0) return false;
        continue;
      }
      return false;
    }
    return true;
  };

  uint32_t header[2] = {};
  if (!readExact(reinterpret_cast<char*>(header), sizeof(header))) return false;
  if (header[1] > (1u << 20)) return false;
  payload->resize(static_cast<int>(header[1]));
  if (header[1] > 0 && !readExact(payload->data(), static_cast<size_t>(header[1]))) {
    return false;
  }
  *opcode = header[0];
  return true;
}

void DiscordRpc::onSocketReadable() {
  while (fd_ >= 0) {
    uint32_t opcode = 0;
    QByteArray payload;
    if (!readFrame(&opcode, &payload, 0)) {
      // No complete frame is available yet. A later activation will parse it.
      return;
    }

    const QJsonObject message = QJsonDocument::fromJson(payload).object();
    if (opcode == 2 || message.contains(QStringLiteral("code")) ||
        message.value(QStringLiteral("evt")).toString() == QStringLiteral("ERROR")) {
      disconnectSocket();
      setStatus(QStringLiteral("Application-ID abgelehnt"));
      return;
    }
    if (opcode == 1 &&
        message.value(QStringLiteral("evt")).toString() == QStringLiteral("READY")) {
      ready_ = true;
      setStatus(QStringLiteral("Verbunden"));
      // Discord ignores SET_ACTIVITY sent before READY. Flush the latest
      // activity now, after the handshake has actually been accepted.
      if (!pendingActivity_.isEmpty()) {
        const QByteArray activity = pendingActivity_;
        pendingActivity_.clear();
        if (!sendFrame(1, activity)) {
          setStatus(QStringLiteral("Discord nicht erreichbar"));
          return;
        }
      }
    }
  }
}

bool DiscordRpc::ensureConnected() {
  if (!enabled_) {
    setStatus(QStringLiteral("Aus"));
    return false;
  }
  if (clientId_.isEmpty()) {
    setStatus(QStringLiteral("Application-ID fehlt"));
    return false;
  }
  if (!looksLikeClientId(clientId_)) {
    setStatus(QStringLiteral("Application-ID ungültig"));
    return false;
  }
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

  if (fd_ < 0) {
    setStatus(QStringLiteral("Discord nicht erreichbar"));
    return false;
  }

  QJsonObject hs;
  hs[QStringLiteral("v")] = 1;
  hs[QStringLiteral("client_id")] = clientId_;
  if (!sendFrame(0, QJsonDocument(hs).toJson(QJsonDocument::Compact))) {
    setStatus(QStringLiteral("Discord nicht erreichbar"));
    return false;
  }

  // Reading the READY/CLOSE response must not block the GUI thread. Activities
  // are queued until READY; Discord ignores SET_ACTIVITY sent before it.
  notifier_ = new QSocketNotifier(fd_, QSocketNotifier::Read, this);
  connect(notifier_, &QSocketNotifier::activated, this, &DiscordRpc::onSocketReadable);
  handshaken_ = true;
  ready_ = false;
  setStatus(QStringLiteral("Verbinde…"));
  return true;
}

void DiscordRpc::updateListening(const QString& title,
                                 const QString& artist,
                                 const QString& album,
                                 const QString& artworkUrl,
                                 qint64 positionMs,
                                 qint64 durationMs,
                                 bool playing) {
  if (!enabled_) {
    setStatus(QStringLiteral("Aus"));
    clearActivity();
    return;
  }
  if (clientId_.isEmpty()) {
    setStatus(QStringLiteral("Application-ID fehlt"));
    clearActivity();
    return;
  }
  if (!playing || title.isEmpty()) {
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

  const QByteArray frame = QJsonDocument(payload).toJson(QJsonDocument::Compact);
  if (!ready_) {
    pendingActivity_ = frame;
    return;
  }
  if (!sendFrame(1, frame)) {
    setStatus(QStringLiteral("Discord nicht erreichbar"));
  }
}

void DiscordRpc::clearActivity() {
  pendingActivity_.clear();
  if (!ready_) return;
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

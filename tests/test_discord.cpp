#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QThread>

#include <poll.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

#include <atomic>
#include <cstdio>
#include <cstring>
#include <string>
#include <thread>

#include "linux/DiscordRpc.h"

namespace {

int failures = 0;

void check(bool condition, const char* what) {
  if (!condition) {
    std::fprintf(stderr, "FAIL: %s\n", what);
    ++failures;
  }
}

bool readExact(int fd, void* dst, size_t len) {
  size_t got = 0;
  while (got < len) {
    const ssize_t n = ::read(fd, static_cast<char*>(dst) + got, len - got);
    if (n <= 0) return false;
    got += static_cast<size_t>(n);
  }
  return true;
}

bool readFrame(int fd, std::string* payload) {
  uint32_t header[2] = {};
  if (!readExact(fd, header, sizeof(header))) return false;
  payload->assign(header[1], '\0');
  return header[1] == 0 || readExact(fd, payload->data(), header[1]);
}

void sendReady(int fd) {
  const std::string body = R"({"cmd":"DISPATCH","evt":"READY","data":{}})";
  uint32_t header[2] = {1, static_cast<uint32_t>(body.size())};
  ::write(fd, header, sizeof(header));
  ::write(fd, body.data(), body.size());
}

std::string makeServerPath() {
  const QByteArray dir = QDir::tempPath().toUtf8() + "/orchard-discord-test";
  QDir().mkpath(QString::fromUtf8(dir));
  return (dir + "/discord-ipc-0").toStdString();
}

}  // namespace

int main(int argc, char** argv) {
  QCoreApplication app(argc, argv);

  {
    orchard::DiscordRpc rpc;
    check(rpc.clientId() == QLatin1String(orchard::DiscordRpc::kDefaultClientId),
          "default Discord Application ID is preconfigured");
    check(rpc.statusText() == QStringLiteral("Ready"),
          "default state is Ready");
    rpc.setClientId(QStringLiteral("not-an-id"));
    check(rpc.statusText() == QStringLiteral("Invalid Application ID"),
          "invalid id is rejected immediately");
    rpc.setClientId(QString());
    check(rpc.statusText() == QStringLiteral("Missing Application ID"),
          "empty id is reported");
    rpc.updateListening(QStringLiteral("Title"), QStringLiteral("Artist"),
                        QStringLiteral("Album"), QString(), 0, 0, true);
    check(rpc.statusText() == QStringLiteral("Missing Application ID"),
          "empty id is not connected during playback");
  }

  const std::string path = makeServerPath();
  ::unlink(path.c_str());
  qputenv("XDG_RUNTIME_DIR", QFileInfo(QString::fromStdString(path)).path().toUtf8());

  std::atomic<bool> listening{false};
  std::atomic<bool> gotActivity{false};
  std::atomic<bool> activityBeforeReady{false};
  std::thread server([&]() {
    const int socketFd = ::socket(AF_UNIX, SOCK_STREAM, 0);
    if (socketFd < 0) return;
    sockaddr_un addr{};
    addr.sun_family = AF_UNIX;
    std::strncpy(addr.sun_path, path.c_str(), sizeof(addr.sun_path) - 1);
    if (::bind(socketFd, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0 ||
        ::listen(socketFd, 1) != 0) {
      ::close(socketFd);
      return;
    }
    listening = true;
    const int client = ::accept(socketFd, nullptr, nullptr);
    if (client >= 0) {
      std::string handshake;
      if (readFrame(client, &handshake)) {
        // The client must not send SET_ACTIVITY before READY. Give it a
        // chance to violate the order, then send READY and expect the queued
        // activity afterwards.
        pollfd pending{client, POLLIN, 0};
        if (::poll(&pending, 1, 150) > 0) {
          std::string early;
          activityBeforeReady = readFrame(client, &early) &&
                                early.find("SET_ACTIVITY") != std::string::npos;
        }
        sendReady(client);
        std::string activity;
        if (readFrame(client, &activity)) {
          gotActivity = activity.find("SET_ACTIVITY") != std::string::npos;
        }
      }
      ::close(client);
    }
    ::close(socketFd);
  });

  QElapsedTimer wait;
  wait.start();
  while (!listening && wait.elapsed() < 1000) QThread::msleep(2);

  {
    orchard::DiscordRpc rpc;
    rpc.setClientId(QStringLiteral("345229890980937739"));
    rpc.updateListening(QStringLiteral("Title"), QStringLiteral("Artist"),
                        QStringLiteral("Album"), QString(), 1000, 30000, true);
    check(rpc.statusText() == QStringLiteral("Connecting…"),
          "handshake starts without claiming a connection");

    wait.restart();
    while (rpc.statusText() != QStringLiteral("Connected") && wait.elapsed() < 1000) {
      QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
      QThread::msleep(2);
    }
    check(rpc.statusText() == QStringLiteral("Connected"),
          "READY moves the transport to connected");
  }

  if (server.joinable()) server.join();
  check(!activityBeforeReady, "SET_ACTIVITY is not sent before READY");
  check(gotActivity, "SET_ACTIVITY is sent after READY");

  if (failures != 0) {
    std::fprintf(stderr, "%d Discord RPC test(s) failed\n", failures);
    return 1;
  }
  std::puts("Discord RPC OK");
  return 0;
}

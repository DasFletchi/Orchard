#include <QApplication>
#include <QIcon>
#include <QMainWindow>
#include <QNetworkCookie>
#include <QPushButton>
#include <QStatusBar>
#include <QTimer>
#include <QUrl>
#include <QVBoxLayout>
#include <QWebEngineCookieStore>
#include <QWebEnginePage>
#include <QWebEngineProfile>
#include <QWebEngineSettings>
#include <QWebEngineView>
#include <QWidget>

#include <iostream>

namespace {

void configureWebSettings(QWebEngineSettings* s) {
  if (!s) return;
  s->setAttribute(QWebEngineSettings::JavascriptEnabled, true);
  s->setAttribute(QWebEngineSettings::JavascriptCanOpenWindows, true);
  s->setAttribute(QWebEngineSettings::LocalStorageEnabled, true);
  s->setAttribute(QWebEngineSettings::JavascriptCanAccessClipboard, true);
}

class AuthWebPage final : public QWebEnginePage {
 public:
  AuthWebPage(QWebEngineProfile* profile,
              std::function<void(const QString&)> onToken,
              QObject* parent = nullptr)
      : QWebEnginePage(profile, parent), onToken_(std::move(onToken)) {}

 protected:
  void javaScriptConsoleMessage(JavaScriptConsoleMessageLevel /*level*/,
                                const QString& message,
                                int /*lineNumber*/,
                                const QString& /*sourceID*/) override {
    static constexpr const char kPrefix[] = "ORCHARD_TOKEN:";
    if (message.startsWith(QLatin1String(kPrefix))) {
      const QString tok = message.mid(static_cast<int>(sizeof(kPrefix) - 1)).trimmed();
      if (!tok.isEmpty() && onToken_) {
        onToken_(tok);
      }
    }
  }

  QWebEnginePage* createWindow(WebWindowType /*type*/) override {
    auto* popup = new QWebEngineView();
    popup->setAttribute(Qt::WA_DeleteOnClose);
    popup->setWindowTitle(QStringLiteral("Apple Account — Anmeldung"));
    popup->resize(520, 700);
    configureWebSettings(popup->settings());

    auto* page = new AuthWebPage(profile(), onToken_, popup);
    connect(page, &QWebEnginePage::windowCloseRequested, popup, &QWidget::close);
    popup->setPage(page);
    popup->show();
    popup->raise();
    popup->activateWindow();
    return page;
  }

 private:
  std::function<void(const QString&)> onToken_;
};

QString buildMinimalAuthHtml(const QString& developerToken) {
  QString escapedTok = developerToken;
  escapedTok.replace(QLatin1Char('\\'), QStringLiteral("\\\\"));
  escapedTok.replace(QLatin1Char('"'), QStringLiteral("\\\""));

  return QStringLiteral(R"HTML(<!DOCTYPE html>
<html lang="de">
<head>
  <meta charset="utf-8" />
  <title>Orchard — Apple Music Anmeldung</title>
  <style>
    html, body {
      margin: 0; padding: 0; height: 100%;
      background: #0b0c0f; color: #f2f4f8;
      font-family: -apple-system, BlinkMacSystemFont, "Inter", sans-serif;
      display: flex; align-items: center; justify-content: center;
    }
    .card {
      width: 380px; padding: 28px; border-radius: 12px;
      background: #14171d; border: 1px solid #262b36;
      text-align: center;
    }
    h1 { font-size: 17px; margin: 0 0 8px; font-weight: 600; }
    p { font-size: 13px; color: #8e96a8; line-height: 1.45; margin: 0 0 20px; }
    button {
      background: #fa2d48; color: #fff; border: 0; border-radius: 8px;
      padding: 10px 18px; font-size: 13px; font-weight: 600; cursor: pointer;
    }
    button:hover { background: #ff3e57; }
    #status { margin-top: 14px; font-size: 12px; color: #8e96a8; }
  </style>
  <script src="https://music.apple.com/includes/js-cdn/musickit/v3/musickit.js"></script>
</head>
<body>
  <div class="card">
    <h1>Mit Apple Music anmelden</h1>
    <p>Melde dich im Apple-Fenster mit deinem Apple Account an. Dieses Fenster schließt sich danach automatisch.</p>
    <button id="btn" onclick="startAuth()">Apple-Anmeldefenster öffnen</button>
    <div id="status">Initialisiere MusicKit…</div>
  </div>
  <script>
    const DEV_TOKEN = "%1";
    let mkReady = false;

    async function initMk() {
      const st = document.getElementById("status");
      if (!window.MusicKit) {
        st.textContent = "Warte auf Apple MusicKit…";
        setTimeout(initMk, 250);
        return;
      }
      try {
        await MusicKit.configure({
          developerToken: DEV_TOKEN,
          app: { name: "Orchard", build: "0.1.0" }
        });
        mkReady = true;
        const existing = MusicKit.getInstance().musicUserToken;
        if (existing) {
          console.log("ORCHARD_TOKEN:" + existing);
          st.textContent = "Token gefunden — verbinde…";
          return;
        }
        st.textContent = "Öffne Apple-Login…";
        startAuth();
      } catch (e) {
        st.textContent = "Fehler beim Laden von MusicKit: " + (e && e.message ? e.message : e);
      }
    }

    async function startAuth() {
      const st = document.getElementById("status");
      if (!mkReady) return;
      try {
        st.textContent = "Warte auf Anmeldung im Apple-Fenster…";
        const token = await MusicKit.getInstance().authorize();
        if (token) {
          console.log("ORCHARD_TOKEN:" + token);
          st.textContent = "Angemeldet!";
        } else {
          st.textContent = "Kein Token erhalten — bitte erneut versuchen.";
        }
      } catch (e) {
        st.textContent = "Anmeldung abgebrochen oder fehlgeschlagen — klicke oben zum Wiederholen.";
      }
    }

    window.addEventListener("load", initMk);
  </script>
</body>
</html>)HTML")
      .arg(escapedTok);
}

}  // namespace

int main(int argc, char* argv[]) {
  QApplication app(argc, argv);
  app.setApplicationName(QStringLiteral("orchard-auth"));
  app.setDesktopFileName(QStringLiteral("orchard"));
  QIcon appIcon;
  appIcon.addFile(QStringLiteral(":/icons/apple-music-icon-32.png"), QSize(32, 32));
  appIcon.addFile(QStringLiteral(":/icons/apple-music-icon-64.png"), QSize(64, 64));
  appIcon.addFile(QStringLiteral(":/icons/apple-music-icon-256.png"), QSize(256, 256));
  appIcon.addFile(QStringLiteral(":/icons/apple-music-icon.svg"));
  app.setWindowIcon(appIcon);

  const QString devToken = argc > 1 ? QString::fromUtf8(argv[1]).trimmed() : QString();

  auto* profile = new QWebEngineProfile(&app);
  profile->setHttpUserAgent(QStringLiteral(
      "Mozilla/5.0 (X11; Linux x86_64) AppleWebKit/537.36 "
      "(KHTML, like Gecko) Chrome/130.0.0.0 Safari/537.36"));
  configureWebSettings(profile->settings());

  auto* window = new QMainWindow();
  window->setWindowTitle(QStringLiteral("Apple Music Anmeldung"));
  window->resize(460, 320);

  bool captured = false;
  auto emitAndQuit = [&](const QString& tok) {
    if (captured || tok.isEmpty()) return;
    captured = true;
    std::cout << "MEDIA_USER_TOKEN=" << tok.toStdString() << std::endl;
    QTimer::singleShot(150, &app, &QApplication::quit);
  };

  auto* view = new QWebEngineView(window);
  configureWebSettings(view->settings());
  auto* page = new AuthWebPage(profile, emitAndQuit, view);
  view->setPage(page);

  window->setCentralWidget(view);
  window->statusBar()->showMessage(QStringLiteral("Schließt automatisch nach der Anmeldung."));

  QObject::connect(profile->cookieStore(), &QWebEngineCookieStore::cookieAdded, &app,
                   [&](const QNetworkCookie& cookie) {
                     if (cookie.name() == QByteArrayLiteral("media-user-token") &&
                         !cookie.value().isEmpty()) {
                       emitAndQuit(QString::fromUtf8(cookie.value()));
                     }
                   });

  if (!devToken.isEmpty()) {
    view->setHtml(buildMinimalAuthHtml(devToken), QUrl(QStringLiteral("https://music.apple.com/")));
  } else {
    window->resize(960, 700);
    view->setUrl(QUrl(QStringLiteral("https://music.apple.com")));
  }

  window->show();
  return app.exec();
}

#include <QApplication>
#include <QIcon>
#include <QMainWindow>
#include <QNetworkCookie>
#include <QRegularExpression>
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

// Apple's sign-in sheet waits for PublicKeyCredential.getClientCapabilities()
// before it advances past the email step. QtWebEngine never settles that
// promise (qutebrowser issues #8833 / #8930), so the sheet spins forever right
// after Enter. Disabling WebAuthn makes Apple fall back to the password flow.
void configureChromiumFlags() {
  const QStringList disabledFeatures = {QStringLiteral("WebAuth"),
                                        QStringLiteral("WebAuthentication")};
  QString flags = QString::fromLocal8Bit(qgetenv("QTWEBENGINE_CHROMIUM_FLAGS"));

  static const QRegularExpression disableRe(
      QStringLiteral("--disable-features=([^\\s]+)"));
  const auto match = disableRe.match(flags);
  if (match.hasMatch()) {
    QStringList features = match.captured(1).split(QLatin1Char(','), Qt::SkipEmptyParts);
    for (const QString& feature : disabledFeatures) {
      if (!features.contains(feature, Qt::CaseInsensitive)) features.append(feature);
    }
    flags.replace(match.capturedStart(1), match.capturedLength(1),
                  features.join(QLatin1Char(',')));
  } else {
    if (!flags.trimmed().isEmpty()) flags.append(QLatin1Char(' '));
    flags.append(QStringLiteral("--disable-features=") + disabledFeatures.join(QLatin1Char(',')));
  }

  qputenv("QTWEBENGINE_CHROMIUM_FLAGS", flags.toLocal8Bit());
}

void configureWebSettings(QWebEngineSettings* s) {
  if (!s) return;
  s->setAttribute(QWebEngineSettings::JavascriptEnabled, true);
  s->setAttribute(QWebEngineSettings::JavascriptCanOpenWindows, true);
  s->setAttribute(QWebEngineSettings::LocalStorageEnabled, true);
  s->setAttribute(QWebEngineSettings::JavascriptCanAccessClipboard, true);
  s->setAttribute(QWebEngineSettings::FullScreenSupportEnabled, true);
  s->setAttribute(QWebEngineSettings::DnsPrefetchEnabled, true);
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
    popup->setWindowTitle(QStringLiteral("Apple Music — Sign In"));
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
<html lang="en">
<head>
  <meta charset="utf-8" />
  <title>Orchard — Apple Music Sign In</title>
  <style>
    html, body {
      margin: 0; padding: 0; height: 100%;
      background: #071224; color: #f3f8ff;
      font-family: -apple-system, BlinkMacSystemFont, "Inter", sans-serif;
      display: flex; align-items: center; justify-content: center;
    }
    .card {
      width: 380px; padding: 28px; border-radius: 12px;
      background: #0e2442; border: 1px solid #274c7b;
      text-align: center;
    }
    .icon {
      width: 46px; height: 46px; margin: 0 auto 14px; border-radius: 14px;
      background: #122b50; border: 1px solid #2b5a94;
      display: flex; align-items: center; justify-content: center;
    }
    .icon svg { width: 24px; height: 24px; }
    h1 { font-size: 17px; margin: 0 0 8px; font-weight: 600; }
    p { font-size: 13px; color: #a9c2e6; line-height: 1.45; margin: 0 0 20px; }
    button {
      background: #1a66d6; color: #fff; border: 0; border-radius: 8px;
      padding: 10px 18px; font-size: 13px; font-weight: 600; cursor: pointer;
    }
    button:hover { background: #1457bf; }
    a { color: #8cc8ff; font-size: 12px; }
    #status { margin-top: 14px; font-size: 12px; color: #86a9d6; }
    #fallback { margin-top: 10px; display: none; }
  </style>
  <script src="https://music.apple.com/includes/js-cdn/musickit/v3/musickit.js"></script>
</head>
<body>
  <div class="card">
    <div class="icon" aria-hidden="true">
      <svg viewBox="0 0 24 24" fill="none" stroke="#8cc8ff" stroke-width="1.8" stroke-linecap="round" stroke-linejoin="round"><path d="M9 18V5l12-2v13"/><circle cx="6" cy="18" r="3"/><circle cx="18" cy="16" r="3"/></svg>
    </div>
    <h1>Sign in to Apple Music</h1>
    <p>Sign in with your Apple Account in the Apple window. This window will close automatically afterward.</p>
    <button id="btn" onclick="startAuth()">Open Apple Sign-In Window</button>
    <div id="status">Initializing MusicKit…</div>
    <div id="fallback">
      <a id="fallbackLink" href="https://music.apple.com/">Sign in directly on music.apple.com</a>
    </div>
  </div>
  <script>
    const DEV_TOKEN = "%1";
    let mkReady = false;

    async function initMk() {
      const st = document.getElementById("status");
      if (!window.MusicKit) {
        st.textContent = "Waiting for Apple MusicKit…";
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
          st.textContent = "Token found — connecting…";
          return;
        }
        st.textContent = "Opening Apple login…";
        startAuth();
      } catch (e) {
        st.textContent = "Failed to load MusicKit: " + (e && e.message ? e.message : e);
        document.getElementById("fallback").style.display = "block";
      }
    }

    async function startAuth() {
      const st = document.getElementById("status");
      if (!mkReady) return;
      try {
        st.textContent = "Waiting for sign-in in the Apple window…";
        const token = await MusicKit.getInstance().authorize();
        if (token) {
          console.log("ORCHARD_TOKEN:" + token);
          st.textContent = "Signed in!";
        } else {
          st.textContent = "No token received — please try again.";
        }
      } catch (e) {
        st.textContent = "Sign-in cancelled or failed — click above to retry.";
      }
    }

    function showFallback() {
      const fallback = document.getElementById("fallback");
      if (fallback.style.display === "block") return;
      fallback.style.display = "block";
      const st = document.getElementById("status");
      if (!st.textContent.includes("Signed in")) {
        st.textContent = "If the Apple window stays blank, use the direct sign-in link below.";
      }
    }

    window.addEventListener("load", () => {
      initMk();
      setTimeout(showFallback, 12000);
    });
  </script>
</body>
</html>)HTML")
      .arg(escapedTok);
}

}  // namespace

int main(int argc, char* argv[]) {
  // Must run before QApplication constructs the QtWebEngine process.
  configureChromiumFlags();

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

  // Deliberately off-the-record: every "Anmelden" starts a clean Apple
  // session, so signing out and switching Apple accounts really works. The
  // WebAuthn flag above is what fixes the stuck login, not a persistent jar.
  auto* profile = new QWebEngineProfile(&app);

  // Keep the real Chromium version from QtWebEngine, only hide the Qt token.
  QString userAgent = profile->httpUserAgent();
  userAgent.remove(QRegularExpression(QStringLiteral("\\s*QtWebEngine/[\\d.]+")));
  profile->setHttpUserAgent(userAgent);
  configureWebSettings(profile->settings());

  auto* window = new QMainWindow();
  window->setWindowTitle(QStringLiteral("Apple Music Sign In"));
  window->resize(460, 340);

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
  window->statusBar()->showMessage(QStringLiteral("Closes automatically after sign-in."));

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

#include <QApplication>
#include <QMainWindow>
#include <QNetworkCookie>
#include <QPointer>
#include <QStatusBar>
#include <QTimer>
#include <QUrl>
#include <QWebEngineCookieStore>
#include <QWebEnginePage>
#include <QWebEngineProfile>
#include <QWebEngineSettings>
#include <QWebEngineView>

#include <iostream>

namespace {

class AuthWebPage final : public QWebEnginePage {
 public:
  AuthWebPage(QWebEngineProfile* profile, QObject* parent = nullptr)
      : QWebEnginePage(profile, parent) {}

 protected:
  QWebEnginePage* createWindow(WebWindowType /*type*/) override {
    auto* popup = new QWebEngineView();
    popup->setAttribute(Qt::WA_DeleteOnClose);
    popup->setWindowTitle(QStringLiteral("Apple Account — Orchard Login"));
    popup->resize(500, 680);
    auto* page = new AuthWebPage(profile(), popup);
    popup->setPage(page);
    popup->show();
    return page;
  }
};

}  // namespace

int main(int argc, char* argv[]) {
  QApplication app(argc, argv);
  app.setApplicationName(QStringLiteral("orchard-auth"));

  auto* profile = new QWebEngineProfile(&app);  // Off-the-record ephemeral profile
  profile->setHttpUserAgent(QStringLiteral(
      "Mozilla/5.0 (X11; Linux x86_64) AppleWebKit/537.36 "
      "(KHTML, like Gecko) Chrome/130.0.0.0 Safari/537.36"));

  auto* window = new QMainWindow();
  window->setWindowTitle(QStringLiteral("Orchard — Mit Apple Music anmelden"));
  window->resize(980, 720);

  auto* view = new QWebEngineView(window);
  auto* page = new AuthWebPage(profile, view);
  view->setPage(page);
  view->settings()->setAttribute(QWebEngineSettings::JavascriptCanOpenWindows, true);

  window->setCentralWidget(view);
  window->statusBar()->showMessage(
      QStringLiteral("Bitte oben rechts auf 'Anmelden' klicken — Fenster schließt automatisch nach dem Login."));

  bool captured = false;
  QObject::connect(profile->cookieStore(), &QWebEngineCookieStore::cookieAdded, &app,
                   [&](const QNetworkCookie& cookie) {
                     if (captured) return;
                     if (cookie.name() == QByteArrayLiteral("media-user-token") &&
                         !cookie.value().isEmpty()) {
                       captured = true;
                       std::cout << "MEDIA_USER_TOKEN=" << cookie.value().toStdString()
                                 << std::endl;
                       QTimer::singleShot(250, &app, &QApplication::quit);
                     }
                   });

  view->setUrl(QUrl(QStringLiteral("https://music.apple.com")));
  window->show();
  return app.exec();
}

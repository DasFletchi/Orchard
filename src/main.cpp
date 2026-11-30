#include <QGuiApplication>
#include <QIcon>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>

#include "ui/AppController.h"
#include "ui/ArtworkProvider.h"

int main(int argc, char* argv[]) {
  QGuiApplication app(argc, argv);
  app.setOrganizationName(QStringLiteral("Orchard"));
  app.setApplicationName(QStringLiteral("orchard"));
  app.setApplicationDisplayName(QStringLiteral("Orchard"));
  app.setDesktopFileName(QStringLiteral("orchard"));
  app.setWindowIcon(QIcon(QStringLiteral(":/qml/assets/apple-music-icon.svg")));

  // Prevent Qt from injecting default Breeze/Fusion widget styling onto custom QML primitives.
  QQuickStyle::setStyle(QStringLiteral("Basic"));

  orchard::AppController controller;

  QQmlApplicationEngine engine;
  engine.addImageProvider(QStringLiteral("art"), new orchard::ArtworkProvider());
  engine.rootContext()->setContextProperty(QStringLiteral("app"), &controller);

  QObject::connect(
      &engine, &QQmlApplicationEngine::objectCreationFailed, &app,
      []() { QCoreApplication::exit(-1); }, Qt::QueuedConnection);

  engine.load(QUrl(QStringLiteral("qrc:/qml/Main.qml")));
  return app.exec();
}

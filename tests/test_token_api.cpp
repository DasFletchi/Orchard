#include <QCoreApplication>
#include <cassert>
#include <iostream>

#include "../src/core/HttpClient.h"
#include "../src/core/TokenStore.h"

int main(int argc, char* argv[]) {
  QCoreApplication app(argc, argv);
  app.setApplicationName(QStringLiteral("orchard-test"));

  orchard::TokenStore store;
  QString err;
  const bool ok = store.refreshDeveloperTokenSync(&err);
  if (!ok) {
    std::cerr << "Token fetch failed: " << err.toStdString() << "\n";
    return 1;
  }
  std::cout << "DeveloperToken len=" << store.developerToken().size() << "\n";

  const auto resp = orchard::HttpClient::get(
      "https://api.music.apple.com/v1/catalog/de/charts?types=albums&limit=3",
      {{"Authorization", "Bearer " + store.developerToken().toStdString()},
       {"Origin", "https://music.apple.com"}});
  std::cout << "Catalog API HTTP=" << resp.statusCode << " bytes=" << resp.body.size() << "\n";
  assert(resp.ok());
  return 0;
}

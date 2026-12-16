#include <QCoreApplication>
#include <QDir>
#include <QEventLoop>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTimer>

#include <atomic>
#include <cassert>
#include <cstdio>
#include <mutex>
#include <string>
#include <vector>

#include "core/AppleMusicClient.h"
#include "core/HttpClient.h"
#include "core/LocalCache.h"
#include "core/TokenStore.h"

namespace {
std::mutex gMutex;
std::vector<std::string> gRequests;
std::atomic<int> gStatus{200};

orchard::HttpResponse okBody(const std::string& body) {
  orchard::HttpResponse resp;
  resp.statusCode = gStatus.load();
  resp.body.assign(body.begin(), body.end());
  return resp;
}

void waitFor(int& counter, int target) {
  QEventLoop loop;
  QTimer poll;
  QObject::connect(&poll, &QTimer::timeout, [&]() {
    if (counter >= target) loop.quit();
  });
  poll.start(10);
  QTimer::singleShot(3000, &loop, &QEventLoop::quit);
  loop.exec();
}
}  // namespace

namespace orchard {

HttpResponse HttpClient::get(const std::string& url, const HeaderList&, const std::atomic<bool>*,
                             bool, uint64_t, uint64_t) {
  {
    std::lock_guard<std::mutex> lock(gMutex);
    gRequests.push_back(url);
  }
  if (url == "https://amp-api.music.apple.com/v1/me/library/songs?limit=100") {
    return okBody(R"JSON({"data":[{"id":"s1","type":"library-songs","attributes":{"name":"One"}},{"id":"s2","type":"library-songs","attributes":{"name":"Two"}}],"next":"/v1/me/library/songs?offset=2&limit=2"})JSON");
  }
  if (url == "https://amp-api.music.apple.com/v1/me/library/songs?offset=2&limit=2") {
    return okBody(R"JSON({"data":[{"id":"s2","type":"library-songs","attributes":{"name":"Two (dup)"}},{"id":"s3","type":"library-songs","attributes":{"name":"Three"}}],"next":"https://amp-api.music.apple.com/v1/me/library/songs?offset=4&limit=2"})JSON");
  }
  if (url == "https://amp-api.music.apple.com/v1/me/library/songs?offset=4&limit=2") {
    return okBody(R"JSON({"data":[{"id":"s4","type":"library-songs","attributes":{"name":"Four"}}]})JSON");
  }
  if (url == "https://amp-api.music.apple.com/v1/me/library/albums?limit=100") {
    return okBody(R"JSON({"data":[{"id":"a1","type":"library-albums","attributes":{"name":"A1","artistName":"X"}},{"id":"a2","type":"library-albums","attributes":{"name":"A2","artistName":"Y"}}],"next":"/v1/me/library/albums?offset=2&limit=100"})JSON");
  }
  if (url == "https://amp-api.music.apple.com/v1/me/library/albums?offset=2&limit=100") {
    return okBody(R"JSON({"data":[{"id":"a3","type":"library-albums","attributes":{"name":"A3","artistName":"Z"}}]})JSON");
  }
  if (url == "https://amp-api.music.apple.com/v1/me/library/playlists?limit=100") {
    return okBody(R"JSON({"data":[{"id":"p1","type":"library-playlists","attributes":{"name":"P1"}}],"next":"/v1/me/library/playlists?offset=1&limit=100"})JSON");
  }
  if (url == "https://amp-api.music.apple.com/v1/me/library/playlists?offset=1&limit=100") {
    return okBody(R"JSON({"data":[{"id":"p2","type":"library-playlists","attributes":{"name":"P2"}}]})JSON");
  }
  if (url == "https://amp-api.music.apple.com/v1/catalog/de/playlists/pl.big") {
    return okBody(R"JSON({"data":[{"id":"pl.big","type":"playlists","attributes":{"name":"Big Playlist","curatorName":"Me"},"relationships":{"tracks":{"data":[{"id":"t1","type":"songs","attributes":{"name":"T1","artistName":"A","durationInMillis":1000}},{"id":"t2","type":"songs","attributes":{"name":"T2","artistName":"A","durationInMillis":1000}}],"next":"/v1/catalog/de/playlists/pl.big/tracks?offset=2"}}}]})JSON");
  }
  if (url == "https://amp-api.music.apple.com/v1/catalog/de/playlists/pl.big/tracks?offset=2") {
    return okBody(R"JSON({"data":[{"id":"t2","type":"songs","attributes":{"name":"T2 dup","artistName":"A","durationInMillis":1000}},{"id":"t3","type":"songs","attributes":{"name":"T3","artistName":"A","durationInMillis":1000}}]})JSON");
  }
  gStatus.store(404);
  return okBody(R"JSON({"errors":[{"status":"404"}]})JSON");
}

HttpResponse HttpClient::postJson(const std::string&, const std::string&, const HeaderList&,
                                  const std::atomic<bool>*) {
  return okBody("{}");
}

HttpResponse HttpClient::putJson(const std::string&, const std::string&, const HeaderList&,
                                 const std::atomic<bool>*) {
  return okBody("{}");
}

HttpResponse HttpClient::del(const std::string&, const HeaderList&, const std::atomic<bool>*) {
  return okBody("{}");
}

}  // namespace orchard

static void writeSession() {
  const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation);
  QDir().mkpath(dir);
  QFile f(dir + QStringLiteral("/session.json"));
  assert(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
  QJsonObject obj;
  obj[QStringLiteral("developerToken")] = QStringLiteral("dev");
  obj[QStringLiteral("musicUserToken")] =
      QStringLiteral("user-token-123456789012345678901234567890");
  obj[QStringLiteral("storefront")] = QStringLiteral("de");
  f.write(QJsonDocument(obj).toJson(QJsonDocument::Compact));
}

int main(int argc, char** argv) {
  QTemporaryDir tempDir;
  assert(tempDir.isValid());
  qputenv("XDG_CONFIG_HOME", (tempDir.path() + QStringLiteral("/config")).toUtf8());
  qputenv("XDG_CACHE_HOME", (tempDir.path() + QStringLiteral("/cache")).toUtf8());

  QCoreApplication app(argc, argv);
  app.setApplicationName(QStringLiteral("orchard-pagination-test"));
  writeSession();

  orchard::TokenStore tokens;
  assert(tokens.loadFromDisk());
  assert(tokens.isSignedIn());
  orchard::LocalCache cache;
  assert(cache.open());
  orchard::AppleMusicClient client(&tokens, &cache);

  QVector<orchard::TrackItem> gotSongs;
  int songSignals = 0;
  QObject::connect(&client, &orchard::AppleMusicClient::librarySongsLoaded, &app,
                   [&](const QVector<orchard::TrackItem>& songs) {
                     gotSongs = songs;
                     ++songSignals;
                   });
  QVector<orchard::CollectionItem> gotAlbums;
  int albumSignals = 0;
  QObject::connect(&client, &orchard::AppleMusicClient::libraryAlbumsLoaded, &app,
                   [&](const QVector<orchard::CollectionItem>& albums) {
                     gotAlbums = albums;
                     ++albumSignals;
                   });
  QVector<orchard::CollectionItem> gotPlaylists;
  int playlistSignals = 0;
  QObject::connect(&client, &orchard::AppleMusicClient::libraryPlaylistsLoaded, &app,
                   [&](const QVector<orchard::CollectionItem>& playlists) {
                     gotPlaylists = playlists;
                     ++playlistSignals;
                   });

  client.fetchLibrarySongs(false);
  client.fetchLibraryAlbums(false);
  client.fetchLibraryPlaylists(false);
  {
    int done = 0;
    QEventLoop loop;
    QTimer poll;
    QObject::connect(&poll, &QTimer::timeout, [&]() {
      done = (songSignals >= 1 ? 1 : 0) + (albumSignals >= 1 ? 1 : 0) +
             (playlistSignals >= 1 ? 1 : 0);
      if (done == 3) loop.quit();
    });
    poll.start(10);
    QTimer::singleShot(3000, &loop, &QEventLoop::quit);
    loop.exec();
  }

  assert(songSignals == 1);
  assert(gotSongs.size() == 4);
  assert(gotSongs[0].id == QStringLiteral("s1"));
  assert(gotSongs[1].id == QStringLiteral("s2"));
  assert(gotSongs[2].id == QStringLiteral("s3"));
  assert(gotSongs[3].id == QStringLiteral("s4"));
  assert(gotSongs[2].title == QStringLiteral("Three"));
  assert(albumSignals == 1);
  assert(gotAlbums.size() == 3);
  assert(gotAlbums[2].title == QStringLiteral("A3"));
  assert(playlistSignals == 1);
  assert(gotPlaylists.size() == 2);
  assert(gotPlaylists[1].title == QStringLiteral("P2"));
  {
    std::lock_guard<std::mutex> lock(gMutex);
    assert(gRequests.size() == 7);
  }

  // A fresh merged cache must answer the next fetch without any network call.
  orchard::AppleMusicClient cachedClient(&tokens, &cache);
  QVector<orchard::TrackItem> cachedSongs;
  int cachedSignals = 0;
  QObject::connect(&cachedClient, &orchard::AppleMusicClient::librarySongsLoaded, &app,
                   [&](const QVector<orchard::TrackItem>& songs) {
                     cachedSongs = songs;
                     ++cachedSignals;
                   });
  cachedClient.fetchLibrarySongs(false);
  assert(cachedSignals == 1);
  assert(cachedSongs.size() == 4);
  {
    std::lock_guard<std::mutex> lock(gMutex);
    assert(gRequests.size() == 7);
  }

  // Playlist detail follows relationships.tracks.next and merges duplicates.
  orchard::AppleMusicClient detailClient(&tokens, &cache);
  orchard::CollectionItem gotDetail;
  int detailSignals = 0;
  QObject::connect(&detailClient, &orchard::AppleMusicClient::collectionDetailLoaded, &app,
                   [&](const orchard::CollectionItem& col) {
                     gotDetail = col;
                     ++detailSignals;
                   });
  detailClient.fetchCollectionDetail(QStringLiteral("pl.big"), true, false);
  waitFor(detailSignals, 1);
  assert(detailSignals == 1);
  assert(gotDetail.id == QStringLiteral("pl.big"));
  assert(gotDetail.tracks.size() == 3);
  assert(gotDetail.tracks[2].id == QStringLiteral("t3"));
  {
    std::lock_guard<std::mutex> lock(gMutex);
    assert(gRequests.size() == 9);
  }

  orchard::CollectionItem cachedDetail;
  int cachedDetailSignals = 0;
  QObject::connect(&detailClient, &orchard::AppleMusicClient::collectionDetailLoaded, &app,
                   [&](const orchard::CollectionItem& col) {
                     cachedDetail = col;
                     ++cachedDetailSignals;
                   });
  detailClient.fetchCollectionDetail(QStringLiteral("pl.big"), true, false);
  assert(cachedDetailSignals == 1);
  assert(cachedDetail.tracks.size() == 3);
  {
    std::lock_guard<std::mutex> lock(gMutex);
    assert(gRequests.size() == 9);
  }

  std::printf("pagination test ok: songs=%lld albums=%lld playlists=%lld detail=%lld\n",
              static_cast<long long>(gotSongs.size()), static_cast<long long>(gotAlbums.size()),
              static_cast<long long>(gotPlaylists.size()),
              static_cast<long long>(cachedDetail.tracks.size()));
  return 0;
}

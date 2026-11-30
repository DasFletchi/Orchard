#include "AppleMusicClient.h"

#include <QCryptographicHash>
#include <QCoreApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMetaObject>
#include <QPointer>
#include <QUrl>

#include <thread>

#include "HttpClient.h"
#include "LocalCache.h"
#include "TokenStore.h"

namespace orchard {

namespace {

QString formatArtwork(const QJsonObject& artwork, int size = 480) {
  QString url = artwork.value(QStringLiteral("url")).toString();
  if (url.isEmpty()) return {};
  url.replace(QStringLiteral("{w}"), QString::number(size));
  url.replace(QStringLiteral("{h}"), QString::number(size));
  url.replace(QStringLiteral("{f}"), QStringLiteral("jpg"));
  return url;
}

QString formatBgColor(const QJsonObject& artwork) {
  const QString bg = artwork.value(QStringLiteral("bgColor")).toString();
  if (bg.isEmpty()) return {};
  return bg.startsWith(QLatin1Char('#')) ? bg : (QLatin1Char('#') + bg);
}

/// Personal library responses must never be reused across accounts. Scoping the
/// cache key by the current music-user-token separates Alice's library from
/// Bob's on the same machine (and after a sign-out/sign-in cycle).
QString accountCacheScope(const TokenStore* tokens) {
  const QString token = tokens ? tokens->musicUserToken() : QString();
  if (token.isEmpty()) return QStringLiteral("anon");
  const QByteArray digest =
      QCryptographicHash::hash(token.toUtf8(), QCryptographicHash::Sha1).toHex().left(12);
  return QStringLiteral("u") + QString::fromLatin1(digest);
}

TrackItem parseTrack(const QJsonObject& obj) {
  TrackItem t;
  t.id = obj.value(QStringLiteral("id")).toString();
  const QString type = obj.value(QStringLiteral("type")).toString();
  t.isLibrary = type.startsWith(QStringLiteral("library-")) || t.id.startsWith(QStringLiteral("i."));

  const QJsonObject attr = obj.value(QStringLiteral("attributes")).toObject();
  const QJsonObject playParams = attr.value(QStringLiteral("playParams")).toObject();
  t.catalogId = playParams.value(QStringLiteral("catalogId")).toString();
  if (t.catalogId.isEmpty() && !t.isLibrary) {
    t.catalogId = t.id;
  }

  t.title = attr.value(QStringLiteral("name")).toString();
  t.artist = attr.value(QStringLiteral("artistName")).toString();
  t.album = attr.value(QStringLiteral("albumName")).toString();
  t.durationMs = static_cast<qint64>(attr.value(QStringLiteral("durationInMillis")).toDouble());
  t.trackNumber = attr.value(QStringLiteral("trackNumber")).toInt();
  t.hasLyrics = attr.value(QStringLiteral("hasLyrics")).toBool(true);

  const QJsonObject art = attr.value(QStringLiteral("artwork")).toObject();
  // Track art is only ever painted in small thumbnails (32–92 px); 160 px is
  // still 2x for the largest of those and costs ~4x fewer pixels than 320 px.
  t.artworkUrl = formatArtwork(art, 160);
  t.bgColorHex = formatBgColor(art);

  const QJsonArray previews = attr.value(QStringLiteral("previews")).toArray();
  if (!previews.isEmpty()) {
    t.previewUrl = previews.at(0).toObject().value(QStringLiteral("url")).toString();
  }

  const QJsonObject relAlbums =
      obj.value(QStringLiteral("relationships")).toObject().value(QStringLiteral("albums")).toObject();
  const QJsonArray albumData = relAlbums.value(QStringLiteral("data")).toArray();
  if (!albumData.isEmpty()) {
    const QJsonObject ao = albumData.at(0).toObject();
    t.albumId = ao.value(QStringLiteral("id")).toString();
    t.albumIsLibrary = ao.value(QStringLiteral("type")).toString().startsWith(QStringLiteral("library-"));
  }
  return t;
}

CollectionItem parseCollection(const QJsonObject& obj, int artSize = 480) {
  CollectionItem c;
  c.id = obj.value(QStringLiteral("id")).toString();
  const QString type = obj.value(QStringLiteral("type")).toString();
  c.isLibrary = type.startsWith(QStringLiteral("library-"));
  c.isPlaylist = type.contains(QStringLiteral("playlist"));

  const QJsonObject attr = obj.value(QStringLiteral("attributes")).toObject();
  const QJsonObject playParams = attr.value(QStringLiteral("playParams")).toObject();
  c.catalogId = playParams.value(QStringLiteral("catalogId")).toString();
  if (c.catalogId.isEmpty() && !c.isLibrary) c.catalogId = c.id;

  c.title = attr.value(QStringLiteral("name")).toString();
  c.subtitle = c.isPlaylist
                   ? attr.value(QStringLiteral("curatorName")).toString(QStringLiteral("Playlist"))
                   : attr.value(QStringLiteral("artistName")).toString();
  const QString releaseDate = attr.value(QStringLiteral("releaseDate")).toString();
  if (releaseDate.size() >= 4) c.releaseYear = releaseDate.left(4);
  const QJsonArray genres = attr.value(QStringLiteral("genreNames")).toArray();
  if (!genres.isEmpty()) c.genre = genres.at(0).toString();

  const QJsonObject art = attr.value(QStringLiteral("artwork")).toObject();
  c.artworkUrl = formatArtwork(art, artSize);
  c.bgColorHex = formatBgColor(art);

  const QJsonArray tracksArr = obj.value(QStringLiteral("relationships"))
                                   .toObject()
                                   .value(QStringLiteral("tracks"))
                                   .toObject()
                                   .value(QStringLiteral("data"))
                                   .toArray();
  for (const auto& v : tracksArr) {
    TrackItem t = parseTrack(v.toObject());
    if (t.artworkUrl.isEmpty()) t.artworkUrl = c.artworkUrl;
    if (t.bgColorHex.isEmpty()) t.bgColorHex = c.bgColorHex;
    if (t.album.isEmpty()) t.album = c.title;
    if (t.albumId.isEmpty()) {
      t.albumId = c.id;
      t.albumIsLibrary = c.isLibrary;
    }
    c.tracks.push_back(std::move(t));
  }
  return c;
}

}  // namespace

AppleMusicClient::AppleMusicClient(TokenStore* tokens, LocalCache* cache, QObject* parent)
    : QObject(parent), tokens_(tokens), cache_(cache) {}

void AppleMusicClient::setSessionEpoch(quint64 epoch) { sessionEpoch_ = epoch; }

void AppleMusicClient::asyncGet(const QString& path, const QString& cacheKey, JsonCallback cb) {
  const quint64 epoch = sessionEpoch_;
  if (!cacheKey.isEmpty() && cache_) {
    if (const auto cached = cache_->get(cacheKey)) {
      cb(cached->toUtf8(), 200);
    }
  }

  const QString devTok = tokens_->developerToken();
  const QString userTok = tokens_->musicUserToken();
  if (devTok.isEmpty()) return;

  const std::string url = "https://amp-api.music.apple.com" + path.toStdString();
  QPointer<AppleMusicClient> self(this);
  std::thread([self, url, cacheKey, devTok, userTok, epoch, cb = std::move(cb)]() {
    HttpClient::HeaderList headers = {
        {"Authorization", "Bearer " + devTok.toStdString()},
        {"Origin", "https://music.apple.com"},
        {"Referer", "https://music.apple.com/"},
        {"Accept", "application/json"},
    };
    if (!userTok.isEmpty()) {
      headers.emplace_back("Music-User-Token", userTok.toStdString());
    }

    const HttpResponse resp = HttpClient::get(url, headers);
    const QByteArray bodyBytes(reinterpret_cast<const char*>(resp.body.data()),
                               static_cast<qsizetype>(resp.body.size()));
    const long status = resp.statusCode;

    if (!QCoreApplication::instance()) return;
    QMetaObject::invokeMethod(
        QCoreApplication::instance(),
        [self, bodyBytes, status, cacheKey, cb, epoch]() {
          if (!self) return;
          // Drop everything that belongs to a previous account/session.
          if (epoch != self->sessionEpoch_) return;
          // 403 also covers region locks, entitlements and rate limits, so it
          // must not sign the user out; only 401 proves the session is invalid.
          if (status == 401) {
            emit self->sessionInvalidated();
          }
          if (status >= 200 && status < 300 && !cacheKey.isEmpty() && self->cache_) {
            self->cache_->put(cacheKey, QString::fromUtf8(bodyBytes));
          }
          cb(bodyBytes, status);
        },
        Qt::QueuedConnection);
  }).detach();
}

void AppleMusicClient::fetchStorefront() {
  if (!tokens_->isSignedIn()) return;
  asyncGet(QStringLiteral("/v1/me/storefront"),
           QStringLiteral("me:storefront:") + accountCacheScope(tokens_),
           [this](const QByteArray& body, long status) {
             if (status < 200 || status >= 300) return;
             const QJsonArray data =
                 QJsonDocument::fromJson(body).object().value(QStringLiteral("data")).toArray();
             if (!data.isEmpty()) {
               tokens_->setStorefront(data.at(0).toObject().value(QStringLiteral("id")).toString());
             }
           });
}

void AppleMusicClient::fetchDiscoverCharts() {
  const QString sf = tokens_->storefront();
  const QString path = QStringLiteral("/v1/catalog/%1/charts?types=albums,playlists,songs&limit=20").arg(sf);
  asyncGet(path, QStringLiteral("charts:") + sf, [this](const QByteArray& body, long status) {
    if (status < 200 || status >= 300) {
      if (status > 0) emit requestFailed(QStringLiteral("Charts konnten nicht geladen werden (%1)").arg(status));
      return;
    }
    const QJsonObject results =
        QJsonDocument::fromJson(body).object().value(QStringLiteral("results")).toObject();

    QVector<CollectionItem> albums;
    const QJsonArray albCharts = results.value(QStringLiteral("albums")).toArray();
    if (!albCharts.isEmpty()) {
      for (const auto& v : albCharts.at(0).toObject().value(QStringLiteral("data")).toArray()) {
        albums.push_back(parseCollection(v.toObject()));
      }
    }

    QVector<CollectionItem> playlists;
    const QJsonArray plCharts = results.value(QStringLiteral("playlists")).toArray();
    if (!plCharts.isEmpty()) {
      for (const auto& v : plCharts.at(0).toObject().value(QStringLiteral("data")).toArray()) {
        playlists.push_back(parseCollection(v.toObject()));
      }
    }

    QVector<TrackItem> topTracks;
    const QJsonArray songCharts = results.value(QStringLiteral("songs")).toArray();
    if (!songCharts.isEmpty()) {
      for (const auto& v : songCharts.at(0).toObject().value(QStringLiteral("data")).toArray()) {
        topTracks.push_back(parseTrack(v.toObject()));
      }
    }
    emit discoverChartsLoaded(albums, playlists, topTracks);
  });
}

void AppleMusicClient::fetchLibraryRecentlyAdded() {
  if (!tokens_->isSignedIn()) return;
  asyncGet(QStringLiteral("/v1/me/library/recently-added?limit=25"),
           QStringLiteral("lib:recent:") + accountCacheScope(tokens_),
           [this](const QByteArray& body, long status) {
             if (status < 200 || status >= 300) return;
             QVector<CollectionItem> items;
             for (const auto& v :
                  QJsonDocument::fromJson(body).object().value(QStringLiteral("data")).toArray()) {
               items.push_back(parseCollection(v.toObject()));
             }
             emit libraryRecentlyAddedLoaded(items);
           });
}

void AppleMusicClient::fetchLibraryAlbums() {
  if (!tokens_->isSignedIn()) return;
  asyncGet(QStringLiteral("/v1/me/library/albums?limit=100"),
           QStringLiteral("lib:albums:") + accountCacheScope(tokens_),
           [this](const QByteArray& body, long status) {
             if (status < 200 || status >= 300) return;
             QVector<CollectionItem> albums;
             for (const auto& v :
                  QJsonDocument::fromJson(body).object().value(QStringLiteral("data")).toArray()) {
               albums.push_back(parseCollection(v.toObject()));
             }
             emit libraryAlbumsLoaded(albums);
           });
}

void AppleMusicClient::fetchLibrarySongs() {
  if (!tokens_->isSignedIn()) return;
  asyncGet(QStringLiteral("/v1/me/library/songs?limit=100"),
           QStringLiteral("lib:songs:") + accountCacheScope(tokens_),
           [this](const QByteArray& body, long status) {
             if (status < 200 || status >= 300) return;
             QVector<TrackItem> songs;
             for (const auto& v :
                  QJsonDocument::fromJson(body).object().value(QStringLiteral("data")).toArray()) {
               songs.push_back(parseTrack(v.toObject()));
             }
             emit librarySongsLoaded(songs);
           });
}

void AppleMusicClient::fetchLibraryPlaylists() {
  if (!tokens_->isSignedIn()) return;
  asyncGet(QStringLiteral("/v1/me/library/playlists?limit=100"),
           QStringLiteral("lib:playlists:") + accountCacheScope(tokens_),
           [this](const QByteArray& body, long status) {
             if (status < 200 || status >= 300) return;
             QVector<CollectionItem> playlists;
             for (const auto& v :
                  QJsonDocument::fromJson(body).object().value(QStringLiteral("data")).toArray()) {
               playlists.push_back(parseCollection(v.toObject()));
             }
             emit libraryPlaylistsLoaded(playlists);
           });
}

void AppleMusicClient::fetchCollectionDetail(const QString& id, bool isPlaylist, bool isLibrary) {
  const QString sf = tokens_->storefront();
  const QString kind = isPlaylist ? QStringLiteral("playlists") : QStringLiteral("albums");
  const QString path = isLibrary
                           ? QStringLiteral("/v1/me/library/%1/%2?include=tracks").arg(kind, id)
                           : QStringLiteral("/v1/catalog/%1/%2/%3").arg(sf, kind, id);

  const QString cacheKey = isLibrary
                               ? QStringLiteral("col:") + accountCacheScope(tokens_) +
                                     QLatin1Char(':') + id
                               : QStringLiteral("col:") + id;
  asyncGet(path, cacheKey, [this, id](const QByteArray& body, long status) {
    if (status < 200 || status >= 300) {
      emit collectionDetailFailed(id);
      return;
    }
    const QJsonArray data =
        QJsonDocument::fromJson(body).object().value(QStringLiteral("data")).toArray();
    if (!data.isEmpty()) {
      emit collectionDetailLoaded(parseCollection(data.at(0).toObject(), 640));
    }
  });
}

void AppleMusicClient::searchCatalog(const QString& term) {
  const QString clean = term.trimmed();
  if (clean.isEmpty()) return;

  const QString encoded = QString::fromUtf8(QUrl::toPercentEncoding(clean));
  const QString path = QStringLiteral("/v1/catalog/%1/search?term=%2&types=songs,albums,playlists&limit=15")
                           .arg(tokens_->storefront(), encoded);
  asyncGet(path, {}, [this, clean](const QByteArray& body, long status) {
    if (status < 200 || status >= 300) return;
    const QJsonObject results =
        QJsonDocument::fromJson(body).object().value(QStringLiteral("results")).toObject();

    SearchResults out;
    for (const auto& v :
         results.value(QStringLiteral("songs")).toObject().value(QStringLiteral("data")).toArray()) {
      out.tracks.push_back(parseTrack(v.toObject()));
    }
    for (const auto& v :
         results.value(QStringLiteral("albums")).toObject().value(QStringLiteral("data")).toArray()) {
      out.albums.push_back(parseCollection(v.toObject()));
    }
    for (const auto& v :
         results.value(QStringLiteral("playlists")).toObject().value(QStringLiteral("data")).toArray()) {
      out.playlists.push_back(parseCollection(v.toObject()));
    }
    emit searchResultsLoaded(clean, out);
  });
}

void AppleMusicClient::fetchLyrics(const QString& catalogTrackId) {
  if (catalogTrackId.isEmpty() || !tokens_->isSignedIn()) {
    emit lyricsLoaded(catalogTrackId, {}, false);
    return;
  }

  const QString path =
      QStringLiteral("/v1/catalog/%1/songs/%2/lyrics").arg(tokens_->storefront(), catalogTrackId);
  asyncGet(path, QStringLiteral("lyrics:") + catalogTrackId,
           [this, catalogTrackId](const QByteArray& body, long status) {
             if (status < 200 || status >= 300) {
               emit lyricsLoaded(catalogTrackId, {}, false);
               return;
             }
             const QJsonArray data =
                 QJsonDocument::fromJson(body).object().value(QStringLiteral("data")).toArray();
             if (data.isEmpty()) {
               emit lyricsLoaded(catalogTrackId, {}, false);
               return;
             }
             const QString ttml =
                 data.at(0).toObject().value(QStringLiteral("attributes")).toObject().value(QStringLiteral("ttml")).toString();
             bool synced = false;
             const auto lines = LyricsParser::parseTtml(ttml, &synced);
             emit lyricsLoaded(catalogTrackId, lines, synced);
           });
}

}  // namespace orchard

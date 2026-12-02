#include "AppleMusicClient.h"

#include <QCryptographicHash>
#include <QCoreApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMetaObject>
#include <QUrl>
#include <QPointer>
#include <QUrl>

#include <memory>
#include <thread>

#include "HttpClient.h"
#include "LocalCache.h"
#include "TokenStore.h"

namespace orchard {

namespace {

// Cached bodies older than these windows are painted first and refreshed in
// the background. Younger bodies skip the network entirely, so switching back
// to a page is instant and a launch does not re-download unchanged libraries.
constexpr qint64 kLibraryFreshSeconds = 300;
constexpr qint64 kCollectionFreshSeconds = 600;
constexpr qint64 kLibraryCollectionFreshSeconds = 120;
constexpr qint64 kCategoryFreshSeconds = 600;
constexpr qint64 kGenresFreshSeconds = 86400;
constexpr qint64 kStorefrontFreshSeconds = 3600;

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
  c.artworkSmallUrl = formatArtwork(art, 320);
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

StationItem parseStation(const QJsonObject& obj) {
  StationItem s;
  s.id = obj.value(QStringLiteral("id")).toString();
  const QJsonObject attr = obj.value(QStringLiteral("attributes")).toObject();
  s.title = attr.value(QStringLiteral("name")).toString();
  s.isLive = attr.value(QStringLiteral("isLive")).toBool();
  const QJsonObject art = attr.value(QStringLiteral("artwork")).toObject();
  s.artworkUrl = formatArtwork(art, 480);
  s.artworkSmallUrl = formatArtwork(art, 320);
  s.bgColorHex = formatBgColor(art);
  return s;
}

}  // namespace

QVector<GenreItem> AppleMusicClient::parseGenres(const QByteArray& body) {
  QVector<GenreItem> out;
  const QJsonArray data =
      QJsonDocument::fromJson(body).object().value(QStringLiteral("data")).toArray();
  for (const auto& v : data) {
    const QJsonObject obj = v.toObject();
    if (obj.value(QStringLiteral("type")).toString() != QStringLiteral("genres")) continue;
    GenreItem genre;
    genre.id = obj.value(QStringLiteral("id")).toString();
    genre.name = obj.value(QStringLiteral("attributes"))
                     .toObject()
                     .value(QStringLiteral("name"))
                     .toString();
    // "Music" is the root node, not a category a user can browse.
    if (genre.id.isEmpty() || genre.name.isEmpty() ||
        genre.name.compare(QStringLiteral("Music"), Qt::CaseInsensitive) == 0 ||
        genre.name.compare(QStringLiteral("Musik"), Qt::CaseInsensitive) == 0) {
      continue;
    }
    bool duplicate = false;
    for (const auto& existing : out) {
      if (existing.id == genre.id) {
        duplicate = true;
        break;
      }
    }
    if (!duplicate) out.push_back(std::move(genre));
  }
  return out;
}

QVector<StationItem> AppleMusicClient::parseStations(const QByteArray& body) {
  QVector<StationItem> out;
  const QJsonArray data =
      QJsonDocument::fromJson(body).object().value(QStringLiteral("data")).toArray();

  auto add = [&out](const QJsonObject& obj) {
    const QString type = obj.value(QStringLiteral("type")).toString();
    // "For You" is a mixture of mixes (playlists) and stations.
    if (type != QStringLiteral("stations") && type != QStringLiteral("playlists")) return;
    StationItem s = parseStation(obj);
    // Live radio is a single DRM stream without a track feed, and blank rows
    // only produce dead tiles.
    if (s.id.isEmpty() || s.title.isEmpty() || s.isLive) return;
    s.isPlaylist = type == QStringLiteral("playlists");
    for (const auto& existing : out) {
      if (existing.id == s.id) return;
    }
    out.push_back(std::move(s));
  };

  for (const auto& v : data) {
    const QJsonObject obj = v.toObject();
    if (obj.value(QStringLiteral("type")).toString() == QStringLiteral("stations")) {
      add(obj);
      continue;
    }
    // A personal recommendation wraps its mixes in `relationships.contents`.
    const QJsonArray contents = obj.value(QStringLiteral("relationships"))
                                    .toObject()
                                    .value(QStringLiteral("contents"))
                                    .toObject()
                                    .value(QStringLiteral("data"))
                                    .toArray();
    for (const auto& c : contents) {
      add(c.toObject());
    }
  }
  return out;
}

AppleMusicClient::AppleMusicClient(TokenStore* tokens, LocalCache* cache, QObject* parent)
    : QObject(parent), tokens_(tokens), cache_(cache) {}

void AppleMusicClient::setSessionEpoch(quint64 epoch) { sessionEpoch_ = epoch; }

void AppleMusicClient::asyncGet(const QString& path,
                                const QString& cacheKey,
                                JsonCallback cb,
                                qint64 maxAgeSeconds) {
  asyncRequest("GET", path, cacheKey, {}, std::move(cb), maxAgeSeconds);
}

void AppleMusicClient::asyncPost(const QString& path, const QByteArray& body, JsonCallback cb) {
  asyncRequest("POST", path, {}, body, std::move(cb), 0);
}

void AppleMusicClient::asyncRequest(const char* method,
                                    const QString& path,
                                    const QString& cacheKey,
                                    const QByteArray& body,
                                    JsonCallback cb,
                                    qint64 maxAgeSeconds) {
  const quint64 epoch = sessionEpoch_;
  if (!cacheKey.isEmpty() && cache_) {
    qint64 cacheAge = -1;
    if (const auto cached = cache_->get(cacheKey, -1, &cacheAge)) {
      cb(cached->toUtf8(), 200);
      if (maxAgeSeconds > 0 && cacheAge >= 0 && cacheAge <= maxAgeSeconds) return;
    }
  }

  const QString devTok = tokens_->developerToken();
  const QString userTok = tokens_->musicUserToken();
  if (devTok.isEmpty()) return;

  const std::string url = "https://amp-api.music.apple.com" + path.toStdString();
  const std::string verb(method);
  const std::string payload(body.constData(), static_cast<size_t>(body.size()));
  QPointer<AppleMusicClient> self(this);
  std::thread([self, url, cacheKey, devTok, userTok, epoch, verb, payload, cb = std::move(cb)]() {
    HttpClient::HeaderList headers = {
        {"Authorization", "Bearer " + devTok.toStdString()},
        {"Origin", "https://music.apple.com"},
        {"Referer", "https://music.apple.com/"},
        {"Accept", "application/json"},
    };
    if (!userTok.isEmpty()) {
      headers.emplace_back("Music-User-Token", userTok.toStdString());
    }
    if (verb == "POST") {
      headers.emplace_back("Content-Type", "application/json");
    }

    const HttpResponse resp = verb == "POST"
                                  ? HttpClient::postJson(url, payload.empty() ? "{}" : payload,
                                                         headers)
                                  : HttpClient::get(url, headers);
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

void AppleMusicClient::fetchStorefront(bool force) {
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
           },
           force ? 0 : kStorefrontFreshSeconds);
}

void AppleMusicClient::fetchDiscoverCategories(bool force) {
  const QString sf = tokens_->storefront();
  // Genres are stable and small, so a cached response makes Discover instant.
  asyncGet(QStringLiteral("/v1/catalog/%1/genres").arg(sf),
           QStringLiteral("genres:") + sf,
           [this](const QByteArray& body, long status) {
             if (status < 200 || status >= 300) {
               emit discoverCategoriesFailed();
               return;
             }
             emit discoverCategoriesLoaded(AppleMusicClient::parseGenres(body));
           },
           force ? 0 : kGenresFreshSeconds);
}

void AppleMusicClient::fetchCategoryPlaylists(const QString& categoryId,
                                              const QString& categoryName) {
  if (categoryId.isEmpty() || categoryName.isEmpty()) {
    emit categoryPlaylistsFailed(categoryId);
    return;
  }
  const QString sf = tokens_->storefront();
  const QString term = QString::fromLatin1(QUrl::toPercentEncoding(categoryName));
  const QString path = QStringLiteral("/v1/catalog/%1/search?term=%2&types=playlists&limit=25")
                           .arg(sf, term);
  // Category pages are revisited often. A cached body paints the grid at
  // once; only a body older than the freshness window is refreshed.
  const QString cacheKey = QStringLiteral("catplay:%1:%2").arg(sf, categoryId);
  asyncGet(path, cacheKey, [this, categoryId](const QByteArray& body, long status) {
    if (status < 200 || status >= 300) {
      emit categoryPlaylistsFailed(categoryId);
      return;
    }
    const QJsonObject results =
        QJsonDocument::fromJson(body).object().value(QStringLiteral("results")).toObject();
    const QJsonArray data = results.value(QStringLiteral("playlists"))
                                .toObject()
                                .value(QStringLiteral("data"))
                                .toArray();
    QVector<CollectionItem> playlists;
    for (const auto& v : data) {
      playlists.push_back(parseCollection(v.toObject()));
    }
    emit categoryPlaylistsLoaded(categoryId, playlists);
  }, kCategoryFreshSeconds);
}

void AppleMusicClient::fetchLibraryRecentlyAdded(bool force) {
  if (!tokens_->isSignedIn()) return;
  asyncGet(QStringLiteral("/v1/me/library/recently-added?limit=25"),
           QStringLiteral("lib:recent:") + accountCacheScope(tokens_),
           [this](const QByteArray& body, long status) {
             if (status < 200 || status >= 300) {
               emit libraryRequestFailed(QStringLiteral("recent"));
               return;
             }
             QVector<CollectionItem> items;
             for (const auto& v :
                  QJsonDocument::fromJson(body).object().value(QStringLiteral("data")).toArray()) {
               items.push_back(parseCollection(v.toObject()));
             }
             emit libraryRecentlyAddedLoaded(items);
           },
           force ? 0 : kLibraryFreshSeconds);
}

void AppleMusicClient::fetchLibraryAlbums(bool force) {
  if (!tokens_->isSignedIn()) return;
  asyncGet(QStringLiteral("/v1/me/library/albums?limit=100"),
           QStringLiteral("lib:albums:") + accountCacheScope(tokens_),
           [this](const QByteArray& body, long status) {
             if (status < 200 || status >= 300) {
               emit libraryRequestFailed(QStringLiteral("albums"));
               return;
             }
             QVector<CollectionItem> albums;
             for (const auto& v :
                  QJsonDocument::fromJson(body).object().value(QStringLiteral("data")).toArray()) {
               albums.push_back(parseCollection(v.toObject()));
             }
             emit libraryAlbumsLoaded(albums);
           },
           force ? 0 : kLibraryFreshSeconds);
}

void AppleMusicClient::fetchLibrarySongs(bool force) {
  if (!tokens_->isSignedIn()) return;
  asyncGet(QStringLiteral("/v1/me/library/songs?limit=100"),
           QStringLiteral("lib:songs:") + accountCacheScope(tokens_),
           [this](const QByteArray& body, long status) {
             if (status < 200 || status >= 300) {
               emit libraryRequestFailed(QStringLiteral("songs"));
               return;
             }
             QVector<TrackItem> songs;
             for (const auto& v :
                  QJsonDocument::fromJson(body).object().value(QStringLiteral("data")).toArray()) {
               songs.push_back(parseTrack(v.toObject()));
             }
             emit librarySongsLoaded(songs);
           },
           force ? 0 : kLibraryFreshSeconds);
}

void AppleMusicClient::fetchLibraryPlaylists(bool force) {
  if (!tokens_->isSignedIn()) return;
  asyncGet(QStringLiteral("/v1/me/library/playlists?limit=100"),
           QStringLiteral("lib:playlists:") + accountCacheScope(tokens_),
           [this](const QByteArray& body, long status) {
             if (status < 200 || status >= 300) {
               emit libraryRequestFailed(QStringLiteral("playlists"));
               return;
             }
             QVector<CollectionItem> playlists;
             for (const auto& v :
                  QJsonDocument::fromJson(body).object().value(QStringLiteral("data")).toArray()) {
               playlists.push_back(parseCollection(v.toObject()));
             }
             emit libraryPlaylistsLoaded(playlists);
           },
           force ? 0 : kLibraryFreshSeconds);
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
  }, isPlaylist ? kLibraryCollectionFreshSeconds
                : (isLibrary ? kLibraryCollectionFreshSeconds : kCollectionFreshSeconds));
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

void AppleMusicClient::fetchStations() {
  if (!tokens_->isSignedIn()) {
    emit stationsLoaded(QVector<StationItem>{});
    return;
  }

  // Two sources: the personal mixes of the recommendation feed and the user's
  // own station. Emit once, after both answered, so the shelf never flickers.
  auto merged = std::make_shared<QVector<StationItem>>();
  auto pending = std::make_shared<int>(2);
  auto successes = std::make_shared<int>(0);
  auto failures = std::make_shared<int>(0);
  auto merge = [this, merged, pending, successes,
                failures](QVector<StationItem> list, bool personal, bool ok) {
    if (ok) {
      ++*successes;
    } else {
      ++*failures;
    }
    for (auto& s : list) {
      // The personal call returns exactly the user's own endless station; the
      // shelf needs to know which tile it is so a finished mix can continue
      // into that feed.
      if (personal) s.isPersonal = true;
      bool duplicate = false;
      for (const auto& existing : *merged) {
        if (existing.id == s.id) {
          duplicate = true;
          break;
        }
      }
      if (!duplicate) merged->push_back(s);
    }
    if (--*pending == 0) {
      // A failed source plus an empty answer from the other one is still a
      // failed shelf, not a guaranteed empty account; show the retry instead.
      if (*successes == 0 || (*failures > 0 && merged->isEmpty())) {
        emit stationsLoadFailed();
      } else {
        emit stationsLoaded(*merged);
      }
    }
  };

  // Deliberately uncached: the mixes change with listening history, and a
  // stale shelf is worse than a second of empty space.
  const QString sf = tokens_->storefront();
  // Apple only attaches the contents relationship when it is asked for.
  asyncGet(QStringLiteral("/v1/me/recommendations?include[personal-recommendation]=contents"), {},
           [merge](const QByteArray& body, long status) {
             const bool ok = status >= 200 && status < 300;
             merge(ok ? AppleMusicClient::parseStations(body) : QVector<StationItem>{},
                   false, ok);
           });

  asyncGet(QStringLiteral("/v1/catalog/%1/stations?filter[identity]=personal").arg(sf), {},
           [merge](const QByteArray& body, long status) {
             const bool ok = status >= 200 && status < 300;
             merge(ok ? AppleMusicClient::parseStations(body) : QVector<StationItem>{},
                   true, ok);
           });
}

void AppleMusicClient::fetchStationNextTracks(const QString& stationId) {
  if (!tokens_->isSignedIn() || stationId.isEmpty()) {
    emit stationTracksFailed(stationId);
    return;
  }
  // Undocumented but stable: the feed answers POST (a GET returns 405).
  asyncPost(QStringLiteral("/v1/me/stations/next-tracks/") + stationId, QByteArrayLiteral("{}"),
            [this, stationId](const QByteArray& body, long status) {
              if (status < 200 || status >= 300) {
                emit stationTracksFailed(stationId);
                return;
              }
              QVector<TrackItem> tracks;
              for (const auto& v :
                   QJsonDocument::fromJson(body).object().value(QStringLiteral("data")).toArray()) {
                tracks.push_back(parseTrack(v.toObject()));
              }
              emit stationTracksLoaded(stationId, tracks);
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

#include "AppleMusicClient.h"

#include <QCryptographicHash>
#include <QCoreApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMetaObject>
#include <QPointer>
#include <QRegularExpression>
#include <QSet>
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
constexpr qint64 kArtistFreshSeconds = 900;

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

/// Apple writes artist bios as HTML. The profile page shows one plain-text
/// paragraph, so tags and the handful of entities Apple emits are dropped.
QString stripMarkup(QString text) {
  static const QRegularExpression tags(QStringLiteral("<[^>]*>"));
  text.remove(tags);
  text.replace(QStringLiteral("&amp;"), QStringLiteral("&"));
  text.replace(QStringLiteral("&quot;"), QStringLiteral("\""));
  text.replace(QStringLiteral("&#39;"), QStringLiteral("'"));
  text.replace(QStringLiteral("&apos;"), QStringLiteral("'"));
  text.replace(QStringLiteral("&nbsp;"), QStringLiteral(" "));
  text.replace(QStringLiteral("&lt;"), QStringLiteral("<"));
  text.replace(QStringLiteral("&gt;"), QStringLiteral(">"));
  return text.simplified();
}

QString foldedName(const QString& value) { return value.trimmed().toCaseFolded(); }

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

/// Apple's `next` links are relative paths, but tolerate a full amp-api URL
/// too. Any other host is rejected so the bearer token never leaves Apple.
QString nextPagePath(const QString& next, const QString& currentPath) {
  const QString raw = next.trimmed();
  if (raw.isEmpty()) return {};
  if (raw.startsWith(QLatin1Char('/'))) return raw;

  const QUrl url(raw);
  if (url.isValid() && url.scheme().startsWith(QStringLiteral("http"), Qt::CaseInsensitive)) {
    if (url.host().compare(QStringLiteral("amp-api.music.apple.com"), Qt::CaseInsensitive) != 0) {
      return {};
    }
    QString path = url.path();
    const QString query = url.query(QUrl::FullyEncoded);
    if (!query.isEmpty()) path += QLatin1Char('?') + query;
    return path;
  }
  if (raw.startsWith(QLatin1Char('?'))) {
    const qsizetype queryStart = currentPath.indexOf(QLatin1Char('?'));
    return (queryStart >= 0 ? currentPath.left(queryStart) : currentPath) + raw;
  }
  if (raw.startsWith(QStringLiteral("v1/"))) return QLatin1Char('/') + raw;
  return {};
}

using PageCallback = std::function<void(const QByteArray&, long)>;
using PageRequest = std::function<void(const QString&, PageCallback)>;
using PagedCallback = std::function<void(const QJsonArray&, long)>;

struct PagedFetchState {
  PageRequest request;
  PagedCallback done;
  QJsonArray data;
  QSet<QString> ids;
  QSet<QString> requestedPaths;
};

void addPagedItems(const std::shared_ptr<PagedFetchState>& state, const QJsonArray& items) {
  for (const QJsonValue& value : items) {
    const QJsonObject obj = value.toObject();
    const QString id = obj.value(QStringLiteral("id")).toString();
    if (!id.isEmpty()) {
      if (state->ids.contains(id)) continue;
      state->ids.insert(id);
    }
    state->data.append(obj);
  }
}

void fetchPagedPage(const std::shared_ptr<PagedFetchState>& state, const QString& pagePath) {
  if (pagePath.isEmpty() || state->requestedPaths.contains(pagePath)) return;
  state->requestedPaths.insert(pagePath);
  state->request(pagePath, [state, pagePath](const QByteArray& body, long status) {
    if (status < 200 || status >= 300) {
      state->done({}, status);
      return;
    }
    const QJsonObject root = QJsonDocument::fromJson(body).object();
    addPagedItems(state, root.value(QStringLiteral("data")).toArray());
    const QString rawNext = root.value(QStringLiteral("next")).toString().trimmed();
    if (!rawNext.isEmpty()) {
      const QString next = nextPagePath(rawNext, pagePath);
      // Never store a truncated list as complete when Apple sends a link we
      // cannot follow or one that repeats and would loop forever.
      if (next.isEmpty() || state->requestedPaths.contains(next)) {
        state->done({}, 502);
        return;
      }
      fetchPagedPage(state, next);
      return;
    }
    state->done(state->data, 200);
  });
}

QJsonObject tracksRelationship(const QJsonObject& collectionObj) {
  return collectionObj.value(QStringLiteral("relationships"))
      .toObject()
      .value(QStringLiteral("tracks"))
      .toObject();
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

void AppleMusicClient::asyncGetAllPages(const QString& path,
                                        const QString& cacheKey,
                                        JsonCallback cb,
                                        qint64 maxAgeSeconds) {
  if (!cacheKey.isEmpty() && cache_) {
    qint64 cacheAge = -1;
    if (const auto cached = cache_->get(cacheKey, -1, &cacheAge)) {
      // Old cache entries hold only page one and still carry a `next` link.
      // Paint them immediately, but do not treat them as a complete library.
      const QJsonValue next =
          QJsonDocument::fromJson(cached->toUtf8()).object().value(QStringLiteral("next"));
      const bool truncated = next.isString() && !next.toString().trimmed().isEmpty();
      cb(cached->toUtf8(), 200);
      if (!truncated && maxAgeSeconds > 0 && cacheAge >= 0 && cacheAge <= maxAgeSeconds) {
        return;
      }
    }
  }

  if (tokens_->developerToken().isEmpty()) return;

  auto state = std::make_shared<PagedFetchState>();
  state->request = [this](const QString& pagePath, PageCallback pageCb) {
    asyncGet(pagePath, {}, std::move(pageCb), 0);
  };
  state->done = [this, cb = std::move(cb), cacheKey](const QJsonArray& data, long status) {
    if (status < 200 || status >= 300) {
      cb(QByteArray(), status);
      return;
    }
    QJsonObject merged;
    merged[QStringLiteral("data")] = data;
    const QByteArray mergedBody = QJsonDocument(merged).toJson(QJsonDocument::Compact);
    if (!cacheKey.isEmpty() && cache_) {
      cache_->put(cacheKey, QString::fromUtf8(mergedBody));
    }
    cb(mergedBody, 200);
  };
  fetchPagedPage(state, path);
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
    if (verb == "POST" || verb == "PUT") {
      headers.emplace_back("Content-Type", "application/json");
    }

    HttpResponse resp;
    if (verb == "POST") {
      resp = HttpClient::postJson(url, payload.empty() ? "{}" : payload, headers);
    } else if (verb == "PUT") {
      resp = HttpClient::putJson(url, payload.empty() ? "{}" : payload, headers);
    } else if (verb == "DELETE") {
      resp = HttpClient::del(url, headers);
    } else {
      resp = HttpClient::get(url, headers);
    }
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

void AppleMusicClient::fetchArtist(const QString& name) {
  const QString clean = name.trimmed();
  if (clean.isEmpty()) {
    emit artistFailed(clean);
    return;
  }

  const QString sf =
      tokens_->storefront().isEmpty() ? QStringLiteral("us") : tokens_->storefront();
  const QString encoded = QString::fromUtf8(QUrl::toPercentEncoding(clean));

  // One search answers the name, the songs and the albums; the artist detail,
  // the discography and the top-songs chart follow for the best match.
  // `pending` keeps the single artistLoaded() emission until every follow-up
  // request has settled.
  struct ArtistState {
    ArtistProfile profile;
    int pending = 0;
    bool dispatched = false;
    bool finished = false;
  };
  auto state = std::make_shared<ArtistState>();
  state->profile.name = clean;

  const auto finish = [this, state, clean]() {
    if (state->finished || state->pending > 0) return;
    state->finished = true;
    if (!state->profile.found && state->profile.albums.isEmpty() &&
        state->profile.songs.isEmpty() && state->profile.topSongs.isEmpty()) {
      emit artistFailed(clean);
      return;
    }
    emit artistLoaded(clean, state->profile);
  };

  const auto settle = [state, finish]() {
    if (state->pending > 0) --state->pending;
    finish();
  };

  const QString searchPath =
      QStringLiteral("/v1/catalog/%1/search?term=%2&types=artists,songs,albums&limit=25")
          .arg(sf, encoded);
  // No cache key: asyncGet would otherwise replay a body up to 15 minutes old
  // and then drop the fresh answer (the state below can only finish once).
  // Profiles open rarely, and the library seed paints instantly anyway.
  asyncGet(
      searchPath, {},
      [this, state, sf, clean, finish, settle](const QByteArray& body, long status) {
        if (state->dispatched) return;
        state->dispatched = true;
        if (status < 200 || status >= 300) {
          state->finished = true;
          emit artistFailed(clean);
          return;
        }

        const QJsonObject results =
            QJsonDocument::fromJson(body).object().value(QStringLiteral("results")).toObject();
        const QString wanted = foldedName(clean);

        for (const auto& v : results.value(QStringLiteral("songs"))
                                 .toObject()
                                 .value(QStringLiteral("data"))
                                 .toArray()) {
          TrackItem track = parseTrack(v.toObject());
          if (foldedName(track.artist) == wanted) state->profile.songs.push_back(track);
        }
        for (const auto& v : results.value(QStringLiteral("albums"))
                                 .toObject()
                                 .value(QStringLiteral("data"))
                                 .toArray()) {
          CollectionItem album = parseCollection(v.toObject());
          if (foldedName(album.subtitle) == wanted) state->profile.albums.push_back(album);
        }

        const QJsonArray artistData = results.value(QStringLiteral("artists"))
                                          .toObject()
                                          .value(QStringLiteral("data"))
                                          .toArray();
        QJsonObject artistObj;
        for (const auto& v : artistData) {
          const QJsonObject candidate = v.toObject();
          if (foldedName(candidate.value(QStringLiteral("attributes"))
                             .toObject()
                             .value(QStringLiteral("name"))
                             .toString()) == wanted) {
            artistObj = candidate;
            break;
          }
        }
        if (artistObj.isEmpty() && !artistData.isEmpty()) artistObj = artistData.at(0).toObject();
        if (artistObj.isEmpty()) {
          // No artist tile: the library's own songs and albums still describe
          // the band, so keep them instead of failing the whole page.
          finish();
          return;
        }

        const QJsonObject attributes = artistObj.value(QStringLiteral("attributes")).toObject();
        state->profile.found = true;
        state->profile.id = artistObj.value(QStringLiteral("id")).toString();
        const QJsonObject artwork = attributes.value(QStringLiteral("artwork")).toObject();
        state->profile.artworkUrl = formatArtwork(artwork, 640);
        state->profile.bgColorHex = formatBgColor(artwork);
        state->profile.genre = attributes.value(QStringLiteral("genreNames")).toArray().at(0).toString();
        state->profile.origin = attributes.value(QStringLiteral("origin")).toString();
        // No album-cover fallback on purpose: an artist page shows a portrait
        // or the person placeholder, never the cover of one of their albums.

        const QString artistId = state->profile.id;
        if (artistId.isEmpty()) {
          finish();
          return;
        }

        // The follow-ups are deliberately uncached: a stale cache entry calls
        // back once with the old body and again with the fresh one, so a
        // request-counted `pending` would finish on the old body and drop the
        // chart. A profile opens rarely; one live answer per panel is cheap.
        state->pending = 3;
        asyncGet(
            QStringLiteral("/v1/catalog/%1/artists/%2").arg(sf, artistId), {},
            [state, settle](const QByteArray& detailBody, long detailStatus) {
              if (detailStatus >= 200 && detailStatus < 300) {
                const QJsonArray data = QJsonDocument::fromJson(detailBody)
                                            .object()
                                            .value(QStringLiteral("data"))
                                            .toArray();
                if (!data.isEmpty()) {
                  const QJsonObject attr =
                      data.at(0).toObject().value(QStringLiteral("attributes")).toObject();
                  const QJsonObject notes = attr.value(QStringLiteral("editorialNotes")).toObject();
                  QString bio = stripMarkup(notes.value(QStringLiteral("standard")).toString());
                  if (bio.isEmpty()) {
                    bio = stripMarkup(notes.value(QStringLiteral("short")).toString());
                  }
                  state->profile.bio = bio;
                  if (state->profile.genre.isEmpty()) {
                    state->profile.genre =
                        attr.value(QStringLiteral("genreNames")).toArray().at(0).toString();
                  }
                  if (state->profile.origin.isEmpty()) {
                    state->profile.origin = attr.value(QStringLiteral("origin")).toString();
                  }
                  if (state->profile.artworkUrl.isEmpty()) {
                    const QJsonObject art = attr.value(QStringLiteral("artwork")).toObject();
                    state->profile.artworkUrl = formatArtwork(art, 640);
                    state->profile.bgColorHex = formatBgColor(art);
                  }
                }
              }
              settle();
            },
            0);
        asyncGet(
            QStringLiteral("/v1/catalog/%1/artists/%2/albums?limit=25").arg(sf, artistId),
            {},
            [state, settle](const QByteArray& albumsBody, long albumsStatus) {
              if (albumsStatus >= 200 && albumsStatus < 300) {
                QVector<CollectionItem> albums;
                for (const auto& v : QJsonDocument::fromJson(albumsBody)
                                         .object()
                                         .value(QStringLiteral("data"))
                                         .toArray()) {
                  CollectionItem album = parseCollection(v.toObject());
                  bool duplicate = false;
                  for (const auto& known : albums) {
                    if (known.id == album.id) {
                      duplicate = true;
                      break;
                    }
                  }
                  if (!duplicate) albums.push_back(album);
                }
                if (!albums.isEmpty()) state->profile.albums = albums;
              }
              settle();
            },
            0);
        // The name search only knows songs that match the term; its order is
        // relevance, not popularity. The top-songs relationship is the real
        // chart, and it also counts features the name search drops.
        asyncGet(
            QStringLiteral("/v1/catalog/%1/artists/%2/view/top-songs?limit=10")
                .arg(sf, artistId),
            {},
            [state, settle](const QByteArray& topBody, long topStatus) {
              if (topStatus >= 200 && topStatus < 300) {
                QVector<TrackItem> top;
                for (const auto& v : QJsonDocument::fromJson(topBody)
                                         .object()
                                         .value(QStringLiteral("data"))
                                         .toArray()) {
                  TrackItem track = parseTrack(v.toObject());
                  if (!track.title.isEmpty()) top.push_back(track);
                }
                if (!top.isEmpty()) state->profile.topSongs = top;
              }
              settle();
            },
            0);
      },
      kArtistFreshSeconds);
}

void AppleMusicClient::setRating(const QString& kind, const QString& id, bool isLibrary,
                                 int value) {
  const QString cleanId = id.trimmed();
  if (cleanId.isEmpty()) return;
  if (kind != QLatin1String("songs") && kind != QLatin1String("albums")) return;

  // Apple stores ratings per resource type; a library song and the same song in
  // the catalog stay in sync on Apple's side.
  const QString type = (isLibrary ? QStringLiteral("library-") : QString()) + kind;
  const QString path = QStringLiteral("/v1/me/ratings/%1/%2")
                           .arg(type, QString::fromUtf8(QUrl::toPercentEncoding(cleanId)));

  if (value == 0) {
    // Failures stay quiet: the app owns its copy of the rating, and an expired
    // session is already reported by the request path.
    asyncRequest("DELETE", path, {}, {}, [](const QByteArray&, long) {}, 0);
    return;
  }

  QJsonObject payload;
  payload[QStringLiteral("type")] = QStringLiteral("rating");
  payload[QStringLiteral("attributes")] =
      QJsonObject{{QStringLiteral("value"), value > 0 ? 1 : -1}};
  const QByteArray body = QJsonDocument(payload).toJson(QJsonDocument::Compact);
  asyncRequest("PUT", path, {}, body, [](const QByteArray&, long) {}, 0);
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
  asyncGetAllPages(QStringLiteral("/v1/me/library/albums?limit=100"),
                   QStringLiteral("lib:albums:") + accountCacheScope(tokens_),
                   [this](const QByteArray& body, long status) {
                     if (status < 200 || status >= 300) {
                       emit libraryRequestFailed(QStringLiteral("albums"));
                       return;
                     }
                     QVector<CollectionItem> albums;
                     for (const auto& v : QJsonDocument::fromJson(body)
                                              .object()
                                              .value(QStringLiteral("data"))
                                              .toArray()) {
                       albums.push_back(parseCollection(v.toObject()));
                     }
                     emit libraryAlbumsLoaded(albums);
                   },
                   force ? 0 : kLibraryFreshSeconds);
}

void AppleMusicClient::fetchLibrarySongs(bool force) {
  if (!tokens_->isSignedIn()) return;
  asyncGetAllPages(QStringLiteral("/v1/me/library/songs?limit=100"),
                   QStringLiteral("lib:songs:") + accountCacheScope(tokens_),
                   [this](const QByteArray& body, long status) {
                     if (status < 200 || status >= 300) {
                       emit libraryRequestFailed(QStringLiteral("songs"));
                       return;
                     }
                     QVector<TrackItem> songs;
                     for (const auto& v : QJsonDocument::fromJson(body)
                                              .object()
                                              .value(QStringLiteral("data"))
                                              .toArray()) {
                       songs.push_back(parseTrack(v.toObject()));
                     }
                     emit librarySongsLoaded(songs);
                   },
                   force ? 0 : kLibraryFreshSeconds);
}

void AppleMusicClient::fetchLibraryPlaylists(bool force) {
  if (!tokens_->isSignedIn()) return;
  asyncGetAllPages(QStringLiteral("/v1/me/library/playlists?limit=100"),
                   QStringLiteral("lib:playlists:") + accountCacheScope(tokens_),
                   [this](const QByteArray& body, long status) {
                     if (status < 200 || status >= 300) {
                       emit libraryRequestFailed(QStringLiteral("playlists"));
                       return;
                     }
                     QVector<CollectionItem> playlists;
                     for (const auto& v : QJsonDocument::fromJson(body)
                                              .object()
                                              .value(QStringLiteral("data"))
                                              .toArray()) {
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
  const qint64 maxAgeSeconds = isPlaylist ? kLibraryCollectionFreshSeconds
                                          : (isLibrary ? kLibraryCollectionFreshSeconds
                                                       : kCollectionFreshSeconds);

  const QString cacheKey = isLibrary
                               ? QStringLiteral("col:") + accountCacheScope(tokens_) +
                                     QLatin1Char(':') + id
                               : QStringLiteral("col:") + id;
  if (cache_ && !cacheKey.isEmpty()) {
    qint64 cacheAge = -1;
    if (const auto cached = cache_->get(cacheKey, -1, &cacheAge)) {
      const QJsonArray cachedData =
          QJsonDocument::fromJson(cached->toUtf8()).object().value(QStringLiteral("data")).toArray();
      if (!cachedData.isEmpty()) {
        const QJsonObject cachedObj = cachedData.at(0).toObject();
        const bool truncated = !tracksRelationship(cachedObj)
                                    .value(QStringLiteral("next"))
                                    .toString()
                                    .trimmed()
                                    .isEmpty();
        emit collectionDetailLoaded(parseCollection(cachedObj, 640));
        if (!truncated && maxAgeSeconds > 0 && cacheAge >= 0 && cacheAge <= maxAgeSeconds) {
          return;
        }
      }
    }
  }
  if (tokens_->developerToken().isEmpty()) return;

  asyncGet(path, {}, [this, id, path, cacheKey](const QByteArray& body, long status) {
    if (status < 200 || status >= 300) {
      emit collectionDetailFailed(id);
      return;
    }
    const QJsonObject root = QJsonDocument::fromJson(body).object();
    const QJsonArray data = root.value(QStringLiteral("data")).toArray();
    if (data.isEmpty()) {
      emit collectionDetailFailed(id);
      return;
    }
    const QJsonObject collectionObj = data.at(0).toObject();
    const QJsonObject tracks = tracksRelationship(collectionObj);
    const QString rawNext = tracks.value(QStringLiteral("next")).toString().trimmed();
    if (rawNext.isEmpty()) {
      if (cache_ && !cacheKey.isEmpty()) cache_->put(cacheKey, QString::fromUtf8(body));
      emit collectionDetailLoaded(parseCollection(collectionObj, 640));
      return;
    }
    const QString next = nextPagePath(rawNext, path);
    if (next.isEmpty()) {
      emit collectionDetailFailed(id);
      return;
    }

    // Apple stops a playlist/album track relationship at 100 entries and puts
    // the rest behind `relationships.tracks.next`. Follow those pages too.
    auto state = std::make_shared<PagedFetchState>();
    addPagedItems(state, tracks.value(QStringLiteral("data")).toArray());
    state->request = [this](const QString& pagePath, PageCallback pageCb) {
      asyncGet(pagePath, {}, std::move(pageCb), 0);
    };
    state->done = [this, id, cacheKey, root](const QJsonArray& allTracks, long trackStatus) {
      if (trackStatus < 200 || trackStatus >= 300) {
        emit collectionDetailFailed(id);
        return;
      }
      QJsonObject merged = root;
      QJsonArray mergedData = merged.value(QStringLiteral("data")).toArray();
      if (mergedData.isEmpty()) {
        emit collectionDetailFailed(id);
        return;
      }
      QJsonObject collectionObj = mergedData.at(0).toObject();
      QJsonObject rels = collectionObj.value(QStringLiteral("relationships")).toObject();
      QJsonObject tracks = tracksRelationship(collectionObj);
      tracks[QStringLiteral("data")] = allTracks;
      tracks.remove(QStringLiteral("next"));
      rels[QStringLiteral("tracks")] = tracks;
      collectionObj[QStringLiteral("relationships")] = rels;
      mergedData[0] = collectionObj;
      merged[QStringLiteral("data")] = mergedData;
      if (cache_ && !cacheKey.isEmpty()) {
        cache_->put(cacheKey,
                    QString::fromUtf8(QJsonDocument(merged).toJson(QJsonDocument::Compact)));
      }
      emit collectionDetailLoaded(parseCollection(collectionObj, 640));
    };
    fetchPagedPage(state, next);
  }, 0);
}

void AppleMusicClient::searchCatalog(const QString& term) {
  const QString clean = term.trimmed();
  if (clean.isEmpty()) return;

  const QString encoded = QString::fromUtf8(QUrl::toPercentEncoding(clean));
  const QString path =
      QStringLiteral("/v1/catalog/%1/search?term=%2&types=songs,albums,playlists,artists&limit=15")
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
    for (const auto& v :
         results.value(QStringLiteral("artists")).toObject().value(QStringLiteral("data")).toArray()) {
      const QJsonObject obj = v.toObject();
      const QJsonObject attr = obj.value(QStringLiteral("attributes")).toObject();
      ArtistHit artist;
      artist.name = attr.value(QStringLiteral("name")).toString();
      const QJsonObject art = attr.value(QStringLiteral("artwork")).toObject();
      artist.artworkUrl = formatArtwork(art, 320);
      artist.genre = attr.value(QStringLiteral("genreNames")).toArray().at(0).toString();
      if (!artist.name.isEmpty()) out.artists.push_back(std::move(artist));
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

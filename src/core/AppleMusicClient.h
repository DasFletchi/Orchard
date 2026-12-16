#pragma once

#include <QByteArray>
#include <QObject>
#include <QString>
#include <QVector>

#include "LyricsParser.h"

namespace orchard {

class LocalCache;
class TokenStore;

struct TrackItem {
  QString id;
  QString catalogId;
  bool isLibrary = false;
  QString title;
  QString artist;
  QString album;
  QString albumId;
  bool albumIsLibrary = false;
  QString artworkUrl;
  QString bgColorHex;
  QString previewUrl;
  qint64 durationMs = 0;
  int trackNumber = 0;
  bool hasLyrics = false;
};

struct CollectionItem {
  QString id;
  QString catalogId;
  bool isLibrary = false;
  bool isPlaylist = false;
  QString title;
  QString subtitle;
  QString artworkUrl;
  /// 320 px variant for the small grid cards. The detail header keeps the
  /// 480/640 px artworkUrl; lists no longer download a hero image per tile.
  QString artworkSmallUrl;
  QString bgColorHex;
  QString releaseYear;
  QString genre;
  QVector<TrackItem> tracks;
};

/// One tile of Apple's "For You" row: either a personalized mix playlist
/// (`pl.pm-…`, plays its track list) or a station (`ra.…`, endless rolling
/// feed). Live radio stations (`isLive`) are filtered out because they are a
/// single DRM stream without a track feed.
struct StationItem {
  QString id;
  QString title;
  QString artworkUrl;
  QString artworkSmallUrl;
  QString bgColorHex;
  bool isLive = false;
  bool isPlaylist = false;
  bool isPersonal = false;
};

/// A top-level Apple Music genre from the catalog's browse categories.
struct GenreItem {
  QString id;
  QString name;
};

/// A band/artist page. Apple has no lookup by name, so fetchArtist() searches
/// the catalog and then resolves the best match into its detail, discography
/// and top-songs chart. found says whether the catalog knew the artist; the
/// lists can still hold the library's own songs and albums when it did not.
struct ArtistProfile {
  bool found = false;
  QString id;
  QString name;
  QString artworkUrl;
  QString bgColorHex;
  QString genre;
  QString origin;
  QString bio;
  QVector<CollectionItem> albums;
  /// Songs the catalog search returned for the artist's name. This is the
  /// playable "all songs by this artist" list, not a popularity chart.
  QVector<TrackItem> songs;
  /// The artist's real popular chart, straight from Apple's top-songs
  /// relationship. Empty when that request failed.
  QVector<TrackItem> topSongs;
};

/// One artist hit of a catalog search. Apple returns an artist portrait here,
/// which is what the search page shows instead of an album cover.
struct ArtistHit {
  QString name;
  QString artworkUrl;
  QString genre;
};

struct SearchResults {
  QVector<TrackItem> tracks;
  QVector<CollectionItem> albums;
  QVector<CollectionItem> playlists;
  QVector<ArtistHit> artists;
};

/**
 * Asynchronous Apple Music REST API client backed by SQLite caching (`LocalCache`)
 * for instant cold-start loading and non-blocking catalog/library browsing.
 */
class AppleMusicClient final : public QObject {
  Q_OBJECT

 public:
  AppleMusicClient(TokenStore* tokens, LocalCache* cache, QObject* parent = nullptr);

  /// Bumps whenever the signed-in account changes; late responses from the
  /// previous account are dropped instead of repopulating the UI.
  void setSessionEpoch(quint64 epoch);

  void fetchStorefront(bool force = false);
  void fetchLibraryRecentlyAdded(bool force = false);
  void fetchLibraryAlbums(bool force = false);
  void fetchLibrarySongs(bool force = false);
  void fetchLibraryPlaylists(bool force = false);
  void fetchCollectionDetail(const QString& id, bool isPlaylist, bool isLibrary);
  void searchCatalog(const QString& term);
  void fetchLyrics(const QString& catalogTrackId);

  /// Loads the personalized stations (recommendation mixes + the user's own).
  void fetchStations();

  /// Loads the catalog categories shown in Discover.
  void fetchDiscoverCategories(bool force = false);

  /// Loads playlists matching one discover category. Apple's chart endpoint
  /// does not accept every genre id, so category pages use catalog search.
  void fetchCategoryPlaylists(const QString& categoryId, const QString& categoryName);

  /// Loads a band/artist profile: one catalog search for the name, then the
  /// artist detail (bio, origin), the discography and the popular chart of the
  /// best match. Emits exactly one artistLoaded() or artistFailed().
  void fetchArtist(const QString& name);

  /// Sends a personal rating for a song or album: 1 likes it, -1 dislikes it,
  /// 0 removes the rating. kind is "songs" or "albums"; library ids take the
  /// library- variant of the endpoint.
  void setRating(const QString& kind, const QString& id, bool isLibrary, int value);

  /// Pulls the next songs of a station. Apple's endpoint answers a rolling feed,
  /// so this is called again whenever the queue runs low.
  void fetchStationNextTracks(const QString& stationId);

  /// Extracts mixes (playlists) and stations from a recommendations body or a
  /// station list. Public so the JSON contract is testable without a network
  /// round trip.
  static QVector<StationItem> parseStations(const QByteArray& body);

  /// Extracts the discover categories from a catalog genres response.
  static QVector<GenreItem> parseGenres(const QByteArray& body);

 signals:
  void libraryRecentlyAddedLoaded(const QVector<orchard::CollectionItem>& items);
  void libraryAlbumsLoaded(const QVector<orchard::CollectionItem>& albums);
  void librarySongsLoaded(const QVector<orchard::TrackItem>& songs);
  void libraryPlaylistsLoaded(const QVector<orchard::CollectionItem>& playlists);
  /// One of the four independent library requests failed. The controller can
  /// finish its loading state immediately instead of waiting for the timeout.
  void libraryRequestFailed(const QString& key);
  void collectionDetailLoaded(const orchard::CollectionItem& collection);
  void collectionDetailFailed(const QString& id);
  void searchResultsLoaded(const QString& query, const orchard::SearchResults& results);
  void lyricsLoaded(const QString& trackId,
                    const QVector<orchard::LyricLine>& lines,
                    bool isSynced);
  void stationsLoaded(const QVector<orchard::StationItem>& stations);
  void stationsLoadFailed();
  void discoverCategoriesLoaded(const QVector<orchard::GenreItem>& categories);
  void discoverCategoriesFailed();
  void categoryPlaylistsLoaded(const QString& categoryId,
                               const QVector<orchard::CollectionItem>& playlists);
  void categoryPlaylistsFailed(const QString& categoryId);
  void artistLoaded(const QString& name, const orchard::ArtistProfile& profile);
  void artistFailed(const QString& name);
  void stationTracksLoaded(const QString& stationId, const QVector<orchard::TrackItem>& tracks);
  void stationTracksFailed(const QString& stationId);
  void sessionInvalidated();
  void requestFailed(const QString& message);

 private:
  using JsonCallback = std::function<void(const QByteArray& body, long statusCode)>;
  void asyncGet(const QString& path,
                const QString& cacheKey,
                JsonCallback cb,
                qint64 maxAgeSeconds = 0);
  /// Follows every `next` page and caches one merged `{ "data": [...] }`
  /// body, so Apple's 100-item page cap never truncates a library list.
  void asyncGetAllPages(const QString& path,
                        const QString& cacheKey,
                        JsonCallback cb,
                        qint64 maxAgeSeconds = 0);
  void asyncPost(const QString& path, const QByteArray& body, JsonCallback cb);
  void asyncRequest(const char* method,
                    const QString& path,
                    const QString& cacheKey,
                    const QByteArray& body,
                    JsonCallback cb,
                    qint64 maxAgeSeconds);

  TokenStore* tokens_;
  LocalCache* cache_;
  quint64 sessionEpoch_ = 0;
};

}  // namespace orchard

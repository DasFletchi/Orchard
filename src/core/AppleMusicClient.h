#pragma once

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
  QString bgColorHex;
  QString releaseYear;
  QString genre;
  QVector<TrackItem> tracks;
};

struct SearchResults {
  QVector<TrackItem> tracks;
  QVector<CollectionItem> albums;
  QVector<CollectionItem> playlists;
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

  void fetchStorefront();
  void fetchDiscoverCharts();
  void fetchLibraryRecentlyAdded();
  void fetchLibraryAlbums();
  void fetchLibrarySongs();
  void fetchLibraryPlaylists();
  void fetchCollectionDetail(const QString& id, bool isPlaylist, bool isLibrary);
  void searchCatalog(const QString& term);
  void fetchLyrics(const QString& catalogTrackId);

 signals:
  void discoverChartsLoaded(const QVector<orchard::CollectionItem>& albums,
                            const QVector<orchard::CollectionItem>& playlists,
                            const QVector<orchard::TrackItem>& topTracks);
  void libraryRecentlyAddedLoaded(const QVector<orchard::CollectionItem>& items);
  void libraryAlbumsLoaded(const QVector<orchard::CollectionItem>& albums);
  void librarySongsLoaded(const QVector<orchard::TrackItem>& songs);
  void libraryPlaylistsLoaded(const QVector<orchard::CollectionItem>& playlists);
  void collectionDetailLoaded(const orchard::CollectionItem& collection);
  void collectionDetailFailed(const QString& id);
  void searchResultsLoaded(const QString& query, const orchard::SearchResults& results);
  void lyricsLoaded(const QString& trackId,
                    const QVector<orchard::LyricLine>& lines,
                    bool isSynced);
  void sessionInvalidated();
  void requestFailed(const QString& message);

 private:
  using JsonCallback = std::function<void(const QByteArray& body, long statusCode)>;
  void asyncGet(const QString& path, const QString& cacheKey, JsonCallback cb);

  TokenStore* tokens_;
  LocalCache* cache_;
  quint64 sessionEpoch_ = 0;
};

}  // namespace orchard

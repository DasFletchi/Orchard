#pragma once

#include <QColor>
#include <QObject>
#include <QSet>
#include <QString>
#include <QVariantList>
#include <QVariantMap>

#include "../audio/AudioPlayer.h"
#include "../core/AppleMusicClient.h"

namespace orchard {

class DiscordRpc;
class LocalCache;
class MprisController;
class TokenStore;

/**
 * Main QML-exposed state controller orchestrating authentication, catalog/library
 * loading, playback queue, synced lyrics, KDE MPRIS2, and Discord Rich Presence.
 */
class AppController final : public QObject {
  Q_OBJECT
  Q_PROPERTY(bool signedIn READ signedIn NOTIFY authChanged)
  // False in a slim AppImage: its qrc has no helper, so "Anmelden" cannot work.
  Q_PROPERTY(bool authHelperAvailable READ authHelperAvailable CONSTANT)
  Q_PROPERTY(bool hasWidevine READ hasWidevine CONSTANT)
  Q_PROPERTY(bool soundFxAvailable READ soundFxAvailable NOTIFY audioFxChanged)
  Q_PROPERTY(bool soundFxProbing READ soundFxProbing NOTIFY audioFxChanged)
  Q_PROPERTY(QString storefront READ storefront NOTIFY authChanged)

  Q_PROPERTY(QVariantList stations READ stations NOTIFY stationsChanged)
  Q_PROPERTY(bool stationsLoading READ stationsLoading NOTIFY stationsChanged)
  Q_PROPERTY(bool stationsError READ stationsError NOTIFY stationsChanged)
  Q_PROPERTY(QVariantList categories READ categories NOTIFY categoriesChanged)
  Q_PROPERTY(bool categoriesLoading READ categoriesLoading NOTIFY categoriesChanged)
  Q_PROPERTY(bool categoriesError READ categoriesError NOTIFY categoriesChanged)
  Q_PROPERTY(QVariantMap activeCategory READ activeCategory NOTIFY categoryChanged)
  Q_PROPERTY(QVariantList categoryPlaylists READ categoryPlaylists NOTIFY categoryChanged)
  Q_PROPERTY(bool categoryLoading READ categoryLoading NOTIFY categoryChanged)
  Q_PROPERTY(bool categoryError READ categoryError NOTIFY categoryChanged)
  Q_PROPERTY(bool songsLoaded READ songsLoaded NOTIFY libraryChanged)
  Q_PROPERTY(bool songsLoading READ songsLoading NOTIFY libraryChanged)
  Q_PROPERTY(bool songsError READ songsError NOTIFY libraryChanged)
  Q_PROPERTY(bool libraryLoading READ libraryLoading NOTIFY libraryChanged)
  Q_PROPERTY(bool libraryError READ libraryError NOTIFY libraryChanged)
  Q_PROPERTY(bool reduceMotion READ reduceMotion CONSTANT)
  Q_PROPERTY(QVariantList recentLibrary READ recentLibrary NOTIFY libraryChanged)
  Q_PROPERTY(QVariantList libraryAlbums READ libraryAlbums NOTIFY libraryChanged)
  Q_PROPERTY(QVariantList librarySongs READ librarySongs NOTIFY libraryChanged)
  Q_PROPERTY(QVariantList libraryPlaylists READ libraryPlaylists NOTIFY libraryChanged)
  Q_PROPERTY(QVariantMap activeCollection READ activeCollection NOTIFY activeCollectionChanged)

  Q_PROPERTY(QString searchQuery READ searchQuery NOTIFY searchChanged)
  Q_PROPERTY(bool searchLoading READ searchLoading NOTIFY searchChanged)
  Q_PROPERTY(bool searchError READ searchError NOTIFY searchChanged)
  Q_PROPERTY(QVariantList searchTracks READ searchTracks NOTIFY searchChanged)
  Q_PROPERTY(QVariantList searchAlbums READ searchAlbums NOTIFY searchChanged)
  Q_PROPERTY(QVariantList searchPlaylists READ searchPlaylists NOTIFY searchChanged)
  Q_PROPERTY(QVariantList searchArtists READ searchArtists NOTIFY searchChanged)

  Q_PROPERTY(QVariantMap currentTrack READ currentTrack NOTIFY currentTrackChanged)
  Q_PROPERTY(bool hasActiveTrack READ hasActiveTrack NOTIFY currentTrackChanged)
  Q_PROPERTY(bool isPlaying READ isPlaying NOTIFY playbackStateChanged)
  Q_PROPERTY(bool stationMode READ stationMode NOTIFY stationChanged)
  Q_PROPERTY(bool isPaused READ isPaused NOTIFY playbackStateChanged)
  Q_PROPERTY(bool isLoading READ isLoading NOTIFY playbackStateChanged)
  Q_PROPERTY(qint64 positionMs READ positionMs NOTIFY positionChanged)
  Q_PROPERTY(qint64 durationMs READ durationMs NOTIFY durationChanged)
  Q_PROPERTY(double volume READ volume WRITE setVolume NOTIFY volumeChanged)
  Q_PROPERTY(double bassBoost READ bassBoost WRITE setBassBoost NOTIFY audioFxChanged)
  Q_PROPERTY(bool punchEnabled READ punchEnabled WRITE setPunchEnabled NOTIFY audioFxChanged)
  Q_PROPERTY(QString qualityLabel READ qualityLabel NOTIFY qualityChanged)
  Q_PROPERTY(bool shuffleMode READ shuffleMode WRITE setShuffleMode NOTIFY modesChanged)
  Q_PROPERTY(bool repeatMode READ repeatMode WRITE setRepeatMode NOTIFY modesChanged)

  Q_PROPERTY(QVariantList queue READ queue NOTIFY queueChanged)
  Q_PROPERTY(int queueIndex READ queueIndex NOTIFY queueChanged)
  Q_PROPERTY(QVariantList history READ history NOTIFY historyChanged)
  Q_PROPERTY(QVariantMap artistProfile READ artistProfile NOTIFY artistProfileChanged)
  // Liked/disliked songs and albums, keyed "track:<id>" / "album:<id>" for
  // bindings, plus the two lists the Liked page shows.
  Q_PROPERTY(QVariantMap ratings READ ratings NOTIFY ratingsChanged)
  Q_PROPERTY(QVariantList likedTracks READ likedTracks NOTIFY ratingsChanged)
  Q_PROPERTY(QVariantList likedAlbums READ likedAlbums NOTIFY ratingsChanged)

  Q_PROPERTY(QVariantList lyrics READ lyrics NOTIFY lyricsChanged)
  Q_PROPERTY(bool lyricsSynced READ lyricsSynced NOTIFY lyricsChanged)
  Q_PROPERTY(int activeLyricIndex READ activeLyricIndex NOTIFY activeLyricIndexChanged)

  Q_PROPERTY(QString statusMessage READ statusMessage NOTIFY statusMessageChanged)
  Q_PROPERTY(bool discordEnabled READ discordEnabled WRITE setDiscordEnabled NOTIFY discordConfigChanged)
  Q_PROPERTY(QString discordClientId READ discordClientId WRITE setDiscordClientId NOTIFY discordConfigChanged)
  Q_PROPERTY(QString discordStatus READ discordStatus NOTIFY discordConfigChanged)
  Q_PROPERTY(bool vinylEnabled READ vinylEnabled WRITE setVinylEnabled NOTIFY vinylConfigChanged)
  Q_PROPERTY(int vinylSize READ vinylSize WRITE setVinylSize NOTIFY vinylConfigChanged)
  Q_PROPERTY(QString accentPreset READ accentPreset WRITE setAccentPreset NOTIFY accentChanged)
  Q_PROPERTY(QVariantList accentPresets READ accentPresets CONSTANT)
  Q_PROPERTY(QColor accent READ accent NOTIFY accentChanged)
  Q_PROPERTY(QColor accentText READ accentText NOTIFY accentChanged)
  Q_PROPERTY(QColor accentFill READ accentFill NOTIFY accentChanged)
  Q_PROPERTY(QColor accentFillHover READ accentFillHover NOTIFY accentChanged)
  Q_PROPERTY(QColor focusRing READ focusRing NOTIFY accentChanged)

 public:
  explicit AppController(QObject* parent = nullptr);
  ~AppController() override;

  bool signedIn() const;
  bool authHelperAvailable() const;
  bool hasWidevine() const;
  bool soundFxAvailable() const { return player_->hasSoundFx(); }
  bool soundFxProbing() const { return !player_->soundFxProbed(); }
  QString storefront() const;

  QVariantList stations() const { return stations_; }
  bool stationsLoading() const { return stationsLoading_; }
  bool stationsError() const { return stationsError_; }
  QVariantList categories() const { return categories_; }
  bool categoriesLoading() const { return categoriesLoading_; }
  bool categoriesError() const { return categoriesError_; }
  QVariantMap activeCategory() const { return activeCategory_; }
  QVariantList categoryPlaylists() const { return categoryPlaylists_; }
  bool categoryLoading() const { return categoryLoading_; }
  bool categoryError() const { return categoryError_; }
  bool songsLoaded() const { return songsLoaded_; }
  bool songsLoading() const { return songsLoading_; }
  bool songsError() const { return songsError_; }
  bool libraryLoading() const { return libraryLoading_; }
  bool libraryError() const { return libraryError_; }
  bool reduceMotion() const { return reduceMotion_; }
  QVariantList recentLibrary() const { return recentLibrary_; }
  QVariantList libraryAlbums() const { return libraryAlbums_; }
  QVariantList librarySongs() const { return librarySongs_; }
  QVariantList libraryPlaylists() const { return libraryPlaylists_; }
  QVariantMap activeCollection() const { return activeCollection_; }

  QString searchQuery() const { return searchQuery_; }
  bool searchLoading() const { return searchLoading_; }
  bool searchError() const { return searchError_; }
  QVariantList searchTracks() const { return searchTracks_; }
  QVariantList searchAlbums() const { return searchAlbums_; }
  QVariantList searchPlaylists() const { return searchPlaylists_; }
  QVariantList searchArtists() const { return searchArtists_; }

  QVariantMap currentTrack() const { return currentTrack_; }
  bool hasActiveTrack() const { return !currentTrack_.isEmpty(); }
  bool isPlaying() const;
  bool stationMode() const { return stationMode_; }
  bool isPaused() const;
  bool isLoading() const;
  qint64 positionMs() const { return positionMs_; }
  qint64 durationMs() const { return durationMs_; }
  double volume() const;
  double bassBoost() const;
  bool punchEnabled() const;
  QString qualityLabel() const;
  bool shuffleMode() const { return shuffleMode_; }
  bool repeatMode() const { return repeatMode_; }

  QVariantList queue() const { return queue_; }
  int queueIndex() const { return queueIndex_; }
  QVariantList history() const { return history_; }
  QVariantMap artistProfile() const { return artistProfile_; }
  QVariantMap ratings() const { return ratings_; }
  QVariantList likedTracks() const { return likedTracks_; }
  QVariantList likedAlbums() const { return likedAlbums_; }

  QVariantList lyrics() const { return lyrics_; }
  bool lyricsSynced() const { return lyricsSynced_; }
  int activeLyricIndex() const { return activeLyricIndex_; }

  QString statusMessage() const { return statusMessage_; }
  bool discordEnabled() const;
  QString discordClientId() const;
  QString discordStatus() const;
  bool vinylEnabled() const { return vinylEnabled_; }
  int vinylSize() const { return vinylSize_; }
  QString accentPreset() const { return accentPreset_; }
  QVariantList accentPresets() const;
  QColor accent() const;
  QColor accentText() const;
  QColor accentFill() const;
  QColor accentFillHover() const;
  QColor focusRing() const;

  void setVolume(double v);
  void setBassBoost(double v);
  void setPunchEnabled(bool enabled);
  void setShuffleMode(bool shuffle);
  void setRepeatMode(bool repeat);
  void setDiscordEnabled(bool enabled);
  void setDiscordClientId(const QString& id);
  void setVinylEnabled(bool enabled);
  void setVinylSize(int px);
  void setAccentPreset(const QString& preset);

 public slots:
  void bootstrap();
  void loginWithApple();
  void setManualUserToken(const QString& token);
  void signOut();
  void refreshAll();
  /// Loads the songs page the first time it becomes visible. Kept separate
  /// from refreshAll so a launch does not parse a library list nobody sees yet.
  void ensureSongsLoaded();
  void loadDiscover(bool force = false);
  void loadStations();

  /// Opens a discover category and loads its chart playlists.
  void openCategory(const QVariantMap& category);

  /// Starts a recommendation tile: a station runs endlessly, a mix playlist
  /// is loaded and played as soon as its track list arrives.
  void playRecommendation(const QVariantMap& item);

  void openCollection(const QString& id, bool isPlaylist, bool isLibrary);
  void search(const QString& query);

  void playTrackFromList(const QVariantList& tracks, int index);
  void playTrackMap(const QVariantMap& track);
  /// Warm a row that the pointer is resting on, so a click on it does not pay
  /// the full webPlayback/licence/first-segment round trip.
  void prefetchTrack(const QVariantMap& track);
  void playCollection(const QVariantMap& collection, bool shuffle);
  void addToQueue(const QVariantMap& track);
  void removeFromQueue(int index);
  void jumpToQueueIndex(int index);

  /// Opens the band/artist page for `name`. Library songs and albums of that
  /// artist show at once; the catalog answers with bio and discography later.
  void openArtist(const QString& name);
  void clearHistory();

  /// Rates a song or an album: 1 likes it, -1 dislikes it, 0 clears the rating.
  /// The app stores its own copy and forwards the rating to Apple Music.
  void rateTrack(const QVariantMap& track, int value);
  void rateAlbum(const QVariantMap& collection, int value);

  void togglePlayPause();
  void pause();
  void resume();
  void stop();
  void nextTrack();
  void previousTrack();
  void seekMs(qint64 ms);

  QString formatTime(qint64 ms) const;
  void clearStatusMessage();

 signals:
  void authChanged();
  void stationsChanged();
  void categoriesChanged();
  void categoryChanged();
  void stationChanged();
  void libraryChanged();
  void activeCollectionChanged();
  void searchChanged();
  void currentTrackChanged();
  void playbackStateChanged();
  void positionChanged();
  void durationChanged();
  void volumeChanged();
  void audioFxChanged();
  void qualityChanged();
  void modesChanged();
  void queueChanged();
  void historyChanged();
  void artistProfileChanged();
  void ratingsChanged();
  void lyricsChanged();
  void activeLyricIndexChanged();
  void statusMessageChanged();
  void discordConfigChanged();
  void vinylConfigChanged();
  void accentChanged();
  void raiseRequested();
  void quitRequested();

 private:
  void startQueueIndex(int idx);
  /// Warms the item after the current one once audio is actually flowing, so
  /// Next does not start the full webPlayback/licence path from zero.
  void prefetchNextTrack();
  void notePlayed(const QVariantMap& track);
  void saveHistory();
  void applyRating(const QString& kind, const QVariantMap& item, int value);
  void rebuildRatings();
  void saveRatings();
  void requestStationTracks();
  void endStation();
  void playStation(const QVariantMap& station);
  void loadLibrary(bool force);
  QVariantList localSongHits(const QString& query) const;
  QVariantList localArtistHits(const QString& query) const;
  void mergeLocalSearchHits();
  void noteLibraryResponse(const QString& key, bool ok = true);
  void clearAccountState();
  void cancelPendingCollectionPlay();
  void restartLoadedTrack();
  void clearPlaybackState();
  void updateActiveLyric(qint64 posMs);
  void showStatus(const QString& msg);
  void syncDiscord();

  TokenStore* tokens_ = nullptr;
  LocalCache* cache_ = nullptr;
  AppleMusicClient* api_ = nullptr;
  AudioPlayer* player_ = nullptr;
  MprisController* mpris_ = nullptr;
  DiscordRpc* discord_ = nullptr;

  QVariantList stations_;
  bool stationsLoading_ = false;
  bool stationsError_ = false;
  quint64 stationsLoadEpoch_ = 0;
  QVariantList categories_;
  bool categoriesLoading_ = false;
  bool categoriesError_ = false;
  quint64 categoriesLoadEpoch_ = 0;
  QVariantMap activeCategory_;
  QVariantList categoryPlaylists_;
  bool categoryLoading_ = false;
  bool categoryError_ = false;
  quint64 categoryLoadEpoch_ = 0;
  bool stationMode_ = false;
  bool stationFetching_ = false;
  bool stationWaitForTracks_ = false;
  QString activeStationId_;
  bool songsLoaded_ = false;
  bool songsLoading_ = false;
  bool songsError_ = false;
  bool songsRequested_ = false;
  bool libraryLoading_ = false;
  bool libraryError_ = false;
  int libraryFailedCount_ = 0;
  bool libraryLoaded_ = false;
  QSet<QString> libraryPendingKeys_;
  bool reduceMotion_ = false;
  quint64 libraryLoadEpoch_ = 0;
  quint64 songsLoadEpoch_ = 0;
  bool sessionRecoveryInFlight_ = false;
  bool sessionRecoveryAttempted_ = false;
  QString lastUserToken_;
  quint64 sessionEpoch_ = 0;
  QVariantList recentLibrary_;
  QVariantList libraryAlbums_;
  QVariantList librarySongs_;
  QVariantList libraryPlaylists_;
  QVariantMap activeCollection_;
  quint64 collectionLoadEpoch_ = 0;

  QString searchQuery_;
  bool searchLoading_ = false;
  bool searchError_ = false;
  quint64 searchLoadEpoch_ = 0;
  QVariantList searchTracks_;
  QVariantList searchAlbums_;
  QVariantList searchPlaylists_;
  QVariantList searchArtists_;

  QVariantMap currentTrack_;
  QVariantList queue_;
  int queueIndex_ = -1;
  QVariantList history_;
  QVariantMap artistProfile_;
  QVariantList ratingEntries_;
  QVariantMap ratings_;
  QVariantList likedTracks_;
  QVariantList likedAlbums_;
  /// Bumped on every startQueueIndex so delayed prefetch work cannot warm a
  /// track the user has already skipped.
  quint64 playGeneration_ = 0;
  bool shuffleMode_ = false;
  bool repeatMode_ = false;

  qint64 positionMs_ = 0;
  qint64 durationMs_ = 0;

  QVariantList lyrics_;
  bool lyricsSynced_ = false;
  int activeLyricIndex_ = -1;
  QString statusMessage_;
  bool vinylEnabled_ = true;
  int vinylSize_ = 104;
  QString accentPreset_ = QStringLiteral("red");
  QString pendingPlayCollectionId_;
  bool pendingPlayCollectionShuffle_ = false;
  quint64 playCollectionEpoch_ = 0;
};

}  // namespace orchard

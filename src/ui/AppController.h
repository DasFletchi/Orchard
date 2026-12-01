#pragma once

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
  Q_PROPERTY(QString storefront READ storefront NOTIFY authChanged)

  Q_PROPERTY(QVariantList chartAlbums READ chartAlbums NOTIFY catalogChanged)
  Q_PROPERTY(bool chartsLoading READ chartsLoading NOTIFY catalogChanged)
  Q_PROPERTY(bool chartsError READ chartsError NOTIFY catalogChanged)
  Q_PROPERTY(QVariantList chartPlaylists READ chartPlaylists NOTIFY catalogChanged)
  Q_PROPERTY(QVariantList chartTracks READ chartTracks NOTIFY catalogChanged)
  Q_PROPERTY(QVariantList stations READ stations NOTIFY stationsChanged)
  Q_PROPERTY(bool songsLoaded READ songsLoaded NOTIFY libraryChanged)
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

  Q_PROPERTY(QVariantMap currentTrack READ currentTrack NOTIFY currentTrackChanged)
  Q_PROPERTY(bool hasActiveTrack READ hasActiveTrack NOTIFY currentTrackChanged)
  Q_PROPERTY(bool isPlaying READ isPlaying NOTIFY playbackStateChanged)
  Q_PROPERTY(bool stationMode READ stationMode NOTIFY stationChanged)
  Q_PROPERTY(bool isPaused READ isPaused NOTIFY playbackStateChanged)
  Q_PROPERTY(bool isLoading READ isLoading NOTIFY playbackStateChanged)
  Q_PROPERTY(qint64 positionMs READ positionMs NOTIFY positionChanged)
  Q_PROPERTY(qint64 durationMs READ durationMs NOTIFY durationChanged)
  Q_PROPERTY(double volume READ volume WRITE setVolume NOTIFY volumeChanged)
  Q_PROPERTY(QString qualityLabel READ qualityLabel NOTIFY qualityChanged)
  Q_PROPERTY(bool shuffleMode READ shuffleMode WRITE setShuffleMode NOTIFY modesChanged)
  Q_PROPERTY(bool repeatMode READ repeatMode WRITE setRepeatMode NOTIFY modesChanged)

  Q_PROPERTY(QVariantList queue READ queue NOTIFY queueChanged)
  Q_PROPERTY(int queueIndex READ queueIndex NOTIFY queueChanged)

  Q_PROPERTY(QVariantList lyrics READ lyrics NOTIFY lyricsChanged)
  Q_PROPERTY(bool lyricsSynced READ lyricsSynced NOTIFY lyricsChanged)
  Q_PROPERTY(int activeLyricIndex READ activeLyricIndex NOTIFY activeLyricIndexChanged)

  Q_PROPERTY(QString statusMessage READ statusMessage NOTIFY statusMessageChanged)
  Q_PROPERTY(bool discordEnabled READ discordEnabled WRITE setDiscordEnabled NOTIFY discordConfigChanged)
  Q_PROPERTY(QString discordClientId READ discordClientId WRITE setDiscordClientId NOTIFY discordConfigChanged)
  Q_PROPERTY(bool vinylEnabled READ vinylEnabled WRITE setVinylEnabled NOTIFY vinylConfigChanged)
  Q_PROPERTY(int vinylSize READ vinylSize WRITE setVinylSize NOTIFY vinylConfigChanged)

 public:
  explicit AppController(QObject* parent = nullptr);
  ~AppController() override;

  bool signedIn() const;
  bool authHelperAvailable() const;
  bool hasWidevine() const;
  QString storefront() const;

  QVariantList chartAlbums() const { return chartAlbums_; }
  bool chartsLoading() const { return chartsLoading_; }
  bool chartsError() const { return chartsError_; }
  QVariantList chartPlaylists() const { return chartPlaylists_; }
  QVariantList chartTracks() const { return chartTracks_; }
  QVariantList stations() const { return stations_; }
  bool songsLoaded() const { return songsLoaded_; }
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

  QVariantMap currentTrack() const { return currentTrack_; }
  bool hasActiveTrack() const { return !currentTrack_.isEmpty(); }
  bool isPlaying() const;
  bool stationMode() const { return stationMode_; }
  bool isPaused() const;
  bool isLoading() const;
  qint64 positionMs() const { return positionMs_; }
  qint64 durationMs() const { return durationMs_; }
  double volume() const;
  QString qualityLabel() const;
  bool shuffleMode() const { return shuffleMode_; }
  bool repeatMode() const { return repeatMode_; }

  QVariantList queue() const { return queue_; }
  int queueIndex() const { return queueIndex_; }

  QVariantList lyrics() const { return lyrics_; }
  bool lyricsSynced() const { return lyricsSynced_; }
  int activeLyricIndex() const { return activeLyricIndex_; }

  QString statusMessage() const { return statusMessage_; }
  bool discordEnabled() const;
  QString discordClientId() const;
  bool vinylEnabled() const { return vinylEnabled_; }
  int vinylSize() const { return vinylSize_; }

  void setVolume(double v);
  void setShuffleMode(bool shuffle);
  void setRepeatMode(bool repeat);
  void setDiscordEnabled(bool enabled);
  void setDiscordClientId(const QString& id);
  void setVinylEnabled(bool enabled);
  void setVinylSize(int px);

 public slots:
  void bootstrap();
  void loginWithApple();
  void setManualUserToken(const QString& token);
  void signOut();
  void refreshAll();
  void loadDiscover();
  void loadStations();

  /// Starts an endless Apple Music station: its rolling track feed becomes the
  /// queue and is refilled whenever the last song starts.
  void playStation(const QVariantMap& station);

  /// Starts a tile of the "For You" row: a station runs endlessly, a mix
  /// playlist is loaded and played as soon as its track list arrives.
  void playRecommendation(const QVariantMap& item);

  void openCollection(const QString& id, bool isPlaylist, bool isLibrary);
  void search(const QString& query);

  void playTrackFromList(const QVariantList& tracks, int index);
  void playTrackMap(const QVariantMap& track);
  void playCollection(const QVariantMap& collection, bool shuffle);
  void addToQueue(const QVariantMap& track);
  void removeFromQueue(int index);
  void jumpToQueueIndex(int index);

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
  void catalogChanged();
  void stationsChanged();
  void stationChanged();
  void libraryChanged();
  void activeCollectionChanged();
  void searchChanged();
  void currentTrackChanged();
  void playbackStateChanged();
  void positionChanged();
  void durationChanged();
  void volumeChanged();
  void qualityChanged();
  void modesChanged();
  void queueChanged();
  void lyricsChanged();
  void activeLyricIndexChanged();
  void statusMessageChanged();
  void discordConfigChanged();
  void vinylConfigChanged();
  void raiseRequested();
  void quitRequested();

 private:
  void startQueueIndex(int idx);
  void requestStationTracks();
  void endStation();
  void continueWithStation();
  void noteLibraryResponse(const QString& key);
  void clearAccountState();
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

  QVariantList chartAlbums_;
  bool chartsLoading_ = false;
  bool chartsError_ = false;
  quint64 chartsLoadEpoch_ = 0;
  QVariantList chartPlaylists_;
  QVariantList chartTracks_;
  QVariantList stations_;
  bool stationMode_ = false;
  bool stationFetching_ = false;
  bool stationWaitForTracks_ = false;
  QString activeStationId_;
  QString personalStationId_;
  QString pendingPlayCollectionId_;
  bool mixQueue_ = false;
  bool songsLoaded_ = false;
  bool libraryLoading_ = false;
  bool libraryError_ = false;
  int libraryPending_ = 0;
  QSet<QString> libraryCompleted_;
  bool reduceMotion_ = false;
  quint64 libraryLoadEpoch_ = 0;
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

  QVariantMap currentTrack_;
  QVariantList queue_;
  int queueIndex_ = -1;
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
};

}  // namespace orchard

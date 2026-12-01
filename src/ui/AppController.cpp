#include "AppController.h"

#include <QDir>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRandomGenerator>
#include <QSettings>
#include <QRegularExpression>
#include <QTimer>

#include <algorithm>

#include "../core/LocalCache.h"
#include "../core/TokenStore.h"
#include "../linux/DiscordRpc.h"
#include "../linux/MprisController.h"

namespace orchard {

namespace {

QVariantMap trackToMap(const TrackItem& t) {
  QString hiResArt = t.artworkUrl;
  // Track art may be inherited from the album (480 px) or be our 160 px
  // thumbnail, so swap whichever size token the URL carries for the hero size.
  static const QRegularExpression artSizeRe(QStringLiteral("(\\d{2,4})x(\\d{2,4})"));
  hiResArt.replace(artSizeRe, QStringLiteral("900x900"));

  return {
      {QStringLiteral("id"), t.id},
      {QStringLiteral("catalogId"), t.catalogId},
      {QStringLiteral("isLibrary"), t.isLibrary},
      {QStringLiteral("title"), t.title},
      {QStringLiteral("artist"), t.artist},
      {QStringLiteral("album"), t.album},
      {QStringLiteral("albumId"), t.albumId},
      {QStringLiteral("albumIsLibrary"), t.albumIsLibrary},
      {QStringLiteral("artworkUrl"), t.artworkUrl},
      {QStringLiteral("highResArtworkUrl"), hiResArt},
      {QStringLiteral("bgColor"), t.bgColorHex},
      {QStringLiteral("previewUrl"), t.previewUrl},
      {QStringLiteral("durationMs"), t.durationMs},
      {QStringLiteral("trackNumber"), t.trackNumber},
      {QStringLiteral("hasLyrics"), t.hasLyrics},
  };
}

QVariantMap stationToMap(const StationItem& s) {
  return {
      {QStringLiteral("id"), s.id},
      {QStringLiteral("catalogId"), s.id},
      {QStringLiteral("isPlaylist"), s.isPlaylist},
      {QStringLiteral("isLibrary"), false},
      {QStringLiteral("title"), s.title},
      {QStringLiteral("subtitle"),
       s.isPlaylist ? QStringLiteral("Mix") : QStringLiteral("Sender")},
      {QStringLiteral("artworkUrl"), s.artworkUrl},
      {QStringLiteral("bgColor"), s.bgColorHex},
      {QStringLiteral("tracks"), QVariantList{}},
  };
}

QVariantMap collectionToMap(const CollectionItem& c) {
  QVariantList trackList;
  trackList.reserve(c.tracks.size());
  for (const auto& t : c.tracks) {
    trackList.push_back(trackToMap(t));
  }
  return {
      {QStringLiteral("id"), c.id},
      {QStringLiteral("catalogId"), c.catalogId},
      {QStringLiteral("isLibrary"), c.isLibrary},
      {QStringLiteral("isPlaylist"), c.isPlaylist},
      {QStringLiteral("title"), c.title},
      {QStringLiteral("subtitle"), c.subtitle},
      {QStringLiteral("artworkUrl"), c.artworkUrl},
      {QStringLiteral("bgColor"), c.bgColorHex},
      {QStringLiteral("releaseYear"), c.releaseYear},
      {QStringLiteral("genre"), c.genre},
      {QStringLiteral("tracks"), trackList},
  };
}

bool desktopPrefersReducedMotion() {
  // KDE stores 0 when the user disabled animations system-wide.
  QSettings settings(QDir::homePath() + QStringLiteral("/.config/kdeglobals"),
                     QSettings::IniFormat);
  const double factor =
      settings.value(QStringLiteral("KDE/AnimationDurationFactor"), 1.0).toDouble();
  return factor <= 0.0;
}

template <typename T, typename Fn>
QVariantList toVariantList(const QVector<T>& items, Fn&& fn) {
  QVariantList out;
  out.reserve(items.size());
  for (const auto& item : items) {
    out.push_back(fn(item));
  }
  return out;
}

}  // namespace

AppController::AppController(QObject* parent)
    : QObject(parent),
      tokens_(new TokenStore(this)),
      cache_(new LocalCache()),
      api_(new AppleMusicClient(tokens_, cache_, this)),
      player_(new AudioPlayer(this)),
      mpris_(new MprisController(this, this)),
      discord_(new DiscordRpc(this)),
      reduceMotion_(desktopPrefersReducedMotion()) {
  cache_->open();
  tokens_->loadFromDisk();
  lastUserToken_ = tokens_->musicUserToken();

  if (const auto cfgStr = cache_->get(QStringLiteral("settings:app"))) {
    const QJsonObject cfg = QJsonDocument::fromJson(cfgStr->toUtf8()).object();
    if (cfg.contains(QStringLiteral("volume"))) {
      player_->setVolume(cfg.value(QStringLiteral("volume")).toDouble(0.85));
    }
    if (cfg.contains(QStringLiteral("discordEnabled"))) {
      discord_->setEnabled(cfg.value(QStringLiteral("discordEnabled")).toBool(true));
    }
    if (cfg.contains(QStringLiteral("discordClientId"))) {
      const QString cid = cfg.value(QStringLiteral("discordClientId")).toString();
      if (!cid.isEmpty()) discord_->setClientId(cid);
    }
    if (cfg.contains(QStringLiteral("vinylEnabled"))) {
      vinylEnabled_ = cfg.value(QStringLiteral("vinylEnabled")).toBool(true);
    }
    if (cfg.contains(QStringLiteral("vinylDiscSize"))) {
      vinylSize_ = std::clamp(cfg.value(QStringLiteral("vinylDiscSize")).toInt(104), 64, 140);
    }
    if (cfg.contains(QStringLiteral("licenseVariant"))) {
      player_->setLicenseVariantHint(cfg.value(QStringLiteral("licenseVariant")).toInt(-1));
    }
  }

  connect(tokens_, &TokenStore::credentialsChanged, this, [this]() {
    sessionRecoveryInFlight_ = false;

    // Drop late responses and scoped cache entries from the previous account.
    const QString userToken = tokens_->musicUserToken();
    if (userToken != lastUserToken_) {
      lastUserToken_ = userToken;
      api_->setSessionEpoch(++sessionEpoch_);
      // A manual token paste / account switch must not keep the old library.
      // signOut() already cleared synchronously before emptying the token.
      if (!userToken.isEmpty()) clearAccountState();
    }

    player_->setCredentials(tokens_->developerToken(), tokens_->musicUserToken());
    emit authChanged();
    refreshAll();
  });
  connect(tokens_, &TokenStore::loginFailed, this, [this](const QString& err) {
    sessionRecoveryInFlight_ = false;
    showStatus(err);
  });

  connect(api_, &AppleMusicClient::discoverChartsLoaded, this,
          [this](const QVector<CollectionItem>& albums, const QVector<CollectionItem>& playlists,
                 const QVector<TrackItem>& topTracks) {
            chartsLoading_ = false;
            chartsError_ = false;
            chartAlbums_ = toVariantList(albums, [](const auto& a) { return collectionToMap(a); });
            chartPlaylists_ =
                toVariantList(playlists, [](const auto& p) { return collectionToMap(p); });
            chartTracks_ = toVariantList(topTracks, [](const auto& t) { return trackToMap(t); });
            emit catalogChanged();
          });

  connect(api_, &AppleMusicClient::stationsLoaded, this,
          [this](const QVector<StationItem>& stations) {
            personalStationId_.clear();
            for (const auto& s : stations) {
              if (s.isPersonal) {
                personalStationId_ = s.id;
                break;
              }
            }
            stations_ = toVariantList(stations, [](const auto& s) { return stationToMap(s); });
            emit stationsChanged();
          });

  connect(api_, &AppleMusicClient::stationTracksLoaded, this,
          [this](const QString& stationId, const QVector<TrackItem>& tracks) {
            if (!stationMode_ || stationId != activeStationId_) return;
            stationFetching_ = false;

            QSet<QString> seen;
            for (const auto& queued : queue_) {
              seen.insert(queued.toMap().value(QStringLiteral("catalogId")).toString());
            }
            int added = 0;
            for (const auto& t : tracks) {
              // The feed is rolling but may repeat a song within a session.
              if (t.catalogId.isEmpty() || seen.contains(t.catalogId)) continue;
              seen.insert(t.catalogId);
              queue_.push_back(trackToMap(t));
              ++added;
            }
            if (added == 0) {
              // Every song was already queued: a repeat beats a silent stop.
              for (const auto& t : tracks) {
                if (t.catalogId.isEmpty()) continue;
                queue_.push_back(trackToMap(t));
                ++added;
              }
            }
            if (added > 0) emit queueChanged();

            if (!stationWaitForTracks_) return;
            stationWaitForTracks_ = false;
            if (queue_.isEmpty()) {
              endStation();
              showStatus(QStringLiteral("Dieser Sender liefert gerade keine Titel."));
            } else if (added > 0) {
              startQueueIndex(std::max(0, queueIndex_ + 1));
            } else {
              // Nothing playable in the slice: say so instead of stopping mute.
              showStatus(QStringLiteral("Der Sender liefert gerade keine weiteren Titel."));
            }
          });

  connect(api_, &AppleMusicClient::stationTracksFailed, this, [this](const QString& stationId) {
    if (stationId != activeStationId_) return;
    stationFetching_ = false;
    stationWaitForTracks_ = false;
    if (queue_.isEmpty()) {
      endStation();
      showStatus(QStringLiteral("Sender konnte nicht geladen werden."));
    } else {
      showStatus(QStringLiteral("Sender liefert gerade keine weiteren Titel."));
    }
  });

  connect(api_, &AppleMusicClient::libraryRecentlyAddedLoaded, this,
          [this](const QVector<CollectionItem>& items) {
            if (!tokens_->isSignedIn()) return;
            noteLibraryResponse(QStringLiteral("recent"));
            recentLibrary_ = toVariantList(items, [](const auto& c) { return collectionToMap(c); });
            emit libraryChanged();
          });

  connect(api_, &AppleMusicClient::libraryAlbumsLoaded, this,
          [this](const QVector<CollectionItem>& albums) {
            if (!tokens_->isSignedIn()) return;
            noteLibraryResponse(QStringLiteral("albums"));
            libraryAlbums_ = toVariantList(albums, [](const auto& c) { return collectionToMap(c); });
            emit libraryChanged();
          });

  connect(api_, &AppleMusicClient::librarySongsLoaded, this,
          [this](const QVector<TrackItem>& songs) {
            if (!tokens_->isSignedIn()) return;
            noteLibraryResponse(QStringLiteral("songs"));
            libraryError_ = false;
            songsLoaded_ = true;
            librarySongs_ = toVariantList(songs, [](const auto& t) { return trackToMap(t); });
            emit libraryChanged();
          });

  connect(api_, &AppleMusicClient::libraryPlaylistsLoaded, this,
          [this](const QVector<CollectionItem>& playlists) {
            if (!tokens_->isSignedIn()) return;
            noteLibraryResponse(QStringLiteral("playlists"));
            libraryPlaylists_ =
                toVariantList(playlists, [](const auto& c) { return collectionToMap(c); });
            emit libraryChanged();
          });

  connect(api_, &AppleMusicClient::collectionDetailLoaded, this,
          [this](const CollectionItem& col) {
            const QString requestedId =
                activeCollection_.value(QStringLiteral("id")).toString();
            // A slow earlier request must not replace the album opened later,
            // and nothing may repopulate the page after sign-out cleared it.
            if (requestedId.isEmpty() || requestedId != col.id) return;
            ++collectionLoadEpoch_;
            activeCollection_ = collectionToMap(col);
            emit activeCollectionChanged();

            // A mix from the "For You" row starts playing once its track list
            // arrives instead of making the user press play again.
            if (!pendingPlayCollectionId_.isEmpty() && col.id == pendingPlayCollectionId_) {
              pendingPlayCollectionId_.clear();
              // A mix that is over is not the end: the personal station feed
              // keeps the music going (Apple's autoplay behaves the same way).
              // Set after playCollection: playing a list ends any station.
              const bool hasTracks =
                  !activeCollection_.value(QStringLiteral("tracks")).toList().isEmpty();
              playCollection(activeCollection_, false);
              mixQueue_ = hasTracks;
              if (!hasTracks) showStatus(QStringLiteral("Dieser Mix enthält gerade keine Titel."));
            }
          });

  connect(api_, &AppleMusicClient::collectionDetailFailed, this, [this](const QString& id) {
    if (activeCollection_.value(QStringLiteral("id")).toString() != id) return;
    if (pendingPlayCollectionId_ == id) {
      pendingPlayCollectionId_.clear();
      showStatus(QStringLiteral("Mix konnte nicht geladen werden."));
    }
    ++collectionLoadEpoch_;
    // A cached copy was already delivered; keep showing it.
    if (!activeCollection_.value(QStringLiteral("title")).toString().isEmpty()) return;
    activeCollection_[QStringLiteral("loading")] = false;
    activeCollection_[QStringLiteral("error")] = true;
    emit activeCollectionChanged();
  });

  connect(api_, &AppleMusicClient::searchResultsLoaded, this,
          [this](const QString& q, const SearchResults& res) {
            if (q != searchQuery_) return;
            searchLoading_ = false;
            searchError_ = false;
            searchTracks_ = toVariantList(res.tracks, [](const auto& t) { return trackToMap(t); });
            searchAlbums_ =
                toVariantList(res.albums, [](const auto& a) { return collectionToMap(a); });
            searchPlaylists_ =
                toVariantList(res.playlists, [](const auto& p) { return collectionToMap(p); });
            emit searchChanged();
          });

  connect(api_, &AppleMusicClient::lyricsLoaded, this,
          [this](const QString& trackId, const QVector<LyricLine>& lines, bool isSynced) {
            const QString curCat = currentTrack_.value(QStringLiteral("catalogId")).toString();
            if (curCat.isEmpty() || trackId != curCat) return;

            QVariantList list;
            list.reserve(lines.size());
            for (const auto& l : lines) {
              list.push_back(QVariantMap{
                  {QStringLiteral("startMs"), l.startMs},
                  {QStringLiteral("endMs"), l.endMs},
                  {QStringLiteral("text"), l.text},
              });
            }
            lyrics_ = std::move(list);
            lyricsSynced_ = isSynced;
            activeLyricIndex_ = -1;
            emit lyricsChanged();
            updateActiveLyric(positionMs_);
          });

  connect(api_, &AppleMusicClient::sessionInvalidated, this, [this]() {
    if (sessionRecoveryInFlight_) return;

    // Refresh the public JWT once per session even if its expiry looks fine:
    // Apple can revoke it early. If a freshly fetched token is still rejected,
    // the Apple account session itself is gone.
    if (!sessionRecoveryAttempted_) {
      sessionRecoveryAttempted_ = true;
      sessionRecoveryInFlight_ = true;
      showStatus(QStringLiteral("Apple-Sitzung wird erneuert…"));
      tokens_->refreshDeveloperTokenAsync(true);
      return;
    }

    if (tokens_->isSignedIn()) {
      signOut();
    }
    showStatus(QStringLiteral("Apple-Sitzung abgelaufen, bitte neu anmelden."));
  });
  connect(api_, &AppleMusicClient::requestFailed, this, &AppController::showStatus);

  connect(player_, &AudioPlayer::stateChanged, this, [this](AudioPlayer::PlaybackState) {
    emit playbackStateChanged();
    mpris_->notifyPlaybackStateChanged();
    syncDiscord();
  });

  connect(player_, &AudioPlayer::positionChanged, this, [this](qint64 posMs) {
    positionMs_ = posMs;
    emit positionChanged();
    updateActiveLyric(posMs);
  });

  connect(player_, &AudioPlayer::durationChanged, this, [this](qint64 durMs) {
    if (durMs > 0) {
      durationMs_ = durMs;
      emit durationChanged();
      mpris_->notifyTrackChanged();
      syncDiscord();
    }
  });

  connect(player_, &AudioPlayer::qualityChanged, this, &AppController::qualityChanged);

  connect(player_, &AudioPlayer::trackFinished, this, [this]() {
    // A station is already endless: repeat and shuffle must not trap it on the
    // buffered slice, they would either loop one song or replay a few.
    if (stationMode_) {
      nextTrack();
      return;
    }
    if (repeatMode_ && queueIndex_ >= 0) {
      startQueueIndex(queueIndex_);
      return;
    }
    nextTrack();
  });

  connect(player_, &AudioPlayer::errorOccurred, this, &AppController::showStatus);
}

AppController::~AppController() {
  QJsonObject cfg;
  cfg[QStringLiteral("volume")] = player_->volume();
  cfg[QStringLiteral("discordEnabled")] = discord_->isEnabled();
  cfg[QStringLiteral("discordClientId")] = discord_->clientId();
  cfg[QStringLiteral("vinylEnabled")] = vinylEnabled_;
  cfg[QStringLiteral("vinylDiscSize")] = vinylSize_;
  cfg[QStringLiteral("licenseVariant")] = player_->licenseVariantHint();
  cache_->put(QStringLiteral("settings:app"),
              QString::fromUtf8(QJsonDocument(cfg).toJson(QJsonDocument::Compact)));
  delete cache_;
  cache_ = nullptr;
}

bool AppController::signedIn() const { return tokens_->isSignedIn(); }
bool AppController::authHelperAvailable() const { return tokens_->authHelperAvailable(); }
bool AppController::hasWidevine() const { return player_->hasWidevineCdm(); }
QString AppController::storefront() const { return tokens_->storefront(); }
bool AppController::isPlaying() const {
  return player_->state() == AudioPlayer::PlaybackState::Playing;
}
bool AppController::isPaused() const {
  return player_->state() == AudioPlayer::PlaybackState::Paused;
}
bool AppController::isLoading() const {
  return player_->state() == AudioPlayer::PlaybackState::Loading;
}
double AppController::volume() const { return player_->volume(); }
QString AppController::qualityLabel() const { return player_->qualityLabel(); }
bool AppController::discordEnabled() const { return discord_->isEnabled(); }
QString AppController::discordClientId() const { return discord_->clientId(); }

void AppController::setVolume(double v) {
  player_->setVolume(v);
  emit volumeChanged();
}

void AppController::setShuffleMode(bool shuffle) {
  if (shuffleMode_ == shuffle) return;
  shuffleMode_ = shuffle;
  emit modesChanged();
}

void AppController::setRepeatMode(bool repeat) {
  if (repeatMode_ == repeat) return;
  repeatMode_ = repeat;
  emit modesChanged();
}

void AppController::setDiscordEnabled(bool enabled) {
  discord_->setEnabled(enabled);
  emit discordConfigChanged();
  syncDiscord();
}

void AppController::setDiscordClientId(const QString& id) {
  discord_->setClientId(id);
  emit discordConfigChanged();
  syncDiscord();
}

void AppController::setVinylEnabled(bool enabled) {
  if (vinylEnabled_ == enabled) return;
  vinylEnabled_ = enabled;
  emit vinylConfigChanged();
}

void AppController::setVinylSize(int px) {
  const int clamped = std::clamp(px, 64, 140);
  if (vinylSize_ == clamped) return;
  vinylSize_ = clamped;
  emit vinylConfigChanged();
}

void AppController::bootstrap() {
  if (tokens_->developerToken().isEmpty()) {
    tokens_->refreshDeveloperTokenAsync();
    return;
  }

  player_->setCredentials(tokens_->developerToken(), tokens_->musicUserToken());
  emit authChanged();
  refreshAll();

  // A cached JWT that is still valid skips Apple's multi-megabyte web bundle
  // download entirely. Only an actual token rotation triggers one more reload.
  tokens_->refreshDeveloperTokenAsync();
}

void AppController::loginWithApple() {
  sessionRecoveryAttempted_ = false;
  showStatus(QStringLiteral("Anmeldefenster geöffnet…"));
  tokens_->launchInteractiveLogin();
}

void AppController::setManualUserToken(const QString& token) {
  const QString cleaned = token.trimmed();
  if (cleaned.isEmpty()) {
    showStatus(QStringLiteral("Kein Token eingegeben."));
    return;
  }
  if (cleaned.size() < 32) {
    showStatus(QStringLiteral("Der Token sieht zu kurz aus."));
    return;
  }
  sessionRecoveryAttempted_ = false;
  tokens_->setMusicUserToken(cleaned);
  showStatus(QStringLiteral("Token gespeichert, Mediathek wird geladen."));
}

void AppController::clearAccountState() {
  player_->stop();

  songsLoaded_ = false;
  libraryLoading_ = false;
  libraryError_ = false;
  libraryPending_ = 0;
  libraryCompleted_.clear();
  ++libraryLoadEpoch_;
  sessionRecoveryAttempted_ = false;
  sessionRecoveryInFlight_ = false;
  recentLibrary_.clear();
  libraryAlbums_.clear();
  librarySongs_.clear();
  libraryPlaylists_.clear();
  stations_.clear();
  endStation();
  emit stationsChanged();
  emit libraryChanged();

  searchQuery_.clear();
  searchLoading_ = false;
  searchError_ = false;
  ++searchLoadEpoch_;
  searchTracks_.clear();
  searchAlbums_.clear();
  searchPlaylists_.clear();
  emit searchChanged();

  activeCollection_.clear();
  ++collectionLoadEpoch_;
  emit activeCollectionChanged();

  queue_.clear();
  queueIndex_ = -1;
  emit queueChanged();
  clearPlaybackState();
}

void AppController::signOut() {
  clearAccountState();
  tokens_->clearUserSession();
  showStatus(QStringLiteral("Abgemeldet."));
}

void AppController::refreshAll() {
  if (tokens_->developerToken().isEmpty()) return;
  if (tokens_->isSignedIn()) {
    libraryLoading_ = true;
    libraryError_ = false;
    libraryPending_ = 4;
    libraryCompleted_.clear();
    const quint64 loadEpoch = ++libraryLoadEpoch_;
    emit libraryChanged();

    // The API emits no failure signal for library requests; end the skeleton
    // instead of leaving it spinning forever on a dead session or rate limit.
    QTimer::singleShot(12000, this, [this, loadEpoch]() {
      if (loadEpoch != libraryLoadEpoch_ || !libraryLoading_) return;
      libraryLoading_ = false;
      libraryPending_ = 0;
      libraryCompleted_.clear();
      libraryError_ = true;
      emit libraryChanged();
    });

    api_->fetchStorefront();
    loadStations();
    api_->fetchLibraryRecentlyAdded();
    api_->fetchLibraryAlbums();
    api_->fetchLibrarySongs();
    api_->fetchLibraryPlaylists();
  }
}

void AppController::loadDiscover() {
  if (tokens_->developerToken().isEmpty()) return;

  chartsLoading_ = true;
  chartsError_ = false;
  const quint64 loadEpoch = ++chartsLoadEpoch_;
  emit catalogChanged();

  // Charts has no failure signal either; never leave an endless skeleton.
  QTimer::singleShot(12000, this, [this, loadEpoch]() {
    if (loadEpoch != chartsLoadEpoch_ || !chartsLoading_) return;
    chartsLoading_ = false;
    chartsError_ = true;
    emit catalogChanged();
  });

  api_->fetchDiscoverCharts();
  loadStations();
}

void AppController::loadStations() {
  if (!tokens_->isSignedIn()) {
    if (!stations_.isEmpty()) {
      stations_.clear();
      emit stationsChanged();
    }
    return;
  }
  api_->fetchStations();
}

void AppController::playStation(const QVariantMap& station) {
  const QString id = station.value(QStringLiteral("id")).toString();
  if (id.isEmpty()) return;
  // A pending mix must not start over the station the user just picked.
  pendingPlayCollectionId_.clear();
  mixQueue_ = false;

  player_->stop();
  clearPlaybackState();
  activeStationId_ = id;
  stationMode_ = true;
  stationWaitForTracks_ = true;
  stationFetching_ = false;
  queue_.clear();
  queueIndex_ = -1;
  emit queueChanged();
  emit stationChanged();
  showStatus(QStringLiteral("Sender „%1“ wird geladen…")
                 .arg(station.value(QStringLiteral("title")).toString()));
  requestStationTracks();
}

void AppController::requestStationTracks() {
  if (!stationMode_ || stationFetching_ || activeStationId_.isEmpty()) return;
  stationFetching_ = true;
  api_->fetchStationNextTracks(activeStationId_);
}

void AppController::endStation() {
  stationMode_ = false;
  stationFetching_ = false;
  stationWaitForTracks_ = false;
  activeStationId_.clear();
  pendingPlayCollectionId_.clear();
  mixQueue_ = false;
  emit stationChanged();
}

void AppController::continueWithStation() {
  if (personalStationId_.isEmpty()) return;
  mixQueue_ = false;
  stationMode_ = true;
  activeStationId_ = personalStationId_;
  stationFetching_ = false;
  stationWaitForTracks_ = true;
  queue_.clear();
  queueIndex_ = -1;
  emit queueChanged();
  emit stationChanged();
  showStatus(QStringLiteral("Mix zu Ende – dein Sender läuft weiter."));
  requestStationTracks();
}

void AppController::playRecommendation(const QVariantMap& item) {
  if (item.value(QStringLiteral("isPlaylist")).toBool()) {
    const QString id = item.value(QStringLiteral("id")).toString();
    if (id.isEmpty()) return;
    pendingPlayCollectionId_ = id;
    openCollection(id, /*isPlaylist=*/true, /*isLibrary=*/false);
    return;
  }
  playStation(item);
}

void AppController::openCollection(const QString& id, bool isPlaylist, bool isLibrary) {
  if (!pendingPlayCollectionId_.isEmpty() && pendingPlayCollectionId_ != id) {
    pendingPlayCollectionId_.clear();
  }
  // Drop the previous album immediately; otherwise the detail page keeps
  // showing the old track list until the new request lands. Retrying after a
  // failure also resets the error state.
  const bool sameId = activeCollection_.value(QStringLiteral("id")).toString() == id;
  if (!sameId || activeCollection_.value(QStringLiteral("error")).toBool()) {
    activeCollection_ = QVariantMap{
        {QStringLiteral("id"), id},
        {QStringLiteral("isPlaylist"), isPlaylist},
        {QStringLiteral("isLibrary"), isLibrary},
        {QStringLiteral("loading"), true},
    };
    emit activeCollectionChanged();
  }
  // Even when the request cannot start (empty developer token) or the API
  // rejects it silently, the detail page must leave its loading state.
  const quint64 loadEpoch = ++collectionLoadEpoch_;
  QTimer::singleShot(12000, this, [this, id, loadEpoch]() {
    if (loadEpoch != collectionLoadEpoch_) return;
    if (activeCollection_.value(QStringLiteral("id")).toString() != id) return;
    if (!activeCollection_.value(QStringLiteral("loading")).toBool()) return;
    if (pendingPlayCollectionId_ == id) {
      pendingPlayCollectionId_.clear();
      showStatus(QStringLiteral("Mix konnte nicht geladen werden."));
    }
    activeCollection_[QStringLiteral("loading")] = false;
    activeCollection_[QStringLiteral("error")] = true;
    emit activeCollectionChanged();
  });

  api_->fetchCollectionDetail(id, isPlaylist, isLibrary);
}

void AppController::search(const QString& query) {
  searchQuery_ = query.trimmed();
  searchError_ = false;
  const quint64 loadEpoch = ++searchLoadEpoch_;
  if (searchQuery_.isEmpty()) {
    searchLoading_ = false;
    searchTracks_.clear();
    searchAlbums_.clear();
    searchPlaylists_.clear();
    emit searchChanged();
    return;
  }

  // Instant local match over cached library songs while catalog search loads.
  QVariantList localHits;
  const QString lower = searchQuery_.toLower();
  for (const auto& v : librarySongs_) {
    const QVariantMap m = v.toMap();
    if (m.value(QStringLiteral("title")).toString().toLower().contains(lower) ||
        m.value(QStringLiteral("artist")).toString().toLower().contains(lower)) {
      localHits.push_back(m);
      if (localHits.size() >= 10) break;
    }
  }

  // Never leave old albums under a new query while the request is in flight.
  searchTracks_ = localHits;
  searchAlbums_.clear();
  searchPlaylists_.clear();
  searchLoading_ = true;
  emit searchChanged();

  QTimer::singleShot(12000, this, [this, loadEpoch]() {
    if (loadEpoch != searchLoadEpoch_ || !searchLoading_) return;
    searchLoading_ = false;
    searchError_ = true;
    emit searchChanged();
  });

  api_->searchCatalog(searchQuery_);
}

void AppController::noteLibraryResponse(const QString& key) {
  // asyncGet can deliver a cached body and then the network body for the same
  // endpoint; count each endpoint only once per refresh.
  if (libraryCompleted_.contains(key)) return;
  libraryCompleted_.insert(key);
  if (libraryPending_ > 0) --libraryPending_;
  if (libraryPending_ == 0) libraryLoading_ = false;
}

void AppController::playTrackFromList(const QVariantList& tracks, int index) {
  if (tracks.isEmpty() || index < 0 || index >= tracks.size()) return;
  // Any explicit pick ends the endless station it may have interrupted.
  endStation();
  queue_ = tracks;
  emit queueChanged();
  startQueueIndex(index);
}

void AppController::playTrackMap(const QVariantMap& track) {
  if (track.isEmpty()) return;
  endStation();
  queue_ = {track};
  emit queueChanged();
  startQueueIndex(0);
}

void AppController::playCollection(const QVariantMap& collection, bool shuffle) {
  const QVariantList tracks = collection.value(QStringLiteral("tracks")).toList();
  if (tracks.isEmpty()) return;
  setShuffleMode(shuffle);
  int startIdx = 0;
  if (shuffle && tracks.size() > 1) {
    startIdx = QRandomGenerator::global()->bounded(tracks.size());
  }
  playTrackFromList(tracks, startIdx);
}

void AppController::addToQueue(const QVariantMap& track) {
  if (track.isEmpty()) return;
  queue_.push_back(track);
  emit queueChanged();
  if (queueIndex_ < 0) startQueueIndex(0);
}

void AppController::removeFromQueue(int index) {
  if (index < 0 || index >= queue_.size()) return;
  queue_.removeAt(index);
  if (index < queueIndex_) {
    --queueIndex_;
  } else if (index == queueIndex_) {
    if (queue_.isEmpty()) {
      queueIndex_ = -1;
      stop();
      if (stationMode_) {
        // The station keeps running and refills the empty queue.
        stationWaitForTracks_ = true;
        requestStationTracks();
      } else {
        clearPlaybackState();
      }
    } else {
      startQueueIndex(std::min(queueIndex_, static_cast<int>(queue_.size()) - 1));
    }
  }
  emit queueChanged();
}

void AppController::jumpToQueueIndex(int index) {
  if (index >= 0 && index < queue_.size()) {
    startQueueIndex(index);
  }
}

void AppController::restartLoadedTrack() {
  // After the queue ends or a manual stop the track stays loaded, but the
  // engine is in Stopped and togglePlayPause() cannot leave that state.
  if (hasActiveTrack() && !queue_.isEmpty()) {
    startQueueIndex(std::max(0, queueIndex_));
  }
}

void AppController::clearPlaybackState() {
  currentTrack_.clear();
  positionMs_ = 0;
  durationMs_ = 0;
  lyrics_.clear();
  lyricsSynced_ = false;
  activeLyricIndex_ = -1;
  emit currentTrackChanged();
  emit positionChanged();
  emit durationChanged();
  emit lyricsChanged();
  emit activeLyricIndexChanged();
  mpris_->notifyTrackChanged();
  syncDiscord();
}

void AppController::startQueueIndex(int idx) {
  if (idx < 0 || idx >= queue_.size()) return;
  queueIndex_ = idx;
  currentTrack_ = queue_.at(idx).toMap();
  positionMs_ = 0;
  durationMs_ = currentTrack_.value(QStringLiteral("durationMs")).toLongLong();
  lyrics_.clear();
  lyricsSynced_ = false;
  activeLyricIndex_ = -1;

  emit queueChanged();
  emit currentTrackChanged();
  emit positionChanged();
  emit durationChanged();
  emit lyricsChanged();
  emit activeLyricIndexChanged();

  const QString id = currentTrack_.value(QStringLiteral("id")).toString();
  const QString catId = currentTrack_.value(QStringLiteral("catalogId")).toString();
  const bool isLib = currentTrack_.value(QStringLiteral("isLibrary")).toBool();
  const QString preview = currentTrack_.value(QStringLiteral("previewUrl")).toString();

  player_->playAppleTrack(id, catId, isLib, preview);
  // While the last buffered song plays, fetch the next slice of the station.
  if (stationMode_ && queueIndex_ + 1 >= queue_.size()) requestStationTracks();
  api_->fetchLyrics(catId);
  mpris_->notifyTrackChanged();
  syncDiscord();
}

void AppController::togglePlayPause() {
  if (!hasActiveTrack()) {
    if (!queue_.isEmpty()) startQueueIndex(0);
    return;
  }
  if (player_->state() == AudioPlayer::PlaybackState::Stopped) {
    restartLoadedTrack();
    return;
  }
  player_->togglePlayPause();
}

void AppController::pause() { player_->pause(); }

void AppController::resume() {
  if (player_->state() == AudioPlayer::PlaybackState::Stopped) {
    restartLoadedTrack();
    return;
  }
  player_->resume();
}
void AppController::stop() { player_->stop(); }

void AppController::nextTrack() {
  if (queue_.isEmpty()) return;
  if (stationMode_) {
    // Endless: advance inside the buffer, and keep the slot open while the
    // rolling feed delivers more instead of stopping at the last song.
    // Shuffle and repeat must not apply, they would only replay the slice.
    if (queueIndex_ + 1 < queue_.size()) {
      startQueueIndex(queueIndex_ + 1);
    } else {
      stationWaitForTracks_ = true;
      requestStationTracks();
    }
    return;
  }
  if (shuffleMode_ && queue_.size() > 1) {
    int next = queueIndex_;
    while (next == queueIndex_) {
      next = QRandomGenerator::global()->bounded(queue_.size());
    }
    startQueueIndex(next);
    return;
  }
  if (queueIndex_ + 1 < queue_.size()) {
    startQueueIndex(queueIndex_ + 1);
  } else if (repeatMode_) {
    startQueueIndex(0);
  } else if (mixQueue_ && !personalStationId_.isEmpty()) {
    continueWithStation();
  } else {
    player_->stop();
  }
}

void AppController::previousTrack() {
  if (queue_.isEmpty()) return;
  if (positionMs_ > 3500) {
    seekMs(0);
    return;
  }
  if (queueIndex_ > 0) {
    startQueueIndex(queueIndex_ - 1);
  } else if (repeatMode_) {
    startQueueIndex(static_cast<int>(queue_.size()) - 1);
  } else {
    seekMs(0);
  }
}

void AppController::seekMs(qint64 ms) {
  player_->seekMs(ms);
  mpris_->notifySeeked(ms);
  syncDiscord();
}

void AppController::updateActiveLyric(qint64 posMs) {
  if (!lyricsSynced_ || lyrics_.isEmpty()) return;
  int found = -1;
  for (int i = 0; i < lyrics_.size(); ++i) {
    const qint64 st = lyrics_.at(i).toMap().value(QStringLiteral("startMs")).toLongLong();
    if (st <= posMs + 150) {
      found = i;
    } else {
      break;
    }
  }
  if (found != activeLyricIndex_) {
    activeLyricIndex_ = found;
    emit activeLyricIndexChanged();
  }
}

QString AppController::formatTime(qint64 ms) const {
  if (ms < 0) ms = 0;
  const qint64 totalSec = ms / 1000;
  const qint64 mins = totalSec / 60;
  const qint64 secs = totalSec % 60;
  return QStringLiteral("%1:%2").arg(mins).arg(secs, 2, 10, QLatin1Char('0'));
}

void AppController::showStatus(const QString& msg) {
  statusMessage_ = msg;
  emit statusMessageChanged();
  // A license diagnosis is longer than a normal status line and needs to stay
  // on screen long enough to read and copy.
  const int visibleMs = msg.size() > 80 ? 9000 : 4500;
  QTimer::singleShot(visibleMs, this, [this, msg]() {
    if (statusMessage_ == msg) {
      clearStatusMessage();
    }
  });
}

void AppController::clearStatusMessage() {
  if (!statusMessage_.isEmpty()) {
    statusMessage_.clear();
    emit statusMessageChanged();
  }
}

void AppController::syncDiscord() {
  if (!hasActiveTrack()) {
    discord_->clearActivity();
    return;
  }
  discord_->updateListening(
      currentTrack_.value(QStringLiteral("title")).toString(),
      currentTrack_.value(QStringLiteral("artist")).toString(),
      currentTrack_.value(QStringLiteral("album")).toString(),
      currentTrack_.value(QStringLiteral("artworkUrl")).toString(),
      positionMs_, durationMs_, isPlaying());
}

}  // namespace orchard

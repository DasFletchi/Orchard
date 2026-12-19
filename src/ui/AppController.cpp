#include "AppController.h"

#include <QDateTime>
#include <QDir>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRandomGenerator>
#include <QSettings>
#include <QRegularExpression>
#include <QTimer>
#include <QVector>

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
      {QStringLiteral("isLibrary"), false},
      {QStringLiteral("title"), s.title},
      {QStringLiteral("subtitle"), QStringLiteral("Station")},
      {QStringLiteral("artworkUrl"), s.artworkUrl},
      {QStringLiteral("artworkSmallUrl"), s.artworkSmallUrl},
      {QStringLiteral("bgColor"), s.bgColorHex},
      {QStringLiteral("tracks"), QVariantList{}},
  };
}

QVariantMap artistToMap(const ArtistHit& a) {
  return {
      {QStringLiteral("name"), a.name},
      {QStringLiteral("artworkUrl"), a.artworkUrl},
      {QStringLiteral("genre"), a.genre},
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
      {QStringLiteral("artworkSmallUrl"), c.artworkSmallUrl},
      {QStringLiteral("bgColor"), c.bgColorHex},
      {QStringLiteral("releaseYear"), c.releaseYear},
      {QStringLiteral("genre"), c.genre},
      {QStringLiteral("tracks"), trackList},
  };
}

struct AccentStyle {
  const char* id;
  const char* name;
  const char* accent;
  const char* accentText;
  const char* accentFill;
  const char* accentFillHover;
  const char* focusRing;
};

const QVector<AccentStyle>& accentStyles() {
  // Each pair keeps white text on the filled buttons >= 4.5:1 and the lighter
  // text tone >= 4.5:1 on surfaceActive.
  static const QVector<AccentStyle> styles = {
      {"red", "Red", "#FA2D48", "#FF6B7F", "#C81C34", "#D01F38", "#FA2D48"},
      {"orange", "Orange", "#FF8A3D", "#FFB27D", "#B84E0D", "#C25712", "#FF8A3D"},
      {"amber", "Amber", "#F5B83D", "#FFD479", "#8C5905", "#9A6206", "#F5B83D"},
      {"green", "Green", "#34D399", "#6EE7B7", "#0B6A4A", "#0C7552", "#34D399"},
      {"teal", "Teal", "#2DD4BF", "#5EEAD4", "#0D6B64", "#0F766E", "#2DD4BF"},
      {"blue", "Blue", "#4DA3FF", "#8CC8FF", "#1A66D6", "#1457BF", "#4DA3FF"},
      {"purple", "Purple", "#A78BFA", "#C4B5FD", "#6544D8", "#7353E5", "#A78BFA"},
      {"pink", "Pink", "#F472B6", "#F9A8D4", "#B82D6E", "#CC347C", "#F472B6"},
  };
  return styles;
}

const AccentStyle& accentStyleFor(const QString& id) {
  const auto& styles = accentStyles();
  for (const auto& style : styles) {
    if (id == QLatin1String(style.id)) return style;
  }
  return styles.first();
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
    player_->setBassBoost(cfg.value(QStringLiteral("bassBoost")).toDouble(0.0));
    player_->setPunchEnabled(cfg.value(QStringLiteral("punchEnabled")).toBool(false));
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
    if (cfg.contains(QStringLiteral("accentPreset"))) {
      const QString preset = cfg.value(QStringLiteral("accentPreset")).toString();
      for (const auto& style : accentStyles()) {
        if (preset == QLatin1String(style.id)) {
          accentPreset_ = preset;
          break;
        }
      }
    }
  }

  // Recently played survives a restart; it is the same store the settings use.
  if (const auto historyStr = cache_->get(QStringLiteral("history:list"))) {
    for (const auto& entry : QJsonDocument::fromJson(historyStr->toUtf8()).array()) {
      history_.push_back(entry.toObject().toVariantMap());
    }
  }

  // Likes and dislikes are kept locally too, so the Liked page works before
  // (and without) an Apple Music round trip.
  if (const auto ratingsStr = cache_->get(QStringLiteral("ratings:list"))) {
    for (const auto& entry : QJsonDocument::fromJson(ratingsStr->toUtf8()).array()) {
      ratingEntries_.push_back(entry.toObject().toVariantMap());
    }
  }
  rebuildRatings();

  connect(tokens_, &TokenStore::credentialsChanged, this, [this]() {
    sessionRecoveryInFlight_ = false;

    // Drop late responses and scoped cache entries from the previous account.
    const QString userToken = tokens_->musicUserToken();
    const bool accountChanged = userToken != lastUserToken_;
    if (accountChanged) {
      lastUserToken_ = userToken;
      api_->setSessionEpoch(++sessionEpoch_);
      // A manual token paste / account switch must not keep the old library.
      // signOut() already cleared synchronously before emptying the token.
      if (!userToken.isEmpty()) clearAccountState();
    }

    player_->setCredentials(tokens_->developerToken(), tokens_->musicUserToken());
    emit authChanged();
    // A rotated developer token only refreshes player credentials. Reloading
    // the library here repeated every request on each stale-JWT launch; do it
    // only when the library never loaded or its first load failed.
    if (accountChanged ||
        (tokens_->isSignedIn() &&
         (libraryError_ || (!libraryLoaded_ && libraryPendingKeys_.isEmpty())))) {
      refreshAll();
    }
  });
  connect(tokens_, &TokenStore::loginFailed, this, [this](const QString& err) {
    sessionRecoveryInFlight_ = false;
    showStatus(err);
  });

  connect(api_, &AppleMusicClient::stationsLoaded, this,
          [this](const QVector<StationItem>& stations) {
            stationsLoading_ = false;
            stationsError_ = false;
            // Entdecken is a sender shelf, not a second mix shelf. Keep the
            // recommendation feed's playlist mixes out of this list.
            QVariantList visibleStations;
            for (const auto& s : stations) {
              if (!s.isPlaylist) visibleStations.push_back(stationToMap(s));
            }
            stations_ = std::move(visibleStations);
            emit stationsChanged();
          });

  connect(api_, &AppleMusicClient::stationsLoadFailed, this, [this]() {
    stationsLoading_ = false;
    stationsError_ = true;
    emit stationsChanged();
  });

  connect(api_, &AppleMusicClient::discoverCategoriesLoaded, this,
          [this](const QVector<GenreItem>& categories) {
            categoriesLoading_ = false;
            categoriesError_ = false;
            categories_ = toVariantList(categories, [](const auto& c) {
              return QVariantMap{
                  {QStringLiteral("id"), c.id},
                  {QStringLiteral("name"), c.name},
              };
            });
            emit categoriesChanged();
          });

  connect(api_, &AppleMusicClient::discoverCategoriesFailed, this, [this]() {
    categoriesLoading_ = false;
    if (categories_.isEmpty()) categoriesError_ = true;
    emit categoriesChanged();
  });

  connect(api_, &AppleMusicClient::categoryPlaylistsLoaded, this,
          [this](const QString& categoryId, const QVector<CollectionItem>& playlists) {
            if (categoryId != activeCategory_.value(QStringLiteral("id")).toString()) return;
            categoryLoading_ = false;
            categoryError_ = false;
            categoryPlaylists_ =
                toVariantList(playlists, [](const auto& p) { return collectionToMap(p); });
            emit categoryChanged();
          });

  connect(api_, &AppleMusicClient::categoryPlaylistsFailed, this,
          [this](const QString& categoryId) {
            if (categoryId != activeCategory_.value(QStringLiteral("id")).toString()) return;
            categoryLoading_ = false;
            if (categoryPlaylists_.isEmpty()) categoryError_ = true;
            emit categoryChanged();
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
              showStatus(QStringLiteral("This station currently has no tracks."));
            } else if (added > 0) {
              startQueueIndex(std::max(0, queueIndex_ + 1));
            } else {
              // Nothing playable in the slice: say so instead of stopping mute.
              showStatus(QStringLiteral("This station currently has no more tracks."));
            }
          });

  connect(api_, &AppleMusicClient::stationTracksFailed, this, [this](const QString& stationId) {
    if (stationId != activeStationId_) return;
    stationFetching_ = false;
    stationWaitForTracks_ = false;
    if (queue_.isEmpty()) {
      endStation();
      showStatus(QStringLiteral("Failed to load station."));
    } else {
      showStatus(QStringLiteral("This station currently has no more tracks."));
    }
  });

  connect(api_, &AppleMusicClient::libraryRecentlyAddedLoaded, this,
          [this](const QVector<CollectionItem>& items) {
            if (!tokens_->isSignedIn()) return;
            recentLibrary_ = toVariantList(items, [](const auto& c) { return collectionToMap(c); });
            // Finish the batch only after the list it checks is populated.
            noteLibraryResponse(QStringLiteral("recent"));
            // The recent shelf is the first thing the library page paints.
            // Do not keep its skeleton up while the three background lists
            // are still in flight.
            if (!recentLibrary_.isEmpty()) libraryLoading_ = false;
            emit libraryChanged();
          });

  connect(api_, &AppleMusicClient::libraryAlbumsLoaded, this,
          [this](const QVector<CollectionItem>& albums) {
            if (!tokens_->isSignedIn()) return;
            libraryAlbums_ = toVariantList(albums, [](const auto& c) { return collectionToMap(c); });
            noteLibraryResponse(QStringLiteral("albums"));
            emit libraryChanged();
          });

  connect(api_, &AppleMusicClient::librarySongsLoaded, this,
          [this](const QVector<TrackItem>& songs) {
            if (!tokens_->isSignedIn()) return;
            songsLoading_ = false;
            songsError_ = false;
            songsLoaded_ = true;
            librarySongs_ = toVariantList(songs, [](const auto& t) { return trackToMap(t); });
            noteLibraryResponse(QStringLiteral("songs"));
            mergeLocalSearchHits();
            emit libraryChanged();
          });

  connect(api_, &AppleMusicClient::libraryPlaylistsLoaded, this,
          [this](const QVector<CollectionItem>& playlists) {
            if (!tokens_->isSignedIn()) return;
            libraryPlaylists_ =
                toVariantList(playlists, [](const auto& c) { return collectionToMap(c); });
            noteLibraryResponse(QStringLiteral("playlists"));
            emit libraryChanged();
          });

  connect(api_, &AppleMusicClient::libraryRequestFailed, this, [this](const QString& key) {
    if (!tokens_->isSignedIn()) return;
    // A cache hit already answered this key and cleared songsLoading_; a
    // later network failure must not turn a working offline library into an
    // error page.
    if (key == QStringLiteral("songs") && songsLoading_) {
      songsLoading_ = false;
      songsError_ = true;
    }
    noteLibraryResponse(key, false);
  });

  connect(api_, &AppleMusicClient::collectionDetailLoaded, this,
          [this](const CollectionItem& col) {
            const QVariantMap resolved = collectionToMap(col);
            const QString requestedId =
                activeCollection_.value(QStringLiteral("id")).toString();
            // A slow earlier request must not replace the album opened later,
            // and nothing may repopulate the page after sign-out cleared it.
            if (!requestedId.isEmpty() && requestedId == col.id) {
              ++collectionLoadEpoch_;
              activeCollection_ = resolved;
              emit activeCollectionChanged();
            }
            if (!pendingPlayCollectionId_.isEmpty() && pendingPlayCollectionId_ == col.id) {
              const bool shuffle = pendingPlayCollectionShuffle_;
              cancelPendingCollectionPlay();
              if (resolved.value(QStringLiteral("tracks")).toList().isEmpty()) {
                showStatus(QStringLiteral("No playable tracks in that collection."));
                return;
              }
              playCollection(resolved, shuffle);
            }
          });

  connect(api_, &AppleMusicClient::collectionDetailFailed, this, [this](const QString& id) {
    if (!pendingPlayCollectionId_.isEmpty() && pendingPlayCollectionId_ == id) {
      cancelPendingCollectionPlay();
      showStatus(QStringLiteral("Could not load that collection."));
    }
    if (activeCollection_.value(QStringLiteral("id")).toString() != id) return;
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
            searchArtists_ =
                toVariantList(res.artists, [](const auto& a) { return artistToMap(a); });
            mergeLocalSearchHits();
          });

  connect(api_, &AppleMusicClient::artistLoaded, this,
          [this](const QString& name, const ArtistProfile& profile) {
            // A slow answer for a band the user already left must not replace
            // the page that is open now.
            if (artistProfile_.value(QStringLiteral("name")).toString() != name) return;
            QVariantMap page = artistProfile_;
            page[QStringLiteral("found")] = profile.found;
            page[QStringLiteral("loading")] = false;
            page[QStringLiteral("error")] = false;
            if (!profile.bio.isEmpty()) page[QStringLiteral("bio")] = profile.bio;
            if (!profile.genre.isEmpty()) page[QStringLiteral("genre")] = profile.genre;
            if (!profile.origin.isEmpty()) page[QStringLiteral("origin")] = profile.origin;
            if (!profile.artworkUrl.isEmpty()) {
              page[QStringLiteral("artworkUrl")] = profile.artworkUrl;
              page[QStringLiteral("bgColor")] = profile.bgColorHex;
            }
            if (!profile.albums.isEmpty()) {
              page[QStringLiteral("albums")] =
                  toVariantList(profile.albums, [](const auto& c) { return collectionToMap(c); });
            }
            // The page's playable list. Prefer the catalog search hits; when
            // the search matched no song, the chart still gives something to
            // play instead of leaving the library seed in place.
            const QVector<TrackItem>& playable =
                profile.songs.isEmpty() ? profile.topSongs : profile.songs;
            if (!playable.isEmpty()) {
              page[QStringLiteral("songs")] =
                  toVariantList(playable, [](const auto& t) { return trackToMap(t); });
            }
            if (!profile.topSongs.isEmpty()) {
              page[QStringLiteral("topSongs")] =
                  toVariantList(profile.topSongs, [](const auto& t) { return trackToMap(t); });
            }
            artistProfile_ = page;
            emit artistProfileChanged();
          });

  connect(api_, &AppleMusicClient::artistFailed, this, [this](const QString& name) {
    if (artistProfile_.value(QStringLiteral("name")).toString() != name) return;
    artistProfile_[QStringLiteral("loading")] = false;
    artistProfile_[QStringLiteral("error")] =
        artistProfile_.value(QStringLiteral("songs")).toList().isEmpty() &&
        artistProfile_.value(QStringLiteral("albums")).toList().isEmpty();
    emit artistProfileChanged();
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
      showStatus(QStringLiteral("Refreshing Apple session…"));
      tokens_->refreshDeveloperTokenAsync(true);
      return;
    }

    if (tokens_->isSignedIn()) {
      signOut();
    }
    showStatus(QStringLiteral("Apple session expired, please sign in again."));
  });
  connect(api_, &AppleMusicClient::requestFailed, this, &AppController::showStatus);
  connect(discord_, &DiscordRpc::statusChanged, this, &AppController::discordConfigChanged);

  connect(player_, &AudioPlayer::stateChanged, this, [this](AudioPlayer::PlaybackState state) {
    emit playbackStateChanged();
    mpris_->notifyPlaybackStateChanged();
    syncDiscord();
    if (state == AudioPlayer::PlaybackState::Playing) {
      const QString startedId = currentTrack_.value(QStringLiteral("id")).toString();
      const quint64 startedGeneration = playGeneration_;
      // Wait for the first buffer to settle before spending a second network
      // worker on the following track. The fixed fallback in startQueueIndex
      // covers a slow start; whichever runs first wins the prefetch slot.
      QTimer::singleShot(150, this, [this, startedId, startedGeneration]() {
        if (startedGeneration != playGeneration_) return;
        if (currentTrack_.value(QStringLiteral("id")).toString() != startedId) return;
        if (player_->state() != AudioPlayer::PlaybackState::Playing) return;
        prefetchNextTrack();
      });
    }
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
  connect(player_, &AudioPlayer::soundFxAvailabilityChanged, this,
          [this](bool) { emit audioFxChanged(); });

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
  cfg[QStringLiteral("bassBoost")] = player_->bassBoost();
  cfg[QStringLiteral("punchEnabled")] = player_->punchEnabled();
  cfg[QStringLiteral("discordEnabled")] = discord_->isEnabled();
  const QString customDiscordId = discord_->clientId();
  cfg[QStringLiteral("discordClientId")] =
      (customDiscordId == QLatin1String(DiscordRpc::kDefaultClientId))
          ? QString()
          : customDiscordId;
  cfg[QStringLiteral("vinylEnabled")] = vinylEnabled_;
  cfg[QStringLiteral("vinylDiscSize")] = vinylSize_;
  cfg[QStringLiteral("accentPreset")] = accentPreset_;
  cfg[QStringLiteral("licenseVariant")] = player_->licenseVariantHint();
  cache_->put(QStringLiteral("settings:app"),
              QString::fromUtf8(QJsonDocument(cfg).toJson(QJsonDocument::Compact)));
  delete cache_;
  cache_ = nullptr;

  // AudioPlayer is a QObject child. Do not let QObject delete it at process
  // exit: its destructor would run CDM/GStreamer shutdown while detached audio
  // threads may still use those handles (the close path that froze KWin). The
  // process is exiting, so the OS reclaims it.
  if (player_) {
    player_->prepareForExit();
    player_->setParent(nullptr);
    player_ = nullptr;
  }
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
double AppController::bassBoost() const { return player_->bassBoost(); }
bool AppController::punchEnabled() const { return player_->punchEnabled(); }
QString AppController::qualityLabel() const { return player_->qualityLabel(); }
bool AppController::discordEnabled() const { return discord_->isEnabled(); }
QString AppController::discordClientId() const {
  const QString id = discord_->clientId();
  return (id == QLatin1String(DiscordRpc::kDefaultClientId)) ? QString() : id;
}
QString AppController::discordStatus() const { return discord_->statusText(); }

QVariantList AppController::accentPresets() const {
  QVariantList out;
  for (const auto& style : accentStyles()) {
    out.push_back(QVariantMap{
        {QStringLiteral("id"), QString::fromLatin1(style.id)},
        {QStringLiteral("name"), QString::fromLatin1(style.name)},
        {QStringLiteral("accent"), QString::fromLatin1(style.accent)},
    });
  }
  return out;
}

QColor AppController::accent() const {
  return QColor(QString::fromLatin1(accentStyleFor(accentPreset_).accent));
}

QColor AppController::accentText() const {
  return QColor(QString::fromLatin1(accentStyleFor(accentPreset_).accentText));
}

QColor AppController::accentFill() const {
  return QColor(QString::fromLatin1(accentStyleFor(accentPreset_).accentFill));
}

QColor AppController::accentFillHover() const {
  return QColor(QString::fromLatin1(accentStyleFor(accentPreset_).accentFillHover));
}

QColor AppController::focusRing() const {
  return QColor(QString::fromLatin1(accentStyleFor(accentPreset_).focusRing));
}

void AppController::setVolume(double v) {
  player_->setVolume(v);
  emit volumeChanged();
}

void AppController::setBassBoost(double v) {
  const double clamped = std::clamp(v, 0.0, 1.0);
  if (player_->bassBoost() == clamped) return;
  player_->setBassBoost(clamped);
  emit audioFxChanged();
}

void AppController::setPunchEnabled(bool enabled) {
  if (player_->punchEnabled() == enabled) return;
  player_->setPunchEnabled(enabled);
  emit audioFxChanged();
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
  const QString trimmed = id.trimmed();
  discord_->setClientId(trimmed.isEmpty() ? QString::fromLatin1(DiscordRpc::kDefaultClientId)
                                          : trimmed);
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

void AppController::setAccentPreset(const QString& preset) {
  QString canonical;
  for (const auto& style : accentStyles()) {
    if (preset == QLatin1String(style.id)) {
      canonical = QString::fromLatin1(style.id);
      break;
    }
  }
  if (canonical.isEmpty() || canonical == accentPreset_) return;
  accentPreset_ = canonical;
  emit accentChanged();
}

void AppController::bootstrap() {
  if (tokens_->developerToken().isEmpty()) {
    tokens_->refreshDeveloperTokenAsync();
    return;
  }

  player_->setCredentials(tokens_->developerToken(), tokens_->musicUserToken());
  emit authChanged();
  loadLibrary(/*force=*/false);

  // A cached JWT that is still valid skips Apple's multi-megabyte web bundle
  // download entirely. Only an actual token rotation triggers one more reload.
  tokens_->refreshDeveloperTokenAsync();
}

void AppController::loginWithApple() {
  sessionRecoveryAttempted_ = false;
  showStatus(QStringLiteral("Sign-in window opened…"));
  tokens_->launchInteractiveLogin();
}

void AppController::setManualUserToken(const QString& token) {
  const QString cleaned = token.trimmed();
  if (cleaned.isEmpty()) {
    showStatus(QStringLiteral("No token entered."));
    return;
  }
  if (cleaned.size() < 32) {
    showStatus(QStringLiteral("That token looks too short."));
    return;
  }
  sessionRecoveryAttempted_ = false;
  tokens_->setMusicUserToken(cleaned);
  showStatus(QStringLiteral("Token saved, loading library."));
}

void AppController::clearAccountState() {
  player_->stop();
  // Listening history belongs to the account that produced it.
  if (!history_.isEmpty()) {
    history_.clear();
    saveHistory();
    emit historyChanged();
  }

  songsLoaded_ = false;
  songsLoading_ = false;
  songsError_ = false;
  ++songsLoadEpoch_;
  // Keep songsRequested_: the songs page stays mounted across an account
  // switch, so the next sign-in should refill the list it is already showing.
  libraryLoading_ = false;
  libraryError_ = false;
  libraryFailedCount_ = 0;
  libraryLoaded_ = false;
  libraryPendingKeys_.clear();
  ++libraryLoadEpoch_;
  sessionRecoveryAttempted_ = false;
  sessionRecoveryInFlight_ = false;
  recentLibrary_.clear();
  libraryAlbums_.clear();
  librarySongs_.clear();
  libraryPlaylists_.clear();
  stations_.clear();
  stationsLoading_ = false;
  stationsError_ = false;
  ++stationsLoadEpoch_;
  emit stationsChanged();
  endStation();
  emit libraryChanged();

  searchQuery_.clear();
  searchLoading_ = false;
  searchError_ = false;
  ++searchLoadEpoch_;
  searchTracks_.clear();
  searchAlbums_.clear();
  searchPlaylists_.clear();
  searchArtists_.clear();
  emit searchChanged();

  activeCollection_.clear();
  ++collectionLoadEpoch_;
  cancelPendingCollectionPlay();
  emit activeCollectionChanged();

  queue_.clear();
  queueIndex_ = -1;
  emit queueChanged();
  clearPlaybackState();
}

void AppController::signOut() {
  clearAccountState();
  tokens_->clearUserSession();
  showStatus(QStringLiteral("Signed out."));
}

void AppController::refreshAll() { loadLibrary(/*force=*/true); }

void AppController::loadLibrary(bool force) {
  if (tokens_->developerToken().isEmpty()) return;
  if (!tokens_->isSignedIn()) return;

  libraryLoading_ = true;
  libraryError_ = false;
  libraryFailedCount_ = 0;
  libraryLoaded_ = false;
  libraryPendingKeys_ = {QStringLiteral("recent"), QStringLiteral("albums"),
                         QStringLiteral("playlists")};
  if (songsRequested_) {
    libraryPendingKeys_.insert(QStringLiteral("songs"));
    songsLoading_ = true;
    songsError_ = false;
    ++songsLoadEpoch_;
  }
  const quint64 loadEpoch = ++libraryLoadEpoch_;
  emit libraryChanged();

  // The API emits no failure signal for library requests; one deadline ends
  // both the global skeleton and the songs-page skeleton on a dead session
  // or rate limit, without waiting for every request.
  QTimer::singleShot(12000, this, [this, loadEpoch]() {
    if (loadEpoch != libraryLoadEpoch_) return;
    if (!libraryLoading_ && !songsLoading_) return;
    // A songs request started from the page itself has its own deadline; this
    // batch timeout must not fail it just because the library took long.
    const bool songsInBatch = libraryPendingKeys_.contains(QStringLiteral("songs"));
    if (libraryLoading_) {
      libraryLoading_ = false;
      // Keep the pending keys: a slow multi-page library fetch that arrives
      // after this deadline must still be able to clear the error state.
      libraryError_ = true;
    }
    if (songsLoading_ && songsInBatch) {
      songsLoading_ = false;
      songsError_ = true;
      ++songsLoadEpoch_;
    }
    emit libraryChanged();
  });

  api_->fetchStorefront(force);
  // Sender and category requests belong to Discover. Starting them here
  // delayed the visible library and made every launch perform work for a
  // page the user had not opened yet.
  api_->fetchLibraryRecentlyAdded(force);
  api_->fetchLibraryAlbums(force);
  if (songsRequested_) api_->fetchLibrarySongs(force);
  api_->fetchLibraryPlaylists(force);
}

void AppController::ensureSongsLoaded() {
  songsRequested_ = true;
  if (!tokens_->isSignedIn()) {
    songsLoading_ = false;
    return;
  }
  if (songsLoaded_ && !songsError_) return;
  if (songsLoading_) return;

  songsLoading_ = true;
  songsError_ = false;
  const quint64 epoch = ++songsLoadEpoch_;
  emit libraryChanged();

  // The songs page can be opened long after the library deadline above ran.
  // Give its own request the same bounded wait instead of an endless skeleton.
  QTimer::singleShot(12000, this, [this, epoch]() {
    if (epoch != songsLoadEpoch_ || !songsLoading_) return;
    songsLoading_ = false;
    songsError_ = true;
    emit libraryChanged();
  });

  api_->fetchLibrarySongs(/*force=*/false);
}

void AppController::loadDiscover(bool force) {
  if (tokens_->developerToken().isEmpty()) {
    categoriesLoading_ = false;
    if (categories_.isEmpty()) categoriesError_ = true;
    emit categoriesChanged();
    return;
  }
  // Both shelves are already in memory: a revisit paints them without a
  // request, a skeleton flash or a wasted cache read.
  if (!force && !categories_.isEmpty() && !stations_.isEmpty()) return;

  // A click on Entdecken and a token reload can overlap. Reusing the request
  // already in flight avoids a second categories round trip.
  if (categoriesLoading_) {
    if (stations_.isEmpty()) loadStations();
    return;
  }

  categoriesLoading_ = true;
  categoriesError_ = false;
  const quint64 loadEpoch = ++categoriesLoadEpoch_;
  emit categoriesChanged();

  // The category request has no failure signal for a dead token; never leave
  // an endless skeleton.
  QTimer::singleShot(12000, this, [this, loadEpoch]() {
    if (loadEpoch != categoriesLoadEpoch_ || !categoriesLoading_) return;
    categoriesLoading_ = false;
    categoriesError_ = true;
    emit categoriesChanged();
  });

  api_->fetchDiscoverCategories(force);
  // Revisiting Discover reuses the stations already in memory instead of
  // paying two recommendation round trips on every visit.
  if (force || stations_.isEmpty()) loadStations();
}

void AppController::loadStations() {
  if (!tokens_->isSignedIn()) {
    stationsLoading_ = false;
    stationsError_ = false;
    if (!stations_.isEmpty()) {
      stations_.clear();
      emit stationsChanged();
    }
    return;
  }
  if (stationsLoading_) return;

  stationsLoading_ = true;
  stationsError_ = false;
  const quint64 loadEpoch = ++stationsLoadEpoch_;
  emit stationsChanged();

  QTimer::singleShot(12000, this, [this, loadEpoch]() {
    if (loadEpoch != stationsLoadEpoch_ || !stationsLoading_) return;
    stationsLoading_ = false;
    stationsError_ = true;
    emit stationsChanged();
  });

  api_->fetchStations();
}

void AppController::openCategory(const QVariantMap& category) {
  const QString id = category.value(QStringLiteral("id")).toString();
  if (id.isEmpty()) return;

  activeCategory_ = QVariantMap{
      {QStringLiteral("id"), id},
      {QStringLiteral("name"), category.value(QStringLiteral("name")).toString()},
  };
  categoryPlaylists_.clear();
  categoryLoading_ = true;
  categoryError_ = false;
  const quint64 loadEpoch = ++categoryLoadEpoch_;
  emit categoryChanged();

  QTimer::singleShot(12000, this, [this, id, loadEpoch]() {
    if (loadEpoch != categoryLoadEpoch_) return;
    if (id != activeCategory_.value(QStringLiteral("id")).toString()) return;
    if (!categoryLoading_) return;
    categoryLoading_ = false;
    categoryError_ = true;
    emit categoryChanged();
  });

  api_->fetchCategoryPlaylists(id, activeCategory_.value(QStringLiteral("name")).toString());
}

void AppController::playStation(const QVariantMap& station) {
  const QString id = station.value(QStringLiteral("id")).toString();
  if (id.isEmpty()) return;

  cancelPendingCollectionPlay();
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
  showStatus(QStringLiteral("Loading station \"%1\"…")
                 .arg(station.value(QStringLiteral("title")).toString()));
  requestStationTracks();
}

void AppController::playRecommendation(const QVariantMap& item) { playStation(item); }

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
  emit stationChanged();
}

void AppController::cancelPendingCollectionPlay() {
  pendingPlayCollectionId_.clear();
  pendingPlayCollectionShuffle_ = false;
  ++playCollectionEpoch_;
}

void AppController::openCollection(const QString& id, bool isPlaylist, bool isLibrary) {
  // An explicit open replaces a pending card-start request.
  cancelPendingCollectionPlay();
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
    activeCollection_[QStringLiteral("loading")] = false;
    activeCollection_[QStringLiteral("error")] = true;
    emit activeCollectionChanged();
  });

  api_->fetchCollectionDetail(id, isPlaylist, isLibrary);
}

QVariantList AppController::localSongHits(const QString& query) const {
  QVariantList hits;
  const QString lower = query.toLower();
  for (const auto& v : librarySongs_) {
    const QVariantMap m = v.toMap();
    if (m.value(QStringLiteral("title")).toString().toLower().contains(lower) ||
        m.value(QStringLiteral("artist")).toString().toLower().contains(lower)) {
      hits.push_back(m);
      if (hits.size() >= 10) break;
    }
  }
  return hits;
}

QVariantList AppController::localArtistHits(const QString& query) const {
  QVariantList hits;
  const QString needle = query.toCaseFolded();
  if (needle.isEmpty()) return hits;

  QSet<QString> seen;
  const auto add = [&](const QString& raw) {
    if (hits.size() >= 6) return;
    const QString name = raw.trimmed();
    if (name.isEmpty()) return;
    const QString key = name.toCaseFolded();
    if (seen.contains(key) || !key.contains(needle)) return;
    seen.insert(key);
    // No artwork on purpose: a library artist has no portrait, and an album
    // cover is not an artist image. The search card shows the person glyph.
    hits.push_back(QVariantMap{
        {QStringLiteral("name"), name},
        {QStringLiteral("artworkUrl"), QString()},
        {QStringLiteral("genre"), QString()},
    });
  };

  for (const auto& value : librarySongs_) {
    add(value.toMap().value(QStringLiteral("artist")).toString());
    if (hits.size() >= 6) break;
  }
  for (const auto& value : libraryAlbums_) {
    add(value.toMap().value(QStringLiteral("subtitle")).toString());
    if (hits.size() >= 6) break;
  }
  return hits;
}

void AppController::mergeLocalSearchHits() {
  if (searchQuery_.isEmpty()) return;
  // A library track and its catalog counterpart have different ids but share
  // catalogId; match on that first so the same song does not appear twice.
  const auto identity = [](const QVariantMap& track) {
    const QString catalogId = track.value(QStringLiteral("catalogId")).toString();
    return catalogId.isEmpty() ? track.value(QStringLiteral("id")).toString() : catalogId;
  };
  QVariantList merged = localSongHits(searchQuery_);
  QSet<QString> seen;
  for (const auto& v : merged) {
    seen.insert(identity(v.toMap()));
  }
  for (const auto& v : searchTracks_) {
    const QString key = identity(v.toMap());
    if (!key.isEmpty() && seen.contains(key)) continue;
    merged.push_back(v);
    if (!key.isEmpty()) seen.insert(key);
  }
  searchTracks_ = std::move(merged);

  // Local artists fill names the catalog did not return. Catalog hits stay
  // first because they carry the artist portrait.
  QSet<QString> artistNames;
  for (const auto& value : searchArtists_) {
    artistNames.insert(
        value.toMap().value(QStringLiteral("name")).toString().toCaseFolded());
  }
  for (const auto& value : localArtistHits(searchQuery_)) {
    const QString name = value.toMap().value(QStringLiteral("name")).toString();
    if (artistNames.contains(name.toCaseFolded())) continue;
    artistNames.insert(name.toCaseFolded());
    searchArtists_.push_back(value);
  }

  emit searchChanged();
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
    searchArtists_.clear();
    emit searchChanged();
    return;
  }

  // Local matches need the library songs. If the songs page was never opened,
  // load it now; a fresh cache fills librarySongs_ synchronously, and a slower
  // response is merged into the visible results when it arrives.
  ensureSongsLoaded();

  // Never leave old albums under a new query while the request is in flight.
  searchTracks_ = localSongHits(searchQuery_);
  searchAlbums_.clear();
  searchPlaylists_.clear();
  searchArtists_ = localArtistHits(searchQuery_);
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

void AppController::noteLibraryResponse(const QString& key, bool ok) {
  // asyncGet can deliver a cached body and then the network body for the same
  // endpoint; count each endpoint only once per refresh. A response that does
  // not belong to the current refresh (for example a song request started
  // after it) must not steal another request's pending slot.
  if (!libraryPendingKeys_.remove(key)) return;
  if (!ok) ++libraryFailedCount_;
  if (libraryPendingKeys_.isEmpty()) {
    libraryLoading_ = false;
    libraryLoaded_ = true;
    // Content that did arrive stays usable. Only report a library-wide error
    // when every list is empty; the songs page has its own retry state.
    const bool anyContent = !recentLibrary_.isEmpty() || !libraryAlbums_.isEmpty() ||
                            !librarySongs_.isEmpty() || !libraryPlaylists_.isEmpty();
    libraryError_ = libraryFailedCount_ > 0 && !anyContent;
  }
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

void AppController::prefetchTrack(const QVariantMap& track) {
  if (track.isEmpty()) return;
  const QString id = track.value(QStringLiteral("id")).toString();
  if (id.isEmpty() || id == currentTrack_.value(QStringLiteral("id")).toString()) return;
  player_->prefetchAppleTrack(
      id,
      track.value(QStringLiteral("catalogId")).toString(),
      track.value(QStringLiteral("isLibrary")).toBool(),
      track.value(QStringLiteral("previewUrl")).toString());
}

void AppController::playCollection(const QVariantMap& collection, bool shuffle) {
  const QVariantList tracks = collection.value(QStringLiteral("tracks")).toList();
  cancelPendingCollectionPlay();
  if (!tracks.isEmpty()) {
    setShuffleMode(shuffle);
    int startIdx = 0;
    if (shuffle && tracks.size() > 1) {
      startIdx = QRandomGenerator::global()->bounded(tracks.size());
    }
    playTrackFromList(tracks, startIdx);
    return;
  }

  // Library cards and search results carry metadata only. Fetch the track list
  // first, then start playback as soon as it arrives.
  const QString id = collection.value(QStringLiteral("id")).toString();
  if (id.isEmpty()) return;
  const bool isPlaylist = collection.value(QStringLiteral("isPlaylist")).toBool();
  const bool isLibrary = collection.value(QStringLiteral("isLibrary")).toBool();
  pendingPlayCollectionId_ = id;
  pendingPlayCollectionShuffle_ = shuffle;
  const quint64 epoch = playCollectionEpoch_;
  showStatus(QStringLiteral("Loading \"%1\"…")
                 .arg(collection.value(QStringLiteral("title")).toString()));
  QTimer::singleShot(12000, this, [this, id, epoch]() {
    if (epoch != playCollectionEpoch_ || pendingPlayCollectionId_ != id) return;
    cancelPendingCollectionPlay();
    showStatus(QStringLiteral("Could not load that collection."));
  });
  api_->fetchCollectionDetail(id, isPlaylist, isLibrary);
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

void AppController::openArtist(const QString& name) {
  const QString clean = name.trimmed();
  if (clean.isEmpty()) return;

  // The library answers instantly, so the page is never empty while the
  // catalog request runs. The catalog answer replaces both lists when it has
  // richer data (bio, full discography).
  const QString wanted = clean.toCaseFolded();
  QVariantList songs;
  QVariantList albums;
  for (const auto& value : librarySongs_) {
    const QVariantMap track = value.toMap();
    if (track.value(QStringLiteral("artist")).toString().trimmed().toCaseFolded() == wanted) {
      songs.push_back(track);
    }
  }
  for (const auto& value : libraryAlbums_) {
    const QVariantMap album = value.toMap();
    if (album.value(QStringLiteral("subtitle")).toString().trimmed().toCaseFolded() == wanted) {
      albums.push_back(album);
    }
  }

  // Never seed the portrait with an album cover: until the catalog returns
  // the artist's own artwork, the page shows its person placeholder.
  artistProfile_ = QVariantMap{
      {QStringLiteral("name"), clean},
      {QStringLiteral("found"), false},
      {QStringLiteral("loading"), true},
      {QStringLiteral("error"), false},
      {QStringLiteral("artworkUrl"), QString()},
      {QStringLiteral("artworkSmallUrl"), QString()},
      {QStringLiteral("bgColor"), QString()},
      {QStringLiteral("bio"), QString()},
      {QStringLiteral("genre"), QString()},
      {QStringLiteral("origin"), QString()},
      {QStringLiteral("songs"), songs},
      {QStringLiteral("topSongs"), QVariantList{}},
      {QStringLiteral("albums"), albums},
  };
  emit artistProfileChanged();

  QTimer::singleShot(12000, this, [this, clean]() {
    if (artistProfile_.value(QStringLiteral("name")).toString() != clean) return;
    if (!artistProfile_.value(QStringLiteral("loading")).toBool()) return;
    artistProfile_[QStringLiteral("loading")] = false;
    artistProfile_[QStringLiteral("error")] =
        artistProfile_.value(QStringLiteral("songs")).toList().isEmpty() &&
        artistProfile_.value(QStringLiteral("albums")).toList().isEmpty();
    emit artistProfileChanged();
  });

  api_->fetchArtist(clean);
}

void AppController::notePlayed(const QVariantMap& track) {
  const QString id = track.value(QStringLiteral("id")).toString();
  if (id.isEmpty()) return;

  QVariantMap entry = track;
  entry[QStringLiteral("playedAt")] = QDateTime::currentSecsSinceEpoch();

  // Newest first, one entry per track, so a short repeat does not flood the
  // list and the last distinct songs stay reachable.
  QVariantList next;
  next.push_back(entry);
  for (const auto& value : history_) {
    const QVariantMap known = value.toMap();
    if (known.value(QStringLiteral("id")).toString() == id) continue;
    next.push_back(known);
    if (next.size() >= 60) break;
  }
  history_ = std::move(next);
  emit historyChanged();
  saveHistory();
}

void AppController::saveHistory() {
  QJsonArray array;
  for (const auto& value : history_) {
    array.append(QJsonObject::fromVariantMap(value.toMap()));
  }
  cache_->put(QStringLiteral("history:list"),
              QString::fromUtf8(QJsonDocument(array).toJson(QJsonDocument::Compact)));
}

void AppController::clearHistory() {
  if (history_.isEmpty()) return;
  history_.clear();
  emit historyChanged();
  saveHistory();
}

// A library item and its catalog twin must share one rating: the catalog id is
// the common identity, the library id only exists in one direction.
static QString ratingIdentity(const QVariantMap& item) {
  const QString catalogId = item.value(QStringLiteral("catalogId")).toString();
  return catalogId.isEmpty() ? item.value(QStringLiteral("id")).toString() : catalogId;
}

void AppController::rateTrack(const QVariantMap& track, int value) {
  applyRating(QStringLiteral("track"), track, value);
}

void AppController::rateAlbum(const QVariantMap& collection, int value) {
  applyRating(QStringLiteral("album"), collection, value);
}

void AppController::applyRating(const QString& kind, const QVariantMap& item, int value) {
  const QString id = ratingIdentity(item);
  if (id.isEmpty()) return;

  const int next = std::clamp(value, -1, 1);
  QVariantList entries;
  entries.reserve(ratingEntries_.size() + 1);
  for (const auto& stored : ratingEntries_) {
    const QVariantMap entry = stored.toMap();
    const bool same = entry.value(QStringLiteral("ratingKind")).toString() == kind &&
                      ratingIdentity(entry) == id;
    if (!same) entries.push_back(entry);
  }
  if (next != 0) {
    QVariantMap entry = item;
    entry[QStringLiteral("ratingKind")] = kind;
    entry[QStringLiteral("value")] = next;
    entry[QStringLiteral("savedAt")] = QDateTime::currentSecsSinceEpoch();
    entries.prepend(entry);
  }
  ratingEntries_ = std::move(entries);
  rebuildRatings();
  saveRatings();

  // Prefer the catalog endpoint whenever the item has a catalog id; the
  // library- endpoint is only the fallback for items that never left the
  // library.
  const bool libraryOnly =
      item.value(QStringLiteral("isLibrary")).toBool() &&
      item.value(QStringLiteral("catalogId")).toString().isEmpty();
  api_->setRating(kind == QLatin1String("track") ? QStringLiteral("songs")
                                                 : QStringLiteral("albums"),
                  id, libraryOnly, next);
}

void AppController::rebuildRatings() {
  QVariantMap ratings;
  QVariantList tracks;
  QVariantList albums;
  for (const auto& stored : ratingEntries_) {
    const QVariantMap entry = stored.toMap();
    const QString kind = entry.value(QStringLiteral("ratingKind")).toString();
    const QString id = ratingIdentity(entry);
    const int value = entry.value(QStringLiteral("value")).toInt();
    if (kind.isEmpty() || id.isEmpty() || value == 0) continue;
    ratings[kind + QLatin1Char(':') + id] = value;
    if (value != 1) continue;
    if (kind == QLatin1String("track")) {
      tracks.push_back(entry);
    } else {
      albums.push_back(entry);
    }
  }
  ratings_ = std::move(ratings);
  likedTracks_ = std::move(tracks);
  likedAlbums_ = std::move(albums);
  emit ratingsChanged();
}

void AppController::saveRatings() {
  QJsonArray array;
  for (const auto& stored : ratingEntries_) {
    array.append(QJsonObject::fromVariantMap(stored.toMap()));
  }
  cache_->put(QStringLiteral("ratings:list"),
              QString::fromUtf8(QJsonDocument(array).toJson(QJsonDocument::Compact)));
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
  cancelPendingCollectionPlay();
  const quint64 playGeneration = ++playGeneration_;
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
  // Warm the next title as soon as the current one is audible, but keep a
  // fallback deadline for slow starts and rapid skips. The generation guard
  // makes sure a stale timer cannot warm a queue position the user left.
  QTimer::singleShot(1200, this, [this, playGeneration]() {
    if (playGeneration != playGeneration_) return;
    prefetchNextTrack();
  });
  // While the last buffered song plays, fetch the next slice of the station.
  if (stationMode_ && queueIndex_ + 1 >= queue_.size()) requestStationTracks();
  api_->fetchLyrics(catId);
  notePlayed(currentTrack_);
  mpris_->notifyTrackChanged();
  syncDiscord();
}

void AppController::prefetchNextTrack() {
  if (shuffleMode_ || queueIndex_ < 0 || queueIndex_ + 1 >= queue_.size()) return;
  const QVariantMap next = queue_.at(queueIndex_ + 1).toMap();
  const QString id = next.value(QStringLiteral("id")).toString();
  if (id.isEmpty()) return;
  player_->prefetchAppleTrack(
      id,
      next.value(QStringLiteral("catalogId")).toString(),
      next.value(QStringLiteral("isLibrary")).toBool(),
      next.value(QStringLiteral("previewUrl")).toString());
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

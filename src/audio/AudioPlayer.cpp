#include "AudioPlayer.h"

#include <future>

#include <QByteArray>
#include <QDir>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMetaObject>
#include <QStandardPaths>
#include <QTimer>
#include <QStringList>
#include <QUrl>

#include <gst/app/gstappsrc.h>
#include <gst/gst.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <cstdio>

#include "WidevineLicense.h"

#include "../core/HttpClient.h"
#include "HlsPlaylist.h"
#include "Mp4Decryptor.h"
#include "PeakLimiterElement.h"
#include "SoundFx.h"
#include "WidevineCdmHost.h"

namespace orchard {

struct AudioPlayer::TrackSession {
  std::string cdmSessionId;
  HlsMediaPlaylist playlist;
  Mp4InitInfo initInfo;
  std::vector<double> segmentStartSec;
  std::vector<std::vector<DecryptedAudioFrame>> decodedSegments;
  std::mutex segMutex;
  // Exact license request that succeeded. A long pause can expire the CDM
  // keys; keeping this lets the worker renew the licence and continue the
  // current track instead of stopping with "no key" and forcing a restart.
  bool needsLicense = false;
  QString licenseUrl;
  std::vector<uint8_t> licensePssh;
  LicenseAttempt licenseAttempt;
};

struct AudioPlayer::PreparedTrack {
  QString songId;
  QString catalogId;
  bool isLibrary = false;
  QString fallbackPreviewUrl;
  QString licenseUrl;
  QString quality;
  qint64 totalMs = 0;
  std::shared_ptr<TrackSession> session;
};

struct AudioPlayer::GstHandles {
  GstElement* pipeline = nullptr;
  GstElement* appsrc = nullptr;
  GstElement* volume = nullptr;
  GstElement* equalizer = nullptr;
  GstElement* punch = nullptr;
  bool isUriMode = false;
};

namespace {

/// gst_init walks and loads the plugin registry. On a cold page cache that
/// takes several hundred milliseconds, so it must never run before the window
/// is visible. call_once also lets a playback worker wait for the same init
/// without racing a second registry load.
std::once_flag gstInitOnce;

void ensureGstInit() {
  std::call_once(gstInitOnce, [] { gst_init(nullptr, nullptr); });
}

bool detectSoundFxPlugins() {
  GstElement* eq = gst_element_factory_make("equalizer-10bands", nullptr);
  GstElement* punch = gst_element_factory_make("audiodynamic", nullptr);
  GstElement* caps = gst_element_factory_make("capsfilter", nullptr);
  if (eq) gst_object_unref(eq);
  if (punch) gst_object_unref(punch);
  if (caps) gst_object_unref(caps);
  return eq && punch && caps;
}

void traceStream(const QString& msg);
/// Per-worker epoch so the gated stream trace shows how long each startup phase
/// actually took. This is diagnostic only; it does not affect playback.
thread_local std::chrono::steady_clock::time_point traceEpoch{};
void beginTraceEpoch() { traceEpoch = std::chrono::steady_clock::now(); }

/// Counts every buffer that reaches the audio sink and, for the first few,
/// whether the decoded PCM is digital silence. The probe only looks at the
/// first ~4 s so it costs nothing for the rest of the track.
GstPadProbeReturn inspectSinkBuffer(GstPad* pad, GstPadProbeInfo* info, gpointer user) {
  auto* stats = static_cast<AudioPlayer::DecodeStats*>(user);
  if (!stats) return GST_PAD_PROBE_OK;
  const uint64_t bufferIndex = stats->buffers.fetch_add(1, std::memory_order_relaxed);
  if (bufferIndex < 3) {
    const GstBuffer* firstBuf = GST_PAD_PROBE_INFO_BUFFER(info);
    traceStream(QStringLiteral("decoded buffer #%1 pts=%2 dur=%3 bytes=%4")
                    .arg(bufferIndex)
                    .arg(firstBuf ? static_cast<qulonglong>(GST_BUFFER_PTS(firstBuf)) : 0)
                    .arg(firstBuf ? static_cast<qulonglong>(GST_BUFFER_DURATION(firstBuf)) : 0)
                    .arg(firstBuf ? static_cast<qulonglong>(gst_buffer_get_size(const_cast<GstBuffer*>(firstBuf))) : 0));
  }
  // Time budget, not a buffer count: decoder buffers vary in size, and the
  // silence branch needs 8 s of inspected PCM to be reachable at all.
  if (stats->inspectedNs.load(std::memory_order_relaxed) >= 12000000000ULL) {
    return GST_PAD_PROBE_OK;
  }

  GstBuffer* buf = GST_PAD_PROBE_INFO_BUFFER(info);
  if (!buf) return GST_PAD_PROBE_OK;
  GstCaps* caps = gst_pad_get_current_caps(pad);
  if (!caps) return GST_PAD_PROBE_OK;
  const GstStructure* s = gst_caps_get_structure(caps, 0);
  const char* format = s ? gst_structure_get_string(s, "format") : nullptr;
  gint rate = 0;
  gint channels = 0;
  if (s) {
    gst_structure_get_int(s, "rate", &rate);
    gst_structure_get_int(s, "channels", &channels);
  }

  bool known = false;
  bool silent = true;
  int bytesPerSample = 0;
  GstMapInfo map;
  if (format && gst_buffer_map(buf, &map, GST_MAP_READ)) {
    if (g_str_equal(format, "S16LE")) {
      known = true;
      bytesPerSample = 2;
      const auto* samples = reinterpret_cast<const int16_t*>(map.data);
      const size_t n = std::min<size_t>(map.size / sizeof(int16_t), 8192);
      for (size_t i = 0; i < n; ++i) {
        if (samples[i] != 0) { silent = false; break; }
      }
    } else if (g_str_equal(format, "S32LE")) {
      known = true;
      bytesPerSample = 4;
      const auto* samples = reinterpret_cast<const int32_t*>(map.data);
      const size_t n = std::min<size_t>(map.size / sizeof(int32_t), 8192);
      for (size_t i = 0; i < n; ++i) {
        if (samples[i] != 0) { silent = false; break; }
      }
    } else if (g_str_equal(format, "F32LE")) {
      known = true;
      bytesPerSample = 4;
      const auto* samples = reinterpret_cast<const float*>(map.data);
      const size_t n = std::min<size_t>(map.size / sizeof(float), 8192);
      for (size_t i = 0; i < n; ++i) {
        if (samples[i] != 0.0f) { silent = false; break; }
      }
    }
    uint64_t ns = 0;
    if (GST_BUFFER_DURATION_IS_VALID(buf)) {
      ns = GST_BUFFER_DURATION(buf);
    } else if (known && rate > 0 && channels > 0 && bytesPerSample > 0) {
      ns = static_cast<uint64_t>(map.size) * 1000000000ULL /
           (static_cast<uint64_t>(rate) * static_cast<uint64_t>(channels) *
            static_cast<uint64_t>(bytesPerSample));
    }
    gst_buffer_unmap(buf, &map);
    gst_caps_unref(caps);
    if (known) {
      stats->inspectedNs.fetch_add(ns, std::memory_order_relaxed);
      if (silent) stats->silentNs.fetch_add(ns, std::memory_order_relaxed);
    }
    return GST_PAD_PROBE_OK;
  }
  gst_caps_unref(caps);
  return GST_PAD_PROBE_OK;
}

GstElement* createPreferredAudioSink() {
  GstElement* sink = gst_element_factory_make("pipewiresink", "orchard-sink");
  if (sink) {
    g_object_set(sink, "client-name", "Orchard", nullptr);
    return sink;
  }
  return gst_element_factory_make("autoaudiosink", "orchard-sink");
}

/// Names the bitrate that was actually selected instead of always claiming 256.
QString qualityLabelForBandwidth(int bitsPerSecond) {
  if (bitsPerSecond >= 200000) return QStringLiteral("AAC 256");
  if (bitsPerSecond >= 100000) return QStringLiteral("AAC 128");
  if (bitsPerSecond >= 48000) return QStringLiteral("AAC 64");
  return QStringLiteral("AAC");
}

bool streamTraceEnabled() {
  static const bool enabled = qEnvironmentVariableIntValue("ORCHARD_DEBUG_STREAM") > 0;
  return enabled;
}

/// A failed segment fetch is usually a short network drop, not a dead URL.
/// Four attempts with a growing pause bridge a Wi-Fi reconnect while the
/// appsrc buffer keeps playing; a 4xx (an expired or refused URL) is final.
bool transientFetchFailure(const HttpResponse& resp) {
  if (!resp.error.empty()) return true;
  if (resp.statusCode == 408 || resp.statusCode == 425 || resp.statusCode == 429) return true;
  return resp.statusCode >= 500;
}

bool linkChain(const std::vector<GstElement*>& chain) {
  for (size_t i = 1; i < chain.size(); ++i) {
    if (!gst_element_link(chain[i - 1], chain[i])) return false;
  }
  return true;
}

/// Apple returns the same song as FairPlay (cbcp/ibhp), CENC (ctrp) and older
/// flavours. Only CENC can be opened by the bundled Widevine path, so probe it
/// before fetching the FairPlay manifests. This removes one CDN round trip
/// from every cold playback start without trusting asset order.
int hlsAssetPreference(const QString& flavor, const QString& url) {
  return HlsPlaylist::assetPreference(flavor.toStdString(), url.toStdString());
}

/// The chain is EQ -> volume -> punch -> final safety limiter. The limiter is a
/// built-in element outside the optional Sound-FX plugins, so plain playback
/// is protected from hot masters and lossy-codec peaks too.
void applySoundFx(GstElement* equalizer,
                  GstElement* punch,
                  GstElement* volume,
                  double bassAmount,
                  bool punchEnabled,
                  double volume01) {
  const double bass = std::clamp(bassAmount, 0.0, 1.0);
  if (equalizer) {
    g_object_set(equalizer,
                 "band0", bassBandGainDb(0, bass),
                 "band1", bassBandGainDb(1, bass),
                 "band2", bassBandGainDb(2, bass),
                 "band3", bassBandGainDb(3, bass),
                 "band4", bassBandGainDb(4, bass),
                 "band5", bassBandGainDb(5, bass),
                 "band6", bassBandGainDb(6, bass),
                 "band7", bassBandGainDb(7, bass),
                 "band8", bassBandGainDb(8, bass),
                 "band9", bassBandGainDb(9, bass),
                 nullptr);
  }
  if (punch) {
    if (punchEnabled) {
      // Soft-knee compression (ratio < 1) for denser drums without expanding
      // peaks. The make-up gain lives in the preceding volume stage.
      g_object_set(punch, "mode", 0, "characteristics", 1, "threshold", kPunchThreshold,
                   "ratio", kPunchRatio, nullptr);
    } else {
      // At threshold 1 and ratio 1 audiodynamic is an exact bypass.
      g_object_set(punch, "mode", 0, "characteristics", 1, "threshold", 1.0, "ratio", 1.0,
                   nullptr);
    }
  }
  if (volume) {
    // Only compensate for effects that are actually in the chain: missing
    // plugins must not silently attenuate or boost the plain signal.
    const double activeBass = equalizer ? bass : 0.0;
    const bool activePunch = punchEnabled && punch != nullptr;
    g_object_set(volume, "volume", soundFxVolume(volume01, activeBass, activePunch), nullptr);
  }
}

void traceStream(const QString& msg) {
  if (!streamTraceEnabled()) return;
  // qInfo() is dropped by some Qt builds; the stream trace is the only
  // diagnostic users can collect for a silent sink, so write it directly.
  const auto now = std::chrono::steady_clock::now();
  const auto since = traceEpoch == std::chrono::steady_clock::time_point{}
                         ? std::chrono::milliseconds(0)
                         : std::chrono::duration_cast<std::chrono::milliseconds>(now - traceEpoch);
  std::fprintf(stderr, "[stream] +%lldms %s\n", static_cast<long long>(since.count()),
               msg.toUtf8().constData());
}

struct WidevineKey {
  std::vector<uint8_t> pssh;
  std::string uri;
  const char* source = "none";
};

/// Prefers the playlist's Widevine key (the web player builds both the license
/// challenge and the request's `uri` from it), then the init segment's `pssh`,
/// then an untyped CENC key, then a PSSH rebuilt from the `tenc` KID. `uri` is
/// only filled when the PSSH came from the same playlist key, so the two never
/// describe different assets. A fabricated PSSH is only a guess; Apple refuses
/// a license for an asset it did not name, so it stays the last resort.
WidevineKey resolveWidevineKey(const Mp4InitInfo& init, const std::vector<HlsKeyInfo>& keys,
                               const std::vector<HlsKeyInfo>& untypedKeys) {
  WidevineKey out;
  for (const auto& key : keys) {
    if (!key.psshBox.empty()) {
      out.pssh = key.psshBox;
      out.uri = key.uri;
      out.source = "playlist";
      return out;
    }
  }
  if (!init.widevinePssh.empty()) {
    out.pssh = init.widevinePssh;
    out.source = "init";
    return out;
  }
  // Web playback often ships its key without a KEYFORMAT. That key describes
  // this Widevine asset only when the init segment proves the `cenc` scheme;
  // a `cbcs` stream is FairPlay and can never be licensed here.
  if (init.scheme == WidevineCdmHost::Scheme::Cenc) {
    for (const auto& key : untypedKeys) {
      if (!key.psshBox.empty()) {
        out.pssh = key.psshBox;
        out.uri = key.uri;
        out.source = "playlist-untyped";
        return out;
      }
    }
  }
  out.pssh = HlsPlaylist::psshFromKeyId(init.defaultKeyId);
  if (!out.pssh.empty()) out.source = "tenc-kid";
  return out;
}

// Header set of the Apple Music web player. The license endpoint has been seen
// to read the user token from either spelling, and `Authorization` is what
// carries the developer token; nothing here is a duplicate value under a made-up
// name, which is what previously produced a 400.
HttpClient::HeaderList buildAppleHeaders(const QString& devToken, const QString& userToken) {
  return {
      {"Authorization", "Bearer " + devToken.toStdString()},
      // The license endpoint is known to look at both spellings; neither is a
      // duplicate of the other, so send both.
      {"X-Apple-Music-User-Token", userToken.toStdString()},
      {"Media-User-Token", userToken.toStdString()},
      {"Origin", "https://music.apple.com"},
      {"Referer", "https://music.apple.com/"},
      {"Accept", "application/json"},
      {"Content-Type", "application/json"},
  };
}

}  // namespace

AudioPlayer::AudioPlayer(QObject* parent)
    : QObject(parent),
      cdm_(std::make_unique<WidevineCdmHost>()),
      gst_(std::make_unique<GstHandles>()),
      soundFxProbe_(std::make_shared<SoundFxProbeState>()) {
  // The audio engine is not needed until the user presses play. Loading
  // GStreamer's plugin registry here used to delay the first window by up to a
  // second on a cold cache, so do it in the background instead. Playback paths
  // call ensureGstInit() on their own worker before touching an element.
  //
  // The worker owns only the shared probe: no AudioPlayer pointer, so a slow
  // plugin scan can never block application close or touch a destroyed QObject.
  // A GUI-thread timer publishes the result after the worker finishes.
  const auto probe = soundFxProbe_;
  std::thread([probe] {
    ensureGstInit();
    const bool available = detectSoundFxPlugins();
    {
      std::lock_guard<std::mutex> lock(probe->mutex);
      probe->state.store(available ? 1 : 0, std::memory_order_relaxed);
    }
    probe->cv.notify_all();
  }).detach();

  auto* probeTimer = new QTimer(this);
  probeTimer->setInterval(50);
  connect(probeTimer, &QTimer::timeout, this, [this, probeTimer] {
    const int state = soundFxProbe_->state.load(std::memory_order_relaxed);
    if (state < 0) return;
    probeTimer->stop();
    emit soundFxAvailabilityChanged(state == 1);
  });
  probeTimer->start();

  const QString dataDir =
      QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + QStringLiteral("/cdm");
  QDir().mkpath(dataDir);
  cdmStorageDir_ = dataDir.toStdString();

  const std::string libPath = WidevineCdmHost::findSystemWidevineLibrary();
  if (!libPath.empty()) {
    std::string err;
    cdmReady_ = cdm_->initialize(libPath, cdmStorageDir_, &err);
  }
  startLifecycle();
}

bool AudioPlayer::runIfCurrent(uint64_t gen, std::function<void()> fn) {
  std::lock_guard<std::recursive_mutex> lock(generationMutex_);
  if (gen != generation_.load(std::memory_order_relaxed)) return false;
  fn();
  return true;
}

void AudioPlayer::cancelPrefetch() {
  prefetchGeneration_.fetch_add(1, std::memory_order_relaxed);
  if (prefetchCancelToken_) prefetchCancelToken_->store(true, std::memory_order_relaxed);
  // Keep the thread object joinable: the destructor joins it before the CDM
  // and the rest of this object die. Detaching here was a use-after-free risk.
}

void AudioPlayer::clearPreparedTrack() {
  std::shared_ptr<PreparedTrack> old;
  {
    std::lock_guard<std::mutex> lock(preparedMutex_);
    old = std::move(preparedTrack_);
  }
  if (!old || !old->session || old->session->cdmSessionId.empty()) return;
  const std::string sessionId = old->session->cdmSessionId;
  postLifecycle([this, sessionId] { cdm_->closeSession(sessionId); });
}

void AudioPlayer::prepareForExit() {
  // Stop new work and make every queued callback stale. Never joins: a sink or
  // request that is already stuck must not keep the window/KWin close waiting.
  {
    std::lock_guard<std::recursive_mutex> lock(generationMutex_);
    generation_.fetch_add(1, std::memory_order_relaxed);
  }
  if (cancelToken_) cancelToken_->store(true, std::memory_order_relaxed);
  if (prefetchCancelToken_) prefetchCancelToken_->store(true, std::memory_order_relaxed);
  prefetchGeneration_.fetch_add(1, std::memory_order_relaxed);
  polling_.store(false, std::memory_order_relaxed);
  {
    std::lock_guard<std::mutex> lock(lifecycleMutex_);
    lifecycleStop_ = true;
    lifecycleJobs_.clear();
  }
  lifecycleCv_.notify_all();
  if (worker_.joinable()) worker_.detach();
}

AudioPlayer::~AudioPlayer() {
  // Quit path: never join a stuck worker or touch a wedged PipeWire sink here.
  // Waiting is what made the window and KWin's close dialog hang; the process
  // is going away, so the pipeline and its threads are left to the OS.
  prepareForExit();
  {
    std::unique_lock<std::mutex> lock(lifecycleDoneMutex_);
    lifecycleDoneCv_.wait_for(lock, std::chrono::milliseconds(500),
                              [this] { return lifecycleDone_; });
  }
  if (lifecycle_.joinable()) lifecycle_.detach();
  if (worker_.joinable()) worker_.detach();
  // Unlike the audio worker, the prefetch worker is short-lived and must not
  // touch members after this object is destroyed. Cancelling makes its curl /
  // CDM checks return promptly; joining closes the last use-after-free window.
  if (prefetchWorker_.joinable()) prefetchWorker_.join();

  // The CDM's own destructor calls Destroy() under the CDM lock, which can
  // block the quitting process, and detached jobs may still reference these
  // handles. The process is going away; leave them to the OS instead of
  // running a shutdown that can hang or race the detached threads.
  if (cdm_) cdm_.release();
  if (gst_) gst_.release();
}

bool AudioPlayer::hasWidevineCdm() const { return cdmReady_; }

bool AudioPlayer::hasSoundFx() const {
  // Do not probe from the GUI thread: that would reintroduce the startup
  // block. The background initializer publishes the result and a GUI timer
  // notifies QML once it lands.
  return soundFxProbe_->state.load(std::memory_order_relaxed) == 1;
}

bool AudioPlayer::soundFxProbed() const {
  return soundFxProbe_->state.load(std::memory_order_relaxed) >= 0;
}

bool AudioPlayer::waitForSoundFx(int timeoutMs) const {
  std::unique_lock<std::mutex> lock(soundFxProbe_->mutex);
  soundFxProbe_->cv.wait_for(lock, std::chrono::milliseconds(timeoutMs), [this] {
    return soundFxProbe_->state.load(std::memory_order_relaxed) >= 0;
  });
  return soundFxProbe_->state.load(std::memory_order_relaxed) == 1;
}

void AudioPlayer::setCredentials(const QString& developerToken, const QString& musicUserToken) {
  bool accountChanged = false;
  {
    std::lock_guard<std::mutex> lock(credentialsMutex_);
    accountChanged = musicUserToken_ != musicUserToken;
    developerToken_ = developerToken;
    musicUserToken_ = musicUserToken;
  }
  // A rotated developer token belongs to the same account. Only a changed
  // user token invalidates the prepared/active CDM licences; closing them on a
  // routine token refresh made the next decrypt fail with "no key".
  if (!accountChanged) return;

  cancelPrefetch();
  clearPreparedTrack();
  std::string previousSession;
  {
    std::lock_guard<std::mutex> lock(sessionMutex_);
    if (activeSession_) previousSession = activeSession_->cdmSessionId;
    activeSession_.reset();
  }
  if (!previousSession.empty()) {
    postLifecycle([this, previousSession] { cdm_->closeSession(previousSession); });
  }
}

void AudioPlayer::snapshotCredentials(QString* developerToken, QString* musicUserToken) const {
  std::lock_guard<std::mutex> lock(credentialsMutex_);
  if (developerToken) *developerToken = developerToken_;
  if (musicUserToken) *musicUserToken = musicUserToken_;
}

void AudioPlayer::setState(PlaybackState s) {
  if (state_.load(std::memory_order_relaxed) == s) return;
  state_.store(s, std::memory_order_relaxed);
  if (s == PlaybackState::Playing) {
    // The stall watchdog starts counting when playback claims to run.
    watchdogPosMs_.store(-1, std::memory_order_relaxed);
    watchdogReported_.store(false, std::memory_order_relaxed);
    watchdogSince_.store(std::chrono::steady_clock::now(), std::memory_order_relaxed);
  }
  polling_.store(s == PlaybackState::Playing || s == PlaybackState::Loading,
                 std::memory_order_relaxed);
  emit stateChanged(s);
}

void AudioPlayer::cancelWorker() {
  {
    std::lock_guard<std::recursive_mutex> lock(generationMutex_);
    generation_.fetch_add(1, std::memory_order_relaxed);
  }
  if (cancelToken_) cancelToken_->store(true, std::memory_order_relaxed);
  // Do not join: a request may still be in flight and the UI must not wait for
  // it. The generation bump makes its late results harmless.
  if (worker_.joinable()) worker_.detach();
}

void AudioPlayer::startWorker(
    std::function<void(uint64_t gen, const std::atomic<bool>& cancel)> task) {
  cancelWorker();
  // A fresh worker has handed nothing to the pipeline yet; the stall watchdog
  // must not inherit the previous track's evidence.
  buffersPushed_.store(0, std::memory_order_relaxed);
  decodeStats_.buffers.store(0, std::memory_order_relaxed);
  decodeStats_.inspectedNs.store(0, std::memory_order_relaxed);
  decodeStats_.silentNs.store(0, std::memory_order_relaxed);
  decodeSince_.store(std::chrono::steady_clock::time_point{}, std::memory_order_relaxed);
  decodeFallbackDone_.store(false, std::memory_order_relaxed);
  const uint64_t gen = generation_.load(std::memory_order_relaxed);
  cancelToken_ = std::make_shared<std::atomic<bool>>(false);
  auto token = cancelToken_;
  worker_ = std::thread([this, gen, token, task = std::move(task)]() {
    beginTraceEpoch();
    task(gen, *token);
  });
}

void AudioPlayer::prefetchAppleTrack(const QString& songId,
                                     const QString& catalogId,
                                     bool isLibraryItem,
                                     const QString& fallbackPreviewUrl) {
  QString devTok;
  QString userTok;
  snapshotCredentials(&devTok, &userTok);
  if (devTok.isEmpty() || userTok.isEmpty()) return;
  {
    std::lock_guard<std::mutex> lock(preparedMutex_);
    if (preparedTrack_ && preparedTrack_->songId == songId &&
        preparedTrack_->catalogId == catalogId && preparedTrack_->isLibrary == isLibraryItem) {
      return;
    }
  }

  // Starting a second preparation thread while the first one is in curl/CDM
  // would make shutdown impossible to order. Keep one in flight; a new hover
  // request is picked up after it finishes.
  if (prefetchBusy_.load(std::memory_order_relaxed)) return;

  cancelPrefetch();
  // Keep an already prepared track while a different one is warming: moving
  // the pointer across a list must not discard the track the user just left.
  if (prefetchWorker_.joinable()) prefetchWorker_.join();

  auto token = std::make_shared<std::atomic<bool>>(false);
  prefetchCancelToken_ = token;
  prefetchBusy_.store(true, std::memory_order_relaxed);
  const uint64_t pgen = prefetchGeneration_.load(std::memory_order_relaxed);
  prefetchWorker_ = std::thread([this, pgen, token, songId, catalogId, isLibraryItem,
                                 fallbackPreviewUrl, devTok, userTok]() {
    beginTraceEpoch();
    struct BusyReset {
      std::atomic<bool>* busy;
      ~BusyReset() { busy->store(false, std::memory_order_relaxed); }
    } busyReset{&prefetchBusy_};
    auto aborted = [&] {
      return token->load(std::memory_order_relaxed) ||
             pgen != prefetchGeneration_.load(std::memory_order_relaxed);
    };
    const auto headers = buildAppleHeaders(devTok, userTok);
    std::shared_ptr<TrackSession> session = std::make_shared<TrackSession>();
    auto discardSession = [&] {
      if (!session->cdmSessionId.empty()) cdm_->closeSession(session->cdmSessionId);
    };

    struct WarmRequest {
      QJsonObject body;
      QString licenseId;
      bool licenseLibrary = false;
    };
    std::vector<WarmRequest> requests;
    if (isLibraryItem) {
      if (!catalogId.isEmpty()) {
        WarmRequest catalog;
        catalog.body[QStringLiteral("salableAdamId")] = catalogId;
        catalog.licenseId = catalogId;
        requests.push_back(catalog);
      }
      if (!songId.isEmpty()) {
        WarmRequest library;
        library.body[QStringLiteral("universalLibraryId")] = songId;
        library.licenseId = songId;
        library.licenseLibrary = true;
        requests.push_back(library);
      }
    } else if (!songId.isEmpty()) {
      WarmRequest catalog;
      catalog.body[QStringLiteral("salableAdamId")] = songId;
      catalog.licenseId = songId;
      requests.push_back(catalog);
    }

    QJsonObject songObj;
    QString licenseId = songId;
    bool requestWasLibrary = isLibraryItem;
    bool gotPlayback = false;
    for (const auto& request : requests) {
      if (aborted()) return;
      const HttpResponse wbResp = HttpClient::postJson(
          "https://play.itunes.apple.com/WebObjects/MZPlay.woa/wa/webPlayback",
          QJsonDocument(request.body).toJson(QJsonDocument::Compact).toStdString(), headers,
          token.get());
      if (aborted()) return;
      if (!wbResp.ok()) continue;
      const QJsonObject wbJson =
          QJsonDocument::fromJson(QByteArray::fromStdString(wbResp.text())).object();
      const QJsonArray songList = wbJson.value(QStringLiteral("songList")).toArray();
      if (songList.isEmpty()) continue;
      songObj = songList.at(0).toObject();
      licenseId = request.licenseId;
      requestWasLibrary = request.licenseLibrary;
      gotPlayback = true;
      break;
    }
    if (!gotPlayback) return;
    traceStream(QStringLiteral("prefetch webPlayback id=%1").arg(licenseId));

    const QString resolvedSongId = songObj.value(QStringLiteral("songId")).toString(licenseId);
    const QString licenseUrl = songObj.value(QStringLiteral("hls-key-server-url")).toString();
    QString playlistUrl = songObj.value(QStringLiteral("hls-playlist-url")).toString();
    const QJsonArray assets = songObj.value(QStringLiteral("assets")).toArray();

    struct WarmAsset {
      QString url;
      int bitRate = 0;
      int preference = 1;
    };
    std::vector<WarmAsset> candidates;
    auto addCandidate = [&](const QString& url, int bitRate, const QString& flavor = {}) {
      if (url.isEmpty() || !url.contains(QStringLiteral(".m3u8"))) return;
      for (const auto& c : candidates) {
        if (c.url == url) return;
      }
      candidates.push_back({url, bitRate, hlsAssetPreference(flavor, url)});
    };
    addCandidate(playlistUrl, 0);
    for (const auto& a : assets) {
      const QJsonObject ao = a.toObject();
      addCandidate(ao.value(QStringLiteral("URL")).toString(),
                   ao.value(QStringLiteral("metadata")).toObject().value(QStringLiteral("bitRate")).toInt(),
                   ao.value(QStringLiteral("flavor")).toString());
    }
    std::sort(candidates.begin(), candidates.end(),
              [](const WarmAsset& a, const WarmAsset& b) {
                if (a.preference != b.preference) return a.preference > b.preference;
                return a.bitRate > b.bitRate;
              });

    QString selectedUrl;
    std::string selectedText;
    int selectedBitRate = 0;
    std::vector<std::pair<QString, std::string>> deferredMasters;
    for (const auto& candidate : candidates) {
      if (aborted()) return;
      const HttpResponse resp = HttpClient::get(candidate.url.toStdString(), {}, token.get());
      if (aborted()) return;
      if (!resp.ok()) continue;
      const std::string text = resp.text();
      switch (HlsPlaylist::keyKind(text)) {
        case HlsPlaylist::KeyKind::Widevine:
          selectedUrl = candidate.url;
          selectedText = text;
          selectedBitRate = candidate.bitRate;
          break;
        case HlsPlaylist::KeyKind::None:
          if (selectedUrl.isEmpty()) {
            selectedUrl = candidate.url;
            selectedText = text;
            selectedBitRate = candidate.bitRate;
          }
          continue;
        case HlsPlaylist::KeyKind::Unsupported:
          if (!HlsPlaylist::selectBestVariantUrl(text, candidate.url.toStdString()).empty()) {
            deferredMasters.emplace_back(candidate.url, text);
          }
          continue;
      }
      if (!selectedUrl.isEmpty()) break;
    }
    if (selectedUrl.isEmpty()) {
      for (const auto& master : deferredMasters) {
        if (aborted()) return;
        const std::string variantUrl =
            HlsPlaylist::selectBestVariantUrl(master.second, master.first.toStdString());
        if (variantUrl.empty()) continue;
        const HttpResponse resp = HttpClient::get(variantUrl, {}, token.get());
        if (aborted()) return;
        if (!resp.ok()) continue;
        const std::string text = resp.text();
        if (HlsPlaylist::keyKind(text) == HlsPlaylist::KeyKind::Widevine) {
          selectedUrl = QString::fromStdString(variantUrl);
          selectedText = text;
          break;
        }
      }
    }
    if (selectedUrl.isEmpty()) return;
    traceStream(QStringLiteral("prefetch selected=%1").arg(selectedUrl));

    std::string mediaPlaylistUrl = selectedUrl.toStdString();
    std::string m3u8Text = selectedText;
    const std::vector<HlsKeyInfo> masterKeys = HlsPlaylist::parseWidevineKeys(m3u8Text);
    const std::vector<HlsKeyInfo> masterUntypedKeys = HlsPlaylist::parseUntypedKeys(m3u8Text);
    int variantBandwidth = 0;
    const std::string variantUrl =
        HlsPlaylist::selectBestVariantUrl(m3u8Text, mediaPlaylistUrl, &variantBandwidth);
    if (!variantUrl.empty()) {
      const HttpResponse resp = HttpClient::get(variantUrl, {}, token.get());
      if (aborted()) return;
      if (!resp.ok()) return;
      mediaPlaylistUrl = variantUrl;
      m3u8Text = resp.text();
    }
    session->playlist = HlsPlaylist::parseMediaPlaylist(m3u8Text, mediaPlaylistUrl);
    session->playlist.widevineKeys.insert(session->playlist.widevineKeys.end(), masterKeys.begin(),
                                         masterKeys.end());
    session->playlist.untypedKeys.insert(session->playlist.untypedKeys.end(),
                                         masterUntypedKeys.begin(), masterUntypedKeys.end());
    if (session->playlist.segments.empty() || session->playlist.initUrl.empty()) return;

    const HttpResponse initResp = HttpClient::get(
        session->playlist.initUrl, {}, token.get(), session->playlist.initHasByteRange,
        session->playlist.initByteOffset, session->playlist.initByteLength);
    if (aborted()) return;
    if (!initResp.ok()) return;
    std::string mp4Err;
    if (!Mp4Decryptor::parseInitSegment(initResp.body.data(), initResp.body.size(),
                                        &session->initInfo, &mp4Err)) {
      return;
    }
    traceStream(QStringLiteral("prefetch init ok scheme=%1").arg(static_cast<int>(session->initInfo.scheme)));

    const bool clearStream = session->initInfo.scheme == WidevineCdmHost::Scheme::Unencrypted &&
                             session->playlist.widevineKeys.empty() &&
                             session->playlist.untypedKeys.empty();
    if (!clearStream) {
      if (licenseUrl.isEmpty() || !cdmReady_) return;
      const WidevineKey widevine = resolveWidevineKey(
          session->initInfo, session->playlist.widevineKeys, session->playlist.untypedKeys);
      if (widevine.pssh.empty()) return;

      const QString widevineCertUrl =
          songObj.value(QStringLiteral("widevine-cert-url")).toString();
      if (!widevineCertUrl.isEmpty()) {
        const std::string certUrl = widevineCertUrl.toStdString();
        std::vector<uint8_t> certBytes;
        bool certCached = false;
        bool certInstalled = false;
        {
          std::lock_guard<std::mutex> lock(certMutex_);
          if (certCacheUrl_ == certUrl && !certCacheBytes_.empty()) {
            certBytes = certCacheBytes_;
            certCached = true;
            certInstalled = certInstalled_;
          }
        }
        if (!certCached) {
          const HttpResponse certResp = HttpClient::get(certUrl, {}, token.get());
          if (aborted()) return;
          if (certResp.ok() && !certResp.body.empty()) {
            certBytes = certResp.body;
            std::lock_guard<std::mutex> lock(certMutex_);
            certCacheUrl_ = certUrl;
            certCacheBytes_ = certBytes;
          }
        }
        if (!certBytes.empty() && !certInstalled) {
          std::string certErr;
          if (cdm_->setServerCertificate(certBytes, &certErr)) {
            std::lock_guard<std::mutex> lock(certMutex_);
            if (certCacheUrl_ == certUrl) certInstalled_ = true;
          }
        }
      }

      std::vector<uint8_t> challenge;
      std::string cdmErr;
      if (!cdm_->createLicenseRequest(widevine.pssh, &session->cdmSessionId, &challenge, &cdmErr)) {
        return;
      }
      const auto attempts = widevineLicenseAttempts(
          widevine.uri, widevine.pssh, resolvedSongId.toStdString(), songId.toStdString(),
          catalogId.toStdString(), requestWasLibrary, isLibraryItem);
      if (attempts.empty()) {
        discardSession();
        return;
      }
      const bool allowRetries = licenseRetryBudget_.load(std::memory_order_relaxed) > 0;
      const int attemptCount = allowRetries ? static_cast<int>(attempts.size()) : 1;
      int startIndex = 0;
      const int hintKind = licenseVariantHint_.load(std::memory_order_relaxed);
      for (int i = 0; i < static_cast<int>(attempts.size()); ++i) {
        if (static_cast<int>(attempts[static_cast<size_t>(i)].kind) == hintKind) {
          startIndex = i;
          break;
        }
      }
      bool licensed = false;
      QString licB64;
      int winningIndex = -1;
      int attemptsMade = 0;
      for (int n = 0; n < attemptCount && !licensed; ++n) {
        if (aborted()) {
          discardSession();
          return;
        }
        const int index = (startIndex + n) % attemptCount;
        const LicenseAttempt& attempt = attempts[static_cast<size_t>(index)];
        const HttpResponse licResp = HttpClient::postJson(
            licenseUrl.toStdString(),
            widevineLicenseBody(challenge, attempt.uri, attempt.adamId, attempt.isLibrary),
            headers, token.get());
        ++attemptsMade;
        if (aborted()) {
          discardSession();
          return;
        }
        const QJsonObject licJson =
            QJsonDocument::fromJson(QByteArray::fromStdString(licResp.text())).object();
        licB64 = licJson.value(QStringLiteral("license")).toString();
        const int licErrorCode = licJson.value(QStringLiteral("errorCode")).toInt();
        const int licStatus = licJson.value(QStringLiteral("status")).toInt();
        licensed = licResp.ok() && !licB64.isEmpty();
        if (licensed) {
          winningIndex = index;
          break;
        }
        if (attemptsMade > 1) licenseRetryBudget_.fetch_sub(1, std::memory_order_relaxed);
        if (licStatus == -1021 || licErrorCode == -42585) break;
      }
      if (!licensed) {
        discardSession();
        return;
      }
      if (winningIndex >= 0) {
        licenseVariantHint_.store(static_cast<int>(attempts[static_cast<size_t>(winningIndex)].kind),
                                  std::memory_order_relaxed);
        licenseRetryBudget_.store(12, std::memory_order_relaxed);
      }
      const QByteArray licBytes = QByteArray::fromBase64(licB64.toLatin1());
      const std::vector<uint8_t> licVec(
          reinterpret_cast<const uint8_t*>(licBytes.constData()),
          reinterpret_cast<const uint8_t*>(licBytes.constData()) + licBytes.size());
      if (!cdm_->updateSession(session->cdmSessionId, licVec, &cdmErr)) {
        discardSession();
        return;
      }
      if (winningIndex >= 0) {
        session->needsLicense = true;
        session->licenseUrl = licenseUrl;
        session->licensePssh = widevine.pssh;
        session->licenseAttempt = attempts[static_cast<size_t>(winningIndex)];
      }
      traceStream(QStringLiteral("prefetch licence ok idlen=%1").arg(session->cdmSessionId.size()));
    }

    const size_t segCount = session->playlist.segments.size();
    session->decodedSegments.resize(segCount);
    session->segmentStartSec.reserve(segCount);
    double acc = 0.0;
    for (const auto& s : session->playlist.segments) {
      session->segmentStartSec.push_back(acc);
      acc += s.durationSec;
    }

    const auto& first = session->playlist.segments.front();
    const HttpResponse firstResp = HttpClient::get(first.url, {}, token.get(), first.hasByteRange,
                                                  first.byteOffset, first.byteLength);
    if (aborted()) {
      discardSession();
      return;
    }
    if (!firstResp.ok()) {
      discardSession();
      return;
    }
    std::string decErr;
    std::vector<DecryptedAudioFrame> frames;
    if (!Mp4Decryptor::decryptMediaSegment(firstResp.body.data(), firstResp.body.size(),
                                           session->initInfo, *cdm_, &frames, &decErr,
                                           token.get())) {
      discardSession();
      return;
    }
    if (aborted()) {
      discardSession();
      return;
    }
    session->decodedSegments[0] = std::move(frames);
    traceStream(QStringLiteral("prefetch first segment frames=%1").arg(session->decodedSegments[0].size()));

    const int effectiveBitRate = variantBandwidth > 0 ? variantBandwidth : selectedBitRate * 1000;
    auto prepared = std::make_shared<PreparedTrack>();
    prepared->songId = songId;
    prepared->catalogId = catalogId;
    prepared->isLibrary = isLibraryItem;
    prepared->fallbackPreviewUrl = fallbackPreviewUrl;
    prepared->licenseUrl = licenseUrl;
    prepared->quality = qualityLabelForBandwidth(effectiveBitRate);
    prepared->totalMs = static_cast<qint64>(session->playlist.totalDurationSec * 1000.0);
    prepared->session = session;

    std::shared_ptr<PreparedTrack> replaced;
    {
      std::lock_guard<std::mutex> lock(preparedMutex_);
      if (aborted()) {
        discardSession();
        return;
      }
      replaced = std::move(preparedTrack_);
      preparedTrack_ = std::move(prepared);
    }
    if (replaced && replaced->session && !replaced->session->cdmSessionId.empty()) {
      const std::string oldId = replaced->session->cdmSessionId;
      postLifecycle([this, oldId] { cdm_->closeSession(oldId); });
    }
    traceStream(QStringLiteral("prefetch ready id=%1 frames=%2 total=%3")
                    .arg(songId)
                    .arg(session->decodedSegments[0].size())
                    .arg(static_cast<qlonglong>(session->playlist.totalDurationSec * 1000.0)));
  });
}

void AudioPlayer::playAppleTrack(const QString& songId,
                                 const QString& catalogId,
                                 bool isLibraryItem,
                                 const QString& fallbackPreviewUrl) {
  // A clear stream needs no CDM at all, so the CDM requirement is only checked
  // once the init segment says the stream is encrypted.
  QString devTok;
  QString userTok;
  snapshotCredentials(&devTok, &userTok);
  if (devTok.isEmpty() || userTok.isEmpty()) {
    if (!fallbackPreviewUrl.isEmpty()) {
      setQualityLabel(QStringLiteral("Preview"));
      playDirectUrl(fallbackPreviewUrl);
      return;
    }
    emit errorOccurred(QStringLiteral("Please sign in to Apple Music first."));
    return;
  }

  // Take a warmed next-track session before cancelling its producer. It was
  // licensed while the previous track played, so this path skips webPlayback,
  // the licence request and the first segment fetch/decrypt entirely.
  cancelPrefetch();
  std::shared_ptr<PreparedTrack> prepared;
  {
    std::lock_guard<std::mutex> lock(preparedMutex_);
    if (preparedTrack_ && preparedTrack_->songId == songId &&
        preparedTrack_->catalogId == catalogId && preparedTrack_->isLibrary == isLibraryItem) {
      prepared = std::move(preparedTrack_);
      preparedTrack_.reset();
    }
  }
  if (!prepared) clearPreparedTrack();

  // Invalidate the previous worker before teardown is queued: its late
  // failures and preview fallbacks must not touch the track that replaces it.
  cancelWorker();

  // Show the buffering state before the synchronous teardown and CDM session
  // close: the click must feel immediate even when the old sink takes a moment.
  seekBaseMs_.store(0, std::memory_order_relaxed);
  seekPending_.store(false, std::memory_order_relaxed);
  durationMs_.store(0, std::memory_order_relaxed);
  emit durationChanged(0);
  emit positionChanged(0);
  setState(PlaybackState::Loading);

  // Tearing the old pipeline down here blocked the UI whenever the PipeWire
  // sink was slow. The lifecycle thread runs it in order before the new
  // worker's setup, so the click returns immediately.
  std::string previousCdmSession;
  {
    std::lock_guard<std::mutex> lock(sessionMutex_);
    fallbackPreviewUrl_ = fallbackPreviewUrl;
    decodeFallbackDone_.store(false, std::memory_order_relaxed);
    if (activeSession_) previousCdmSession = activeSession_->cdmSessionId;
    activeSession_.reset();
  }
  postLifecycle([this, previousCdmSession] {
    if (!previousCdmSession.empty()) cdm_->closeSession(previousCdmSession);
    teardownPipeline();
  });

  startWorker([this, songId, catalogId, isLibraryItem, fallbackPreviewUrl, devTok, userTok,
               prepared](uint64_t gen, const std::atomic<bool>& cancel) {
    auto aborted = [&]() {
      return cancel.load(std::memory_order_relaxed) ||
             gen != generation_.load(std::memory_order_relaxed);
    };
    auto postIfCurrent = [this, gen](std::function<void()> fn) {
      QMetaObject::invokeMethod(this, [this, gen, fn = std::move(fn)] {
        if (gen != generation_.load(std::memory_order_relaxed)) return;
        fn();
      }, Qt::QueuedConnection);
    };

    if (prepared && prepared->session && !prepared->session->decodedSegments.empty() &&
        !prepared->session->decodedSegments[0].empty()) {
      auto session = prepared->session;
      {
        std::lock_guard<std::mutex> lock(sessionMutex_);
        if (aborted()) return;
        activeSession_ = session;
      }

      const qint64 totalMs = prepared->totalMs;
      const QString qualityLabel = prepared->quality;
      postIfCurrent([this, totalMs, qualityLabel] {
        durationMs_.store(totalMs, std::memory_order_relaxed);
        setQualityLabel(qualityLabel);
        emit durationChanged(totalMs);
      });

      auto startedPromise = std::make_shared<std::promise<bool>>();
      auto started = startedPromise->get_future();
      postLifecycle([this, gen, session, startedPromise] {
        if (gen != generation_.load(std::memory_order_relaxed)) {
          startedPromise->set_value(false);
          return;
        }
        teardownPipeline();
        startedPromise->set_value(
            setupAacPipeline(session->initInfo.audioSpecificConfig, session->initInfo.sampleRate,
                             session->initInfo.channelCount));
      });
      if (!started.get()) {
        postIfCurrent([this] {
          setState(PlaybackState::Stopped);
          emit errorOccurred(QStringLiteral(
              "GStreamer/PipeWire failed to start audio output — please check your output device."));
        });
        return;
      }

      traceStream(QStringLiteral("prepared play id=%1 frames=%2")
                      .arg(songId)
                      .arg(session->decodedSegments[0].size()));
      pushFramesForSegmentRange(session, 0, 0, gen, cancel);
      return;
    }

    // Every dead end before a license ends in the same preview fallback.
    auto fallbackToPreview = [this, fallbackPreviewUrl, &postIfCurrent](const QString& reason) {
      if (fallbackPreviewUrl.isEmpty()) return false;
      postIfCurrent([this, fallbackPreviewUrl, reason] {
        setQualityLabel(QStringLiteral("Preview"));
        if (!reason.isEmpty()) emit errorOccurred(reason);
        playDirectUrl(fallbackPreviewUrl);
      });
      return true;
    };

    const auto headers = buildAppleHeaders(devTok, userTok);

    struct PlaybackRequest {
      QJsonObject body;
      QString licenseId;
      bool licenseLibrary = false;
    };
    std::vector<PlaybackRequest> playbackRequests;
    if (isLibraryItem) {
      // A saved catalog song is a catalog asset: stream and license it under
      // its catalog id, exactly as the working direct clients do. Only a
      // personal upload has no catalog id and needs the library request, whose
      // id is then the purchase adam id Apple licenses as a catalog asset.
      if (!catalogId.isEmpty()) {
        PlaybackRequest catalog;
        catalog.body[QStringLiteral("salableAdamId")] = catalogId;
        catalog.licenseId = catalogId;
        catalog.licenseLibrary = false;
        playbackRequests.push_back(catalog);
      }
      PlaybackRequest library;
      if (!songId.isEmpty()) {
        library.body[QStringLiteral("universalLibraryId")] = songId;
      }
      library.licenseId = songId;
      library.licenseLibrary = true;
      playbackRequests.push_back(library);
    } else {
      PlaybackRequest catalog;
      catalog.body[QStringLiteral("salableAdamId")] = songId;
      catalog.licenseId = songId;
      playbackRequests.push_back(catalog);
    }

    QJsonObject songObj;
    QString licenseId = songId;
    bool requestWasLibrary = isLibraryItem;
    int playbackStatus = 0;
    bool gotPlayback = false;
    for (const auto& request : playbackRequests) {
      if (request.body.isEmpty()) continue;
      const HttpResponse wbResp = HttpClient::postJson(
          "https://play.itunes.apple.com/WebObjects/MZPlay.woa/wa/webPlayback",
          QJsonDocument(request.body).toJson(QJsonDocument::Compact).toStdString(), headers,
          &cancel);
      if (aborted()) return;
      playbackStatus = wbResp.statusCode;
      if (!wbResp.ok()) continue;
      const QJsonObject wbJson =
          QJsonDocument::fromJson(QByteArray::fromStdString(wbResp.text())).object();
      const QJsonArray songList = wbJson.value(QStringLiteral("songList")).toArray();
      if (songList.isEmpty()) continue;
      songObj = songList.at(0).toObject();
      licenseId = request.licenseId;
      requestWasLibrary = request.licenseLibrary;
      gotPlayback = true;
      traceStream(QStringLiteral("webPlayback id=%1 library=%2")
                      .arg(licenseId)
                      .arg(requestWasLibrary));
      break;
    }

    if (!gotPlayback) {
      if (fallbackToPreview({})) return;
      postIfCurrent([this, playbackStatus] {
        setState(PlaybackState::Stopped);
        emit errorOccurred(
            playbackStatus > 0
                ? QStringLiteral("webPlayback HTTP %1 — no stream available for this track.")
                      .arg(playbackStatus)
                : QStringLiteral("Apple Music did not return a stream for this track."));
      });
      return;
    }

    const QString resolvedSongId = songObj.value(QStringLiteral("songId")).toString(licenseId);
    QString playlistUrl = songObj.value(QStringLiteral("hls-playlist-url")).toString();
    const QString licenseUrl = songObj.value(QStringLiteral("hls-key-server-url")).toString();

    // A personal upload has no HLS manifest: Apple answers with one direct
    // file, which is not DRM protected and must never cost a license request.
    QString directUrl;
    QString directExtension;
    const QJsonArray assets = songObj.value(QStringLiteral("assets")).toArray();
    for (const auto& a : assets) {
      const QJsonObject ao = a.toObject();
      const QString u = ao.value(QStringLiteral("URL")).toString();
      if (u.isEmpty()) continue;
      if (u.contains(QStringLiteral(".m3u8"))) {
        if (playlistUrl.isEmpty()) playlistUrl = u;
        continue;
      }
      if (directUrl.isEmpty()) {
        directUrl = u;
        directExtension = ao.value(QStringLiteral("metadata"))
                              .toObject()
                              .value(QStringLiteral("fileExtension"))
                              .toString()
                              .toLower();
        if (directExtension.isEmpty()) {
          const QString path = QUrl(directUrl).path();
          const int dot = path.lastIndexOf(QLatin1Char('.'));
          if (dot >= 0) directExtension = path.mid(dot + 1).toLower();
        }
      }
    }

    // Apple returns an unmatched personal upload as exactly one direct file
    // (mp3/m4a/mp4/aac), which carries no DRM. Anything else — a preview, an
    // asset of a catalog row, an unknown extension — keeps the HLS path, so a
    // strange response can never be played as a raw stream by accident.
    const bool uploadAsset =
        requestWasLibrary && assets.size() == 1 && !directUrl.isEmpty() &&
        directUrl.startsWith(QStringLiteral("https://")) &&
        (directExtension == QStringLiteral("mp3") ||
         directExtension == QStringLiteral("m4a") ||
         directExtension == QStringLiteral("mp4") ||
         directExtension == QStringLiteral("aac"));
    if (playlistUrl.isEmpty() && uploadAsset) {
      traceStream(QStringLiteral("direct upload asset: %1").arg(directUrl));
      postIfCurrent([this, directUrl] {
        setQualityLabel(QStringLiteral("Upload"));
        playDirectUrl(directUrl);
      });
      return;
    }

    // Apple's webPlayback response describes one track with several HLS
    // assets. Their order is not a supported format: the first asset is often
    // FairPlay (`cphq`), while a later one (`rphq`) is ISO-23001-7/CENC and can
    // be licensed by the bundled Widevine CDM. Pick the playlist by inspecting
    // its EXT-X-KEY, never by asset order.
    struct PlaylistAsset {
      QString url;
      int bitRate = 0;
      int preference = 1;
    };
    std::vector<PlaylistAsset> candidates;
    auto addCandidate = [&candidates](const QString& u, int bitRate, const QString& flavor = {}) {
      if (u.isEmpty() || !u.contains(QStringLiteral(".m3u8"))) return;
      for (const auto& c : candidates) {
        if (c.url == u) return;
      }
      candidates.push_back({u, bitRate, hlsAssetPreference(flavor, u)});
    };
    addCandidate(songObj.value(QStringLiteral("hls-playlist-url")).toString(), 0);
    for (const auto& a : assets) {
      const QJsonObject ao = a.toObject();
      const QString u = ao.value(QStringLiteral("URL")).toString();
      const int bitRate =
          ao.value(QStringLiteral("metadata")).toObject().value(QStringLiteral("bitRate")).toInt();
      addCandidate(u, bitRate, ao.value(QStringLiteral("flavor")).toString());
    }
    std::sort(candidates.begin(), candidates.end(),
              [](const PlaylistAsset& a, const PlaylistAsset& b) {
                if (a.preference != b.preference) return a.preference > b.preference;
                return a.bitRate > b.bitRate;
              });

    QString selectedUrl;
    std::string selectedText;
    QString clearUrl;
    std::string clearText;
    struct DeferredMaster {
      QString url;
      std::string text;
      int bitRate = 0;
    };
    std::vector<DeferredMaster> deferredMasters;
    int selectedBitRate = 0;
    bool sawUnsupportedEncryption = false;
    for (const auto& candidate : candidates) {
      if (aborted()) return;
      const HttpResponse playlistResp =
          HttpClient::get(candidate.url.toStdString(), {}, &cancel);
      if (aborted()) return;
      if (!playlistResp.ok()) continue;
      const std::string text = playlistResp.text();
      switch (HlsPlaylist::keyKind(text)) {
        case HlsPlaylist::KeyKind::Widevine:
          selectedUrl = candidate.url;
          selectedText = text;
          selectedBitRate = candidate.bitRate;
          break;
        case HlsPlaylist::KeyKind::None:
          // A clear playlist is playable too, but Widevine wins if another
          // asset offers it.
          if (clearUrl.isEmpty()) {
            clearUrl = candidate.url;
            clearText = text;
            selectedBitRate = candidate.bitRate;
          }
          continue;
        case HlsPlaylist::KeyKind::Unsupported:
          // A master can carry a FairPlay session key while one of its
          // variants is Widevine. Keep every such master and classify its
          // variants after all direct assets were considered; otherwise the
          // first FairPlay master would shadow a later playable one.
          if (!HlsPlaylist::selectBestVariantUrl(text, candidate.url.toStdString()).empty()) {
            deferredMasters.push_back({candidate.url, text, candidate.bitRate});
          }
          sawUnsupportedEncryption = true;
          continue;
      }
      if (!selectedUrl.isEmpty()) break;
    }
    if (selectedUrl.isEmpty() && !clearUrl.isEmpty()) {
      selectedUrl = clearUrl;
      selectedText = std::move(clearText);
    }
    if (selectedUrl.isEmpty()) {
      QString deferredClearUrl;
      std::string deferredClearText;
      int deferredClearBitRate = 0;
      bool deferredFetchFailed = false;
      for (auto& master : deferredMasters) {
        const std::string variantUrl =
            HlsPlaylist::selectBestVariantUrl(master.text, master.url.toStdString());
        if (variantUrl.empty()) continue;
        const HttpResponse variantResp = HttpClient::get(variantUrl, {}, &cancel);
        if (aborted()) return;
        if (!variantResp.ok()) {
          deferredFetchFailed = true;
          continue;
        }
        const std::string variantText = variantResp.text();
        const HlsPlaylist::KeyKind kind = HlsPlaylist::keyKind(variantText);
        if (kind == HlsPlaylist::KeyKind::Widevine) {
          selectedUrl = QString::fromStdString(variantUrl);
          selectedText = variantText;
          selectedBitRate = master.bitRate;
          break;
        }
        if (kind == HlsPlaylist::KeyKind::None && deferredClearUrl.isEmpty()) {
          deferredClearUrl = QString::fromStdString(variantUrl);
          deferredClearText = variantText;
          deferredClearBitRate = master.bitRate;
        }
      }
      if (selectedUrl.isEmpty() && !deferredClearUrl.isEmpty()) {
        selectedUrl = deferredClearUrl;
        selectedText = std::move(deferredClearText);
        selectedBitRate = deferredClearBitRate;
      }
      if (selectedUrl.isEmpty() && deferredFetchFailed) {
        sawUnsupportedEncryption = false;
      }
    }
    if (selectedUrl.isEmpty()) {
      const QString reason = sawUnsupportedEncryption
          ? QStringLiteral("This track is protected with Apple FairPlay — playing preview.")
          : QStringLiteral("Apple returned no playable stream variant — playing preview.");
      if (fallbackToPreview(reason)) return;
      postIfCurrent([this, reason] {
        setState(PlaybackState::Stopped);
        emit errorOccurred(reason);
      });
      return;
    }

    std::string mediaPlaylistUrl = selectedUrl.toStdString();
    std::string m3u8Text = std::move(selectedText);
    // Apple ships the Widevine PSSH as `#EXT-X-SESSION-KEY` of the master playlist,
    // so read the keys before the master gets replaced by the selected variant.
    const std::vector<HlsKeyInfo> masterKeys = HlsPlaylist::parseWidevineKeys(m3u8Text);
    const std::vector<HlsKeyInfo> masterUntypedKeys = HlsPlaylist::parseUntypedKeys(m3u8Text);
    int variantBandwidth = 0;
    const std::string variantUrl =
        HlsPlaylist::selectBestVariantUrl(m3u8Text, mediaPlaylistUrl, &variantBandwidth);
    if (!variantUrl.empty()) {
      HttpResponse varResp = HttpClient::get(variantUrl, {}, &cancel);
      if (aborted()) return;
      if (!varResp.ok()) {
        const QString reason =
            QStringLiteral("Apple failed to serve the HLS variant — playing preview.");
        if (fallbackToPreview(reason)) return;
        postIfCurrent([this, reason] {
          setState(PlaybackState::Stopped);
          emit errorOccurred(reason);
        });
        return;
      }
      mediaPlaylistUrl = variantUrl;
      m3u8Text = varResp.text();
      if (HlsPlaylist::keyKind(m3u8Text) == HlsPlaylist::KeyKind::Unsupported) {
        const QString reason =
            QStringLiteral("This track is protected with Apple FairPlay — playing preview.");
        if (fallbackToPreview(reason)) return;
        postIfCurrent([this, reason] {
          setState(PlaybackState::Stopped);
          emit errorOccurred(reason);
        });
        return;
      }
    }

    auto session = std::make_shared<TrackSession>();
    session->playlist = HlsPlaylist::parseMediaPlaylist(m3u8Text, mediaPlaylistUrl);
    session->playlist.widevineKeys.insert(session->playlist.widevineKeys.end(), masterKeys.begin(),
                                         masterKeys.end());
    session->playlist.untypedKeys.insert(session->playlist.untypedKeys.end(),
                                         masterUntypedKeys.begin(), masterUntypedKeys.end());
    traceStream(QStringLiteral("variant=%1 bw=%2 masterKeys=%3 mediaKeys=%4 untyped=%5")
                    .arg(QString::fromStdString(mediaPlaylistUrl))
                    .arg(variantBandwidth)
                    .arg(masterKeys.size())
                    .arg(session->playlist.widevineKeys.size())
                    .arg(session->playlist.untypedKeys.size()));
    if (session->playlist.segments.empty() || session->playlist.initUrl.empty()) {
      const QString reason =
          QStringLiteral("Apple returned an incomplete HLS playlist — playing preview.");
      if (fallbackToPreview(reason)) return;
      postIfCurrent([this, reason] {
        setState(PlaybackState::Stopped);
        emit errorOccurred(reason);
      });
      return;
    }

    // Fetch init.mp4
    const HttpResponse initResp = HttpClient::get(
        session->playlist.initUrl, {}, &cancel, session->playlist.initHasByteRange,
        session->playlist.initByteOffset, session->playlist.initByteLength);
    if (aborted()) return;
    if (!initResp.ok()) {
      const QString reason =
          QStringLiteral("Apple failed to serve the HLS init segment — playing preview.");
      if (fallbackToPreview(reason)) return;
      postIfCurrent([this, reason] {
        setState(PlaybackState::Stopped);
        emit errorOccurred(reason);
      });
      return;
    }

    std::string mp4Err;
    if (!Mp4Decryptor::parseInitSegment(initResp.body.data(), initResp.body.size(),
                                        &session->initInfo, &mp4Err)) {
      const QString reason = QStringLiteral(
          "Apple returned an unreadable HLS init segment — playing preview.");
      if (fallbackToPreview(reason)) return;
      postIfCurrent([this, reason, mp4Err] {
        setState(PlaybackState::Stopped);
        emit errorOccurred(reason + QStringLiteral(" (%1)").arg(QString::fromStdString(mp4Err)));
      });
      return;
    }

    // Clear streams (Apple serves them for some uploaded/matched library items)
    // need no certificate, no PSSH and no license: the decryptor passes samples
    // through unchanged, so the pipeline can start right away. A stream that
    // still carries a DRM key tag is treated as encrypted even if `tenc` was
    // missing, so a parse gap cannot silently feed ciphertext to the decoder.
    const bool clearStream = session->initInfo.scheme == WidevineCdmHost::Scheme::Unencrypted &&
                             session->playlist.widevineKeys.empty() &&
                             session->playlist.untypedKeys.empty();
    const bool needsLicense = !clearStream;
    traceStream(QStringLiteral("scheme=%1 clear=%2 needsLicense=%3")
                    .arg(static_cast<int>(session->initInfo.scheme))
                    .arg(clearStream)
                    .arg(needsLicense));

    if (needsLicense) {
      if (licenseUrl.isEmpty()) {
        const QString reason =
            QStringLiteral("Apple returned no license URL for this track — playing preview.");
        if (fallbackToPreview(reason)) return;
        postIfCurrent([this, reason] {
          setState(PlaybackState::Stopped);
          emit errorOccurred(reason);
        });
        return;
      }
      if (!cdmReady_) {
        if (fallbackToPreview(
                QStringLiteral("Widevine CDM (libwidevinecdm.so) not found — playing preview."))) {
          return;
        }
        postIfCurrent([this] {
          setState(PlaybackState::Stopped);
          emit errorOccurred(QStringLiteral("Widevine CDM (libwidevinecdm.so) not found."));
        });
        return;
      }

      const WidevineKey widevine = resolveWidevineKey(
          session->initInfo, session->playlist.widevineKeys, session->playlist.untypedKeys);
      const std::vector<uint8_t>& pssh = widevine.pssh;
      const std::string& keyUri = widevine.uri;
      traceStream(QStringLiteral("initPssh=%1 tencKid=%2 keyUri=%3 pssh=%4 source=%5")
                      .arg(session->initInfo.widevinePssh.size())
                      .arg(session->initInfo.defaultKeyId.size())
                      .arg(QString::fromStdString(keyUri).left(64))
                      .arg(pssh.size())
                      .arg(QString::fromLatin1(widevine.source)));

      if (pssh.empty()) {
        if (fallbackToPreview(QStringLiteral(
                "Apple returned no Widevine data for this track — playing preview."))) {
          return;
        }
        postIfCurrent([this] {
          setState(PlaybackState::Stopped);
          emit errorOccurred(QStringLiteral("Apple returned no Widevine data for this track."));
        });
        return;
      }

      // Apple's webPlayback response exposes the Widevine service certificate
      // separately. CDM 4.10 rejects an UpdateSession whose license was issued
      // for a service certificate the session never installed (invalid state),
      // so install it before creating the session.
      const QString widevineCertUrl =
          songObj.value(QStringLiteral("widevine-cert-url")).toString();
      if (!widevineCertUrl.isEmpty()) {
        const std::string certUrl = widevineCertUrl.toStdString();
        std::vector<uint8_t> certBytes;
        bool certCached = false;
        bool certInstalled = false;
        {
          std::lock_guard<std::mutex> lock(certMutex_);
          if (certCacheUrl_ == certUrl && !certCacheBytes_.empty()) {
            certBytes = certCacheBytes_;
            certCached = true;
            certInstalled = certInstalled_;
          }
        }
        if (!certCached) {
          const HttpResponse certResp = HttpClient::get(certUrl, {}, &cancel);
          if (aborted()) return;
          if (certResp.ok() && !certResp.body.empty()) {
            certBytes = certResp.body;
            std::lock_guard<std::mutex> lock(certMutex_);
            certCacheUrl_ = certUrl;
            certCacheBytes_ = certBytes;
          }
          traceStream(QStringLiteral("widevine cert http=%1 bytes=%2 cached=0")
                          .arg(certResp.statusCode)
                          .arg(certResp.body.size()));
        } else {
          traceStream(QStringLiteral("widevine cert cached bytes=%1 installed=%2")
                          .arg(certBytes.size())
                          .arg(certInstalled));
        }
        if (!certBytes.empty() && !certInstalled) {
          std::string certErr;
          const bool certOk = cdm_->setServerCertificate(certBytes, &certErr);
          if (certOk) {
            std::lock_guard<std::mutex> lock(certMutex_);
            if (certCacheUrl_ == certUrl) certInstalled_ = true;
          }
          traceStream(QStringLiteral("widevine cert install ok=%1 err=%2")
                          .arg(certOk)
                          .arg(QString::fromStdString(certErr)));
        }
      }

      std::vector<uint8_t> challenge;
      std::string cdmErr;
      if (!cdm_->createLicenseRequest(pssh, &session->cdmSessionId, &challenge, &cdmErr)) {
        postIfCurrent([this, cdmErr] {
          setState(PlaybackState::Stopped);
          emit errorOccurred(QString::fromStdString(cdmErr));
        });
        return;
      }

      // What the web player sends first: the asset is named as
      // `data:;base64,<key uri payload>`, with no renewal header on a fresh
      // request. Apple's refusal statuses do not name the offending field, so a
      // refused license is retried with the other plausible id/uri pairs while
      // the same CDM challenge is reused. See WidevineLicense.h.
      const auto attempts = widevineLicenseAttempts(
          keyUri, pssh, resolvedSongId.toStdString(), songId.toStdString(),
          catalogId.toStdString(), requestWasLibrary, isLibraryItem);
      if (attempts.empty()) {
        cdm_->closeSession(session->cdmSessionId);
        const QString reason = QStringLiteral("Missing license ID for this track — playing preview.");
        if (fallbackToPreview(reason)) return;
        postIfCurrent([this, reason] {
          setState(PlaybackState::Stopped);
          emit errorOccurred(reason);
        });
        return;
      }
      // Extra variants are a bounded resource: once the session used them up,
      // each track still gets its primary request, never a retry storm.
      const bool allowRetries = licenseRetryBudget_.load(std::memory_order_relaxed) > 0;
      const int attemptCount = allowRetries ? static_cast<int>(attempts.size()) : 1;
      // The hint names the variant kind that worked last, not an index: the
      // attempt list differs per track, so an index would point at another
      // combination on the next title.
      int startIndex = 0;
      const int hintKind = licenseVariantHint_.load(std::memory_order_relaxed);
      // Search the whole list: with retries exhausted only the hinted variant
      // is sent, and it must not degrade to the first one.
      for (int i = 0; i < static_cast<int>(attempts.size()); ++i) {
        if (static_cast<int>(attempts[static_cast<size_t>(i)].kind) == hintKind) {
          startIndex = i;
          break;
        }
      }

      HttpResponse licResp;
      QJsonObject licJson;
      QString licB64;
      int licErrorCode = 0;
      int licStatus = 0;
      QString licMessage;
      bool licensed = false;
      int winningIndex = -1;
      int attemptsMade = 0;
      QString lastAdamId;
      for (int n = 0; n < attemptCount && !licensed; ++n) {
        const int index = (startIndex + n) % attemptCount;
        const LicenseAttempt& attempt = attempts[static_cast<size_t>(index)];
        licResp = HttpClient::postJson(
            licenseUrl.toStdString(),
            widevineLicenseBody(challenge, attempt.uri, attempt.adamId, attempt.isLibrary),
            headers, &cancel);
        ++attemptsMade;
        lastAdamId = QString::fromStdString(attempt.adamId);
        if (aborted()) {
          cdm_->closeSession(session->cdmSessionId);
          return;
        }

        licJson = QJsonDocument::fromJson(QByteArray::fromStdString(licResp.text())).object();
        licB64 = licJson.value(QStringLiteral("license")).toString();
        licErrorCode = licJson.value(QStringLiteral("errorCode")).toInt();
        licStatus = licJson.value(QStringLiteral("status")).toInt();
        licMessage = licJson.value(QStringLiteral("message")).toString();
        licensed = licResp.ok() && !licB64.isEmpty();
        traceStream(QStringLiteral(
                        "license attempt=%1/%2 kind=%3 adam=%4 library=%5 http=%6 status=%7 "
                        "error=%8 bytes=%9 body=%10")
                        .arg(n + 1)
                        .arg(attemptCount)
                        .arg(static_cast<int>(attempt.kind))
                        .arg(QString::fromStdString(attempt.adamId))
                        .arg(attempt.isLibrary)
                        .arg(licResp.statusCode)
                        .arg(licStatus)
                        .arg(licErrorCode)
                        .arg(licB64.size())
                        .arg(QString::fromStdString(licResp.text()).left(160)));
        if (licensed) {
          winningIndex = index;
          break;
        }
        if (attemptsMade > 1) {
          licenseRetryBudget_.fetch_sub(1, std::memory_order_relaxed);
        }
        // Rate limit or a CDM-level refusal: more requests would only dig deeper.
        if (licStatus == -1021 || licErrorCode == -42585) break;
      }

      if (!licensed) {
        const QString bodySnippet = QString::fromStdString(licResp.text()).simplified().left(160);
        QString reason = QStringLiteral("Widevine license rejected (HTTP %1")
                             .arg(licResp.statusCode);
        if (licStatus != 0) reason += QStringLiteral(", status %1").arg(licStatus);
        if (licErrorCode != 0) reason += QStringLiteral(", code %1").arg(licErrorCode);
        if (!licMessage.isEmpty()) reason += QStringLiteral(": %1").arg(licMessage);
        reason += QLatin1Char(')');
        // A refusal whose body carries no message is otherwise undiagnosable
        // without the debug trace.
        if (licErrorCode == 0 && licMessage.isEmpty() && !bodySnippet.isEmpty()) {
          reason += QStringLiteral(" — %1").arg(bodySnippet);
        }
        // The CDM build is the other known cause of refused Apple licenses
        // (4.10.3050.0 was broken), so name it in the only channel the user has.
        reason += QStringLiteral(" [%1 attempts, ID %2, PSSH %3, CDM %4]")
                      .arg(attemptsMade)
                      .arg(lastAdamId)
                      .arg(QString::fromLatin1(widevine.source))
                      .arg(QString::fromStdString(cdm_->cdmVersion()));
        cdm_->closeSession(session->cdmSessionId);
        // A refused license must not leave the user with silence: play the
        // preview and keep the reason visible.
        if (fallbackToPreview(reason)) return;
        postIfCurrent([this, reason] {
          setState(PlaybackState::Stopped);
          emit errorOccurred(reason);
        });
        return;
      }

      if (winningIndex >= 0) {
        // Start from the combination that worked for the rest of the session,
        // and give the retry budget back: a working endpoint earns variants.
        licenseVariantHint_.store(static_cast<int>(attempts[static_cast<size_t>(winningIndex)].kind),
                                  std::memory_order_relaxed);
        licenseRetryBudget_.store(12, std::memory_order_relaxed);
      }

      const QByteArray licBytes = QByteArray::fromBase64(licB64.toLatin1());
      const std::vector<uint8_t> licVec(
          reinterpret_cast<const uint8_t*>(licBytes.constData()),
          reinterpret_cast<const uint8_t*>(licBytes.constData()) + licBytes.size());
      traceStream(QStringLiteral("update session idlen=%1 license=%2B")
                      .arg(session->cdmSessionId.size())
                      .arg(licBytes.size()));
      if (!cdm_->updateSession(session->cdmSessionId, licVec, &cdmErr)) {
        cdm_->closeSession(session->cdmSessionId);
        if (fallbackToPreview(QString::fromStdString(cdmErr))) return;
        postIfCurrent([this, cdmErr] {
          setState(PlaybackState::Stopped);
          emit errorOccurred(QString::fromStdString(cdmErr));
        });
        return;
      }
      if (winningIndex >= 0) {
        session->needsLicense = true;
        session->licenseUrl = licenseUrl;
        session->licensePssh = pssh;
        session->licenseAttempt = attempts[static_cast<size_t>(winningIndex)];
      }
    }

    // Build segment timeline index & pre-allocate cache slots
    const size_t segCount = session->playlist.segments.size();
    session->decodedSegments.resize(segCount);
    session->segmentStartSec.reserve(segCount);
    double acc = 0.0;
    for (const auto& s : session->playlist.segments) {
      session->segmentStartSec.push_back(acc);
      acc += s.durationSec;
    }

    {
      std::lock_guard<std::mutex> lock(sessionMutex_);
      if (aborted()) return;
      activeSession_ = session;
    }

    const qint64 totalMs = static_cast<qint64>(session->playlist.totalDurationSec * 1000.0);
    // The lifecycle thread owns every pipeline change. Queue this start behind
    // the teardown that the click posted and wait for it here, in the worker:
    // setting up the pipeline on this thread while the lifecycle thread tears
    // the previous one down would race on gst_->pipeline.
    auto startedPromise = std::make_shared<std::promise<bool>>();
    auto started = startedPromise->get_future();
    postLifecycle([this, gen, session, startedPromise] {
      if (gen != generation_.load(std::memory_order_relaxed)) {
        startedPromise->set_value(false);
        return;
      }
      teardownPipeline();
      startedPromise->set_value(
          setupAacPipeline(session->initInfo.audioSpecificConfig, session->initInfo.sampleRate,
                           session->initInfo.channelCount));
    });
    if (!started.get()) {
      postIfCurrent([this] {
        setState(PlaybackState::Stopped);
        emit errorOccurred(QStringLiteral(
            "GStreamer/PipeWire failed to start audio output — please check your output device."));
      });
      return;
    }

    // `metadata.bitRate` is in kbit/s, while the variant bandwidth is in bit/s.
    const int effectiveBitRate = variantBandwidth > 0 ? variantBandwidth : selectedBitRate * 1000;
    const QString qualityLabel = qualityLabelForBandwidth(effectiveBitRate);
    // Do not claim Playing until the first decoded buffer reached the sink.
    // Setting it here made the spinner disappear while the segment was still
    // being fetched/decrypted, so a click looked like a silent pause. The
    // state flips in pushFramesForSegmentRange() when audio actually starts.
    postIfCurrent([this, totalMs, qualityLabel] {
      durationMs_.store(totalMs, std::memory_order_relaxed);
      setQualityLabel(qualityLabel);
      emit durationChanged(totalMs);
    });

    pushFramesForSegmentRange(session, 0, 0, gen, cancel);
  });
}

bool AudioPlayer::renewTrackLicense(const std::shared_ptr<TrackSession>& session,
                                    const QString& developerToken,
                                    const QString& musicUserToken,
                                    const std::atomic<bool>& cancel,
                                    std::string* errorOut) {
  auto setError = [errorOut](std::string message) {
    if (errorOut) *errorOut = std::move(message);
  };
  if (!cdmReady_ || !session || !session->needsLicense || session->licenseUrl.isEmpty() ||
      session->licensePssh.empty() || session->licenseAttempt.uri.empty() ||
      session->licenseAttempt.adamId.empty()) {
    setError("missing licence renewal data");
    return false;
  }
  if (cancel.load(std::memory_order_relaxed)) return false;

  std::string newSessionId;
  std::vector<uint8_t> challenge;
  std::string cdmErr;
  if (!cdm_->createLicenseRequest(session->licensePssh, &newSessionId, &challenge, &cdmErr)) {
    setError(cdmErr.empty() ? "CDM could not create a renewal session" : cdmErr);
    return false;
  }
  auto closeNewSession = [&]() {
    if (!newSessionId.empty()) {
      cdm_->closeSession(newSessionId);
      newSessionId.clear();
    }
  };
  if (cancel.load(std::memory_order_relaxed)) {
    closeNewSession();
    return false;
  }

  const std::string body =
      widevineLicenseBody(challenge, session->licenseAttempt.uri, session->licenseAttempt.adamId,
                          session->licenseAttempt.isLibrary);
  const auto headers = buildAppleHeaders(developerToken, musicUserToken);
  constexpr int kRenewalAttempts = 3;
  HttpResponse licResp;
  std::vector<uint8_t> licBytes;
  std::string licErr;
  bool licensed = false;
  for (int attempt = 1; attempt <= kRenewalAttempts; ++attempt) {
    if (cancel.load(std::memory_order_relaxed)) {
      closeNewSession();
      return false;
    }
    licResp = HttpClient::postJson(session->licenseUrl.toStdString(), body, headers, &cancel);
    if (cancel.load(std::memory_order_relaxed)) {
      closeNewSession();
      return false;
    }
    licensed =
        widevineLicenseBytesFromResponse(licResp.statusCode, licResp.text(), &licBytes, &licErr);
    if (licensed || attempt == kRenewalAttempts || !transientFetchFailure(licResp)) break;
    traceStream(QStringLiteral("licence renewal retry attempt=%1 http=%2")
                    .arg(attempt + 1)
                    .arg(licResp.statusCode));
    const int pauseMs = 400 * attempt;
    for (int waited = 0; waited < pauseMs && !cancel.load(std::memory_order_relaxed);
         waited += 100) {
      std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }
  }
  if (!licensed) {
    closeNewSession();
    if (!licResp.error.empty()) licErr += " (" + licResp.error + ")";
    setError(licErr);
    return false;
  }
  if (!cdm_->updateSession(newSessionId, licBytes, &cdmErr)) {
    closeNewSession();
    setError(cdmErr.empty() ? "CDM rejected the renewed licence" : cdmErr);
    return false;
  }
  if (cancel.load(std::memory_order_relaxed)) {
    closeNewSession();
    return false;
  }

  // Swap the session only while this track is still active. A concurrent track
  // switch snapshots and closes the current id under the same mutex, so the
  // new session is either installed or closed here, never leaked.
  std::string oldSessionId;
  bool installed = false;
  {
    std::lock_guard<std::mutex> lock(sessionMutex_);
    if (!cancel.load(std::memory_order_relaxed) && activeSession_ == session) {
      oldSessionId = session->cdmSessionId;
      session->cdmSessionId = newSessionId;
      installed = true;
    }
  }
  if (!installed) {
    closeNewSession();
    return false;
  }
  if (!oldSessionId.empty()) cdm_->closeSession(oldSessionId);
  traceStream(QStringLiteral("licence renewed old=%1 new=%2")
                  .arg(oldSessionId.size())
                  .arg(newSessionId.size()));
  return true;
}

void AudioPlayer::pushFramesForSegmentRange(std::shared_ptr<TrackSession> session,
                                            size_t startSeg,
                                            uint64_t seekPtsNs,
                                            uint64_t gen,
                                            const std::atomic<bool>& cancel) {
  auto aborted = [&]() {
    return cancel.load(std::memory_order_relaxed) ||
           gen != generation_.load(std::memory_order_relaxed);
  };
  auto fail = [this, gen, &aborted](const QString& reason) {
    // A track switch cancels the worker; its late decryption result must not
    // stop the track that already replaced it.
    if (aborted()) return;
    QMetaObject::invokeMethod(this, [this, gen, reason] {
      if (gen != generation_.load(std::memory_order_relaxed)) return;
      stopWithError(reason);
    }, Qt::QueuedConnection);
  };

  traceStream(QStringLiteral("push begin startSeg=%1 seekPts=%2").arg(startSeg).arg(seekPtsNs));
  // Do not flush yet. If the target segment still has to be fetched/decrypted,
  // the old audio keeps playing instead of leaving a second of silence; the
  // flush happens immediately before the first new buffer below. seekMs(0)
  // has startSeg 0 and seekPts 0, so the pending flag is the only thing that
  // distinguishes it from a normal initial start.
  bool pendingFlush = startSeg > 0 || seekPtsNs > 0 ||
                      seekPending_.load(std::memory_order_relaxed);

  for (size_t i = startSeg; i < session->playlist.segments.size(); ++i) {
    if (aborted()) return;

    std::vector<DecryptedAudioFrame> frames;
    {
      std::lock_guard<std::mutex> lock(session->segMutex);
      frames = session->decodedSegments[i];
    }

    if (frames.empty()) {
      const auto& seg = session->playlist.segments[i];
      traceStream(QStringLiteral("segment fetch start i=%1 url=%2").arg(i).arg(QString::fromStdString(seg.url)));
      // While this fetch runs the watchdog must not read a frozen position as
      // "dead output device": reset its baseline instead.
      struct FetchActiveGuard {
        std::atomic<bool>* flag;
        explicit FetchActiveGuard(std::atomic<bool>* f) : flag(f) {
          flag->store(true, std::memory_order_relaxed);
        }
        ~FetchActiveGuard() { flag->store(false, std::memory_order_relaxed); }
      } fetchActiveGuard(&segmentFetchActive_);
      HttpResponse segResp;
      // The queue holds about two minutes of audio, so a reconnect can be
      // waited out without the song ever going quiet. A first timeout used to
      // end the whole track; now only a run of failures does.
      constexpr int kSegmentAttempts = 4;
      for (int attempt = 1; attempt <= kSegmentAttempts; ++attempt) {
        segResp = HttpClient::get(seg.url, {}, &cancel, seg.hasByteRange, seg.byteOffset,
                                  seg.byteLength);
        traceStream(QStringLiteral("segment fetch done i=%1 attempt=%2 status=%3 bytes=%4 err=%5")
                        .arg(i).arg(attempt).arg(segResp.statusCode).arg(segResp.body.size())
                        .arg(QString::fromStdString(segResp.error)));
        if (aborted()) return;
        if (segResp.ok()) break;
        if (attempt == kSegmentAttempts || !transientFetchFailure(segResp)) break;
        // Wait in small slices so a track change aborts the retry promptly.
        const int pauseMs = 500 * attempt;
        for (int waited = 0; waited < pauseMs && !aborted(); waited += 100) {
          std::this_thread::sleep_for(std::chrono::milliseconds(100));
        }
        if (aborted()) return;
        traceStream(QStringLiteral("segment retry i=%1 attempt=%2").arg(i).arg(attempt + 1));
      }
      if (!segResp.ok()) {
        // Silence is not an acceptable error state: say why the segment is
        // missing instead of leaving the vinyl spinning.
        fail(QStringLiteral("Failed to load audio segment %1/%2 (HTTP %3%4).")
                 .arg(i + 1)
                 .arg(session->playlist.segments.size())
                 .arg(segResp.statusCode)
                 .arg(segResp.error.empty()
                          ? QString()
                          : QStringLiteral(" ") + QString::fromStdString(segResp.error)));
        return;
      }

      std::string decErr;
      bool keyMissing = false;
      traceStream(QStringLiteral("segment decrypt start i=%1").arg(i));
      bool decrypted = Mp4Decryptor::decryptMediaSegment(
          segResp.body.data(), segResp.body.size(), session->initInfo, *cdm_, &frames, &decErr,
          &cancel, &keyMissing);
      if (!decrypted && !aborted() && keyMissing && session->needsLicense) {
        // A long pause can outlive the Widevine licence. Its keys are then no
        // longer usable (kNoKey/status 2). Renew the same session's licence
        // and retry the downloaded segment so playback never restarts.
        traceStream(QStringLiteral("segment decrypt missing key i=%1 renewing licence").arg(i));
        QString devTok;
        QString userTok;
        snapshotCredentials(&devTok, &userTok);
        std::string renewErr;
        if (renewTrackLicense(session, devTok, userTok, cancel, &renewErr)) {
          decErr.clear();
          keyMissing = false;
          traceStream(QStringLiteral("segment decrypt retry i=%1 after licence renewal").arg(i));
          decrypted = Mp4Decryptor::decryptMediaSegment(
              segResp.body.data(), segResp.body.size(), session->initInfo, *cdm_, &frames,
              &decErr, &cancel, &keyMissing);
        } else if (!renewErr.empty()) {
          decErr = renewErr;
        }
      }
      if (!decrypted) {
        if (aborted()) return;
        traceStream(QStringLiteral("segment decrypt failed i=%1 err=%2").arg(i).arg(QString::fromStdString(decErr)));
        fail(QString::fromStdString(decErr));
        return;
      }
      traceStream(QStringLiteral("segment decrypt done i=%1 frames=%2").arg(i).arg(frames.size()));

      std::lock_guard<std::mutex> lock(session->segMutex);
      session->decodedSegments[i] = frames;
    }

    if (i < 2 && !frames.empty()) {
      traceStream(QStringLiteral("segment %1 frames=%2 firstPts=%3 dur=%4 lastPts=%5")
                      .arg(i)
                      .arg(frames.size())
                      .arg(frames.front().ptsNs)
                      .arg(frames.front().durationNs)
                      .arg(frames.back().ptsNs));
    }

    GstElement* appsrcRef = nullptr;
    {
      std::lock_guard<std::mutex> lock(gstMutex_);
      appsrcRef = gst_->appsrc ? GST_ELEMENT(gst_object_ref(gst_->appsrc)) : nullptr;
    }
    if (!appsrcRef) return;

    if (pendingFlush) {
      // The actual first PTS is the true zero for this segment. Using the
      // duration-derived segment start here made the sink wait through the
      // timestamp gap after a seek.
      if (!frames.empty()) seekPtsNs = frames.front().ptsNs;
      // The decoded frame PTS, not the EXTINF estimate, is the timeline the
      // audio will actually play. Rebase the UI clock to it at the same moment
      // as the flush, and keep the old pipeline's clock from overwriting the
      // target while the seek was still pending.
      const qint64 actualMs = static_cast<qint64>(seekPtsNs / 1000000ULL);
      seekBaseMs_.store(actualMs, std::memory_order_relaxed);
      lastPositionMs_.store(actualMs, std::memory_order_relaxed);
      emit positionChanged(actualMs);
      seekPending_.store(false, std::memory_order_relaxed);
      gst_element_send_event(appsrcRef, gst_event_new_flush_start());
      gst_element_send_event(appsrcRef, gst_event_new_flush_stop(TRUE));
      pendingFlush = false;
      traceStream(QStringLiteral("push flushed seekPts=%1 actualMs=%2")
                      .arg(seekPtsNs)
                      .arg(actualMs));
    }

    bool pushFailed = false;
    GstFlowReturn lastFlow = GST_FLOW_OK;
    for (const auto& f : frames) {
      if (aborted()) break;
      if (f.ptsNs + f.durationNs < seekPtsNs) continue;

      // Keep the queue near 4 MB: a whole track must not balloon in memory,
      // and cancel must be noticed between two buffers.
      while (gst_app_src_get_current_level_bytes(GST_APP_SRC(appsrcRef)) > 4u * 1024u * 1024u) {
        if (aborted()) break;
        std::this_thread::sleep_for(std::chrono::milliseconds(40));
      }
      if (aborted()) break;

      GstFlowReturn flow = GST_FLOW_ERROR;
      for (int attempt = 0; attempt < 300; ++attempt) {
        GstBuffer* buf = gst_buffer_new_allocate(nullptr, f.data.size(), nullptr);
        gst_buffer_fill(buf, 0, f.data.data(), f.data.size());
        GST_BUFFER_PTS(buf) = (f.ptsNs >= seekPtsNs) ? (f.ptsNs - seekPtsNs) : 0;
        GST_BUFFER_DURATION(buf) = f.durationNs;
        flow = gst_app_src_push_buffer(GST_APP_SRC(appsrcRef), buf);
        if (flow != GST_FLOW_FLUSHING) break;
        // Right after start the pipeline is still moving READY -> PAUSED and
        // appsrc refuses buffers for a moment. Retrying here is the difference
        // between a silent track and playback.
        if (aborted()) break;
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
      }
      if (flow != GST_FLOW_OK) {
        lastFlow = flow;
        if (!aborted()) pushFailed = true;
        break;
      }
      const uint64_t pushed = buffersPushed_.fetch_add(1, std::memory_order_relaxed);
      if (pushed < 3) {
        traceStream(QStringLiteral("push #%1 pts=%2 dur=%3 bytes=%4")
                        .arg(pushed)
                        .arg(f.ptsNs)
                        .arg(f.durationNs)
                        .arg(f.data.size()));
      }
      if (pushed == 0 && state_.load(std::memory_order_relaxed) == PlaybackState::Loading) {
        // The spinner stays up until the decoder has real audio to play, not
        // merely until the network requests finished.
        QMetaObject::invokeMethod(this, [this, gen] {
          if (gen != generation_.load(std::memory_order_relaxed)) return;
          if (state_.load(std::memory_order_relaxed) == PlaybackState::Loading) {
            setState(PlaybackState::Playing);
          }
        }, Qt::QueuedConnection);
      }
    }
    gst_object_unref(appsrcRef);

    if (pushFailed) {
      fail(QStringLiteral("GStreamer rejected audio buffers (code %1).")
               .arg(static_cast<int>(lastFlow)));
      return;
    }
    if (aborted()) return;
  }

  if (!aborted()) {
    std::lock_guard<std::mutex> lock(gstMutex_);
    if (gst_->appsrc) {
      gst_app_src_end_of_stream(GST_APP_SRC(gst_->appsrc));
      traceStream(QStringLiteral("eos queued after %1 buffers")
                      .arg(buffersPushed_.load(std::memory_order_relaxed)));
    }
  }
}

void AudioPlayer::playDirectUrl(const QString& url) {
  cancelWorker();
  startPreview(url);
}

void AudioPlayer::startPreview(const QString& url) {
  postLifecycle([this, url] { startPreviewOnLifecycle(url); });
}

void AudioPlayer::startPreviewOnLifecycle(const QString& url) {
  // A preview replaces the full track completely: without dropping the old
  // session, seekMs() would take the HLS branch and silently do nothing, and the
  // Widevine session would stay open until the next track. Close it outside the
  // lock: a decrypting old worker holds the CDM mutex, and the GUI must not wait
  // behind that close in a later playAppleTrack()/seekMs().
  std::string previousSession;
  {
    std::lock_guard<std::mutex> lock(sessionMutex_);
    if (activeSession_) previousSession = activeSession_->cdmSessionId;
    activeSession_.reset();
  }
  if (!previousSession.empty()) cdm_->closeSession(previousSession);
  teardownPipeline();
  seekBaseMs_.store(0, std::memory_order_relaxed);
  seekPending_.store(false, std::memory_order_relaxed);
  durationMs_.store(0, std::memory_order_relaxed);
  emit durationChanged(0);
  emit positionChanged(0);

  if (!setupUriPipeline(url)) {
    setState(PlaybackState::Stopped);
    emit errorOccurred(QStringLiteral("Failed to start direct audio pipeline."));
    return;
  }
  setState(PlaybackState::Playing);
}

bool AudioPlayer::setupAacPipeline(const std::vector<uint8_t>& audioSpecificConfig,
                                   uint32_t sampleRate,
                                   uint16_t channels) {
  ensureGstInit();
  // No lock here: the handles are assigned in one scoped block below, and the
  // state change must not run under gstMutex_ (the UI polls the pipeline).
  GstElement* pipeline = gst_pipeline_new("orchard-audio");
  GstElement* appsrc = gst_element_factory_make("appsrc", "src");
  GstElement* parse = gst_element_factory_make("aacparse", "parse");
  GstElement* dec = gst_element_factory_make("avdec_aac", "dec");
  if (!dec) dec = gst_element_factory_make("faad", "dec");
  GstElement* conv = gst_element_factory_make("audioconvert", "conv");
  GstElement* resamp = gst_element_factory_make("audioresample", "resamp");
  GstElement* eq = gst_element_factory_make("equalizer-10bands", "eq");
  GstElement* punch = gst_element_factory_make("audiodynamic", "punch");
  GstElement* fxCaps = gst_element_factory_make("capsfilter", "fx-caps");
  GstElement* vol = gst_element_factory_make("volume", "vol");
  GstElement* peakLimiter = createPeakLimiterElement();
  GstElement* sink = createPreferredAudioSink();

  if (!pipeline || !appsrc || !parse || !dec || !conv || !resamp || !fxCaps || !vol ||
      !peakLimiter || !sink) {
    if (pipeline) gst_object_unref(pipeline);
    if (appsrc) gst_object_unref(appsrc);
    if (parse) gst_object_unref(parse);
    if (dec) gst_object_unref(dec);
    if (conv) gst_object_unref(conv);
    if (resamp) gst_object_unref(resamp);
    if (eq) gst_object_unref(eq);
    if (punch) gst_object_unref(punch);
    if (fxCaps) gst_object_unref(fxCaps);
    if (vol) gst_object_unref(vol);
    if (peakLimiter) gst_object_unref(peakLimiter);
    if (sink) gst_object_unref(sink);
    return false;
  }

  // F32 is required even when Sound-FX is off: an S16 converter or equalizer
  // would clip boosted samples before the volume stage and the final limiter
  // can handle them. The cap also fixes the layout the built-in limiter needs.
  const bool useFx = eq && punch;
  if (!useFx) {
    if (eq) gst_object_unref(eq);
    if (punch) gst_object_unref(punch);
    eq = nullptr;
    punch = nullptr;
  }
  GstCaps* floatCaps = gst_caps_new_simple("audio/x-raw", "format", G_TYPE_STRING, "F32LE",
                                           "layout", G_TYPE_STRING, "interleaved", nullptr);
  g_object_set(fxCaps, "caps", floatCaps, nullptr);
  gst_caps_unref(floatCaps);

  traceStream(QStringLiteral("aac pipeline asc=%1B rate=%2 channels=%3 fx=%4")
                  .arg(audioSpecificConfig.size())
                  .arg(sampleRate)
                  .arg(channels)
                  .arg(useFx ? "on" : "off"));

  GstCaps* caps = gst_caps_new_simple(
      "audio/mpeg", "mpegversion", G_TYPE_INT, 4, "stream-format", G_TYPE_STRING, "raw",
      "rate", G_TYPE_INT, static_cast<int>(sampleRate > 0 ? sampleRate : 44100), "channels",
      G_TYPE_INT, static_cast<int>(channels > 0 ? channels : 2), nullptr);
  if (!audioSpecificConfig.empty()) {
    GstBuffer* codecBuf =
        gst_buffer_new_allocate(nullptr, audioSpecificConfig.size(), nullptr);
    gst_buffer_fill(codecBuf, 0, audioSpecificConfig.data(), audioSpecificConfig.size());
    gst_caps_set_simple(caps, "codec_data", GST_TYPE_BUFFER, codecBuf, nullptr);
    gst_buffer_unref(codecBuf);
  }

  // Keep about two minutes of encoded audio queued. The producer below waits
  // at 4 MB, so a smaller appsrc cap silently halved that headroom and let a
  // short network drop reach the speaker. 4 MB of AAC is cheap.
  g_object_set(appsrc, "caps", caps, "format", GST_FORMAT_TIME, "is-live", FALSE, "max-bytes",
               guint64(4 * 1024 * 1024), nullptr);
  gst_caps_unref(caps);

  applySoundFx(eq, punch, vol, bassBoost_.load(std::memory_order_relaxed),
               punchEnabled_.load(std::memory_order_relaxed), volume_.load(std::memory_order_relaxed));

  gst_bin_add_many(GST_BIN(pipeline), appsrc, parse, dec, conv, resamp, fxCaps, vol,
                   peakLimiter, sink, nullptr);
  if (useFx) {
    gst_bin_add(GST_BIN(pipeline), eq);
    gst_bin_add(GST_BIN(pipeline), punch);
  }
  std::vector<GstElement*> chain = {appsrc, parse, dec, conv, resamp, fxCaps};
  if (useFx) {
    chain.push_back(eq);
  }
  chain.push_back(vol);
  if (useFx) {
    chain.push_back(punch);
  }
  chain.push_back(peakLimiter);
  chain.push_back(sink);
  if (!linkChain(chain)) {
    gst_object_unref(pipeline);
    return false;
  }

  // Probe the decoder output side of the volume element: after the decoder (so
  // "no buffers" really means nothing was decoded), but before the volume (so a
  // muted app is not mistaken for a silent decode).
  decodeProbeAttached_.store(false, std::memory_order_relaxed);
  if (GstPad* probePad = gst_element_get_static_pad(vol, "sink")) {
    gst_pad_add_probe(probePad, GST_PAD_PROBE_TYPE_BUFFER, &inspectSinkBuffer, &decodeStats_,
                      nullptr);
    gst_object_unref(probePad);
    decodeProbeAttached_.store(true, std::memory_order_relaxed);
  }

  {
    std::lock_guard<std::mutex> lock(gstMutex_);
    gst_->pipeline = pipeline;
    gst_->appsrc = appsrc;
    gst_->volume = vol;
    gst_->equalizer = useFx ? eq : nullptr;
    gst_->punch = useFx ? punch : nullptr;
    gst_->isUriMode = false;
  }
  // Never hold the mutex across a state change: the UI polls the pipeline every
  // 120 ms and must not inherit a blocking sink start.
  const GstStateChangeReturn stateRet = gst_element_set_state(pipeline, GST_STATE_PLAYING);
  traceStream(QStringLiteral("pipeline sink=%1 state=%2")
                  .arg(QString::fromLatin1(GST_ELEMENT_NAME(sink)))
                  .arg(static_cast<int>(stateRet)));
  if (stateRet == GST_STATE_CHANGE_FAILURE) {
    // A sink that cannot open must be an error, not a silent "Playing".
    teardownPipeline();
    return false;
  }
  return true;
}

bool AudioPlayer::setupUriPipeline(const QString& uri) {
  ensureGstInit();
  GstElement* pipeline = gst_pipeline_new("orchard-preview");
  GstElement* src = gst_element_factory_make("uridecodebin", "src");
  GstElement* conv = gst_element_factory_make("audioconvert", "conv");
  GstElement* resamp = gst_element_factory_make("audioresample", "resamp");
  GstElement* eq = gst_element_factory_make("equalizer-10bands", "eq");
  GstElement* punch = gst_element_factory_make("audiodynamic", "punch");
  GstElement* fxCaps = gst_element_factory_make("capsfilter", "fx-caps");
  GstElement* vol = gst_element_factory_make("volume", "vol");
  GstElement* peakLimiter = createPeakLimiterElement();
  GstElement* sink = createPreferredAudioSink();

  if (!pipeline || !src || !conv || !resamp || !fxCaps || !vol || !peakLimiter || !sink) {
    if (pipeline) gst_object_unref(pipeline);
    if (src) gst_object_unref(src);
    if (conv) gst_object_unref(conv);
    if (resamp) gst_object_unref(resamp);
    if (eq) gst_object_unref(eq);
    if (punch) gst_object_unref(punch);
    if (fxCaps) gst_object_unref(fxCaps);
    if (vol) gst_object_unref(vol);
    if (peakLimiter) gst_object_unref(peakLimiter);
    if (sink) gst_object_unref(sink);
    return false;
  }

  const bool useFx = eq && punch;
  if (!useFx) {
    if (eq) gst_object_unref(eq);
    if (punch) gst_object_unref(punch);
    eq = nullptr;
    punch = nullptr;
  }
  GstCaps* floatCaps = gst_caps_new_simple("audio/x-raw", "format", G_TYPE_STRING, "F32LE",
                                           "layout", G_TYPE_STRING, "interleaved", nullptr);
  g_object_set(fxCaps, "caps", floatCaps, nullptr);
  gst_caps_unref(floatCaps);

  g_object_set(src, "uri", uri.toUtf8().constData(), nullptr);
  applySoundFx(eq, punch, vol, bassBoost_.load(std::memory_order_relaxed),
               punchEnabled_.load(std::memory_order_relaxed), volume_.load(std::memory_order_relaxed));

  gst_bin_add_many(GST_BIN(pipeline), src, conv, resamp, fxCaps, vol, peakLimiter, sink,
                   nullptr);
  if (useFx) {
    gst_bin_add(GST_BIN(pipeline), eq);
    gst_bin_add(GST_BIN(pipeline), punch);
  }
  std::vector<GstElement*> chain = {conv, resamp, fxCaps};
  if (useFx) {
    chain.push_back(eq);
  }
  chain.push_back(vol);
  if (useFx) {
    chain.push_back(punch);
  }
  chain.push_back(peakLimiter);
  chain.push_back(sink);
  if (!linkChain(chain)) {
    gst_object_unref(pipeline);
    return false;
  }

  g_signal_connect(src, "pad-added",
                   G_CALLBACK(+[](GstElement*, GstPad* newPad, gpointer data) {
                     auto* target = static_cast<GstElement*>(data);
                     GstPad* sinkPad = gst_element_get_static_pad(target, "sink");
                     if (!gst_pad_is_linked(sinkPad)) {
                       gst_pad_link(newPad, sinkPad);
                     }
                     gst_object_unref(sinkPad);
                   }),
                   conv);

  {
    std::lock_guard<std::mutex> lock(gstMutex_);
    gst_->pipeline = pipeline;
    gst_->appsrc = nullptr;
    gst_->volume = vol;
    gst_->equalizer = useFx ? eq : nullptr;
    gst_->punch = useFx ? punch : nullptr;
    gst_->isUriMode = true;
  }
  const GstStateChangeReturn stateRet = gst_element_set_state(pipeline, GST_STATE_PLAYING);
  traceStream(QStringLiteral("preview sink=%1 state=%2")
                  .arg(QString::fromLatin1(GST_ELEMENT_NAME(sink)))
                  .arg(static_cast<int>(stateRet)));
  if (stateRet == GST_STATE_CHANGE_FAILURE) {
    teardownPipeline();
    return false;
  }
  return true;
}

void AudioPlayer::teardownPipeline() {
  GstElement* pipeline = nullptr;
  {
    std::lock_guard<std::mutex> lock(gstMutex_);
    pipeline = gst_->pipeline;
    gst_->pipeline = nullptr;
    gst_->appsrc = nullptr;
    gst_->volume = nullptr;
    gst_->equalizer = nullptr;
    gst_->punch = nullptr;
  }
  if (!pipeline) return;
  decodeProbeAttached_.store(false, std::memory_order_relaxed);
  // Synchronous on purpose: a device must never be opened by the next pipeline
  // while the previous sink is still shutting down. Only the mutex is released
  // here, so the running worker cannot be blocked behind this call.
  const auto started = std::chrono::steady_clock::now();
  gst_element_set_state(pipeline, GST_STATE_NULL);
  gst_object_unref(pipeline);
  const auto elapsedMs = std::chrono::duration_cast<std::chrono::milliseconds>(
                             std::chrono::steady_clock::now() - started)
                             .count();
  if (elapsedMs > 500) {
    traceStream(QStringLiteral("pipeline teardown took %1 ms").arg(elapsedMs));
  }
}

void AudioPlayer::pause() {
  if (state_.load(std::memory_order_relaxed) != PlaybackState::Playing) return;
  // The state change runs on the lifecycle thread: a sink that is slow to
  // pause must not freeze the button.
  postLifecycle([this] {
    GstElement* pipeline = nullptr;
    {
      std::lock_guard<std::mutex> lock(gstMutex_);
      if (gst_->pipeline) pipeline = GST_ELEMENT(gst_object_ref(gst_->pipeline));
    }
    if (!pipeline) return;
    gst_element_set_state(pipeline, GST_STATE_PAUSED);
    gst_object_unref(pipeline);
  });
  setState(PlaybackState::Paused);
}

void AudioPlayer::resume() {
  if (state_.load(std::memory_order_relaxed) != PlaybackState::Paused) return;
  postLifecycle([this] {
    GstElement* pipeline = nullptr;
    {
      std::lock_guard<std::mutex> lock(gstMutex_);
      if (gst_->pipeline) pipeline = GST_ELEMENT(gst_object_ref(gst_->pipeline));
    }
    if (!pipeline) return;
    gst_element_set_state(pipeline, GST_STATE_PLAYING);
    gst_object_unref(pipeline);
  });
  setState(PlaybackState::Playing);
}

void AudioPlayer::togglePlayPause() {
  if (state_.load(std::memory_order_relaxed) == PlaybackState::Playing) {
    pause();
  } else if (state_.load(std::memory_order_relaxed) == PlaybackState::Paused) {
    resume();
  }
}

void AudioPlayer::stop() {
  cancelWorker();
  postLifecycle([this] { teardownPipeline(); });
  seekBaseMs_.store(0, std::memory_order_relaxed);
  seekPending_.store(false, std::memory_order_relaxed);
  lastPositionMs_.store(0, std::memory_order_relaxed);
  emit positionChanged(0);
  setState(PlaybackState::Stopped);
}

void AudioPlayer::seekMs(qint64 positionMs) {
  std::shared_ptr<TrackSession> session;
  {
    std::lock_guard<std::mutex> lock(sessionMutex_);
    session = activeSession_;
  }

  if (!session) {
    seekPending_.store(false, std::memory_order_relaxed);
    lastPositionMs_.store(positionMs, std::memory_order_relaxed);
    // A seek on a live sink can block while it flushes; run it on the
    // lifecycle thread so the timeline stays fluid.
    postLifecycle([this, positionMs] {
      GstElement* pipeline = nullptr;
      {
        std::lock_guard<std::mutex> lock(gstMutex_);
        if (gst_->pipeline && gst_->isUriMode) {
          pipeline = GST_ELEMENT(gst_object_ref(gst_->pipeline));
        }
      }
      if (!pipeline) return;
      gst_element_seek_simple(pipeline, GST_FORMAT_TIME,
                              static_cast<GstSeekFlags>(GST_SEEK_FLAG_FLUSH |
                                                        GST_SEEK_FLAG_KEY_UNIT),
                              positionMs * GST_MSECOND);
      gst_object_unref(pipeline);
    });
    return;
  }

  cancelWorker();

  const double targetSec = std::max(0.0, static_cast<double>(positionMs) / 1000.0);
  size_t targetSeg = 0;
  for (size_t i = 0; i < session->segmentStartSec.size(); ++i) {
    if (session->segmentStartSec[i] <= targetSec) targetSeg = i;
  }

  const qint64 clampedMs = static_cast<qint64>(session->segmentStartSec[targetSeg] * 1000.0);
  // Keep the requested position visible while the old audio is still playing,
  // but do not use the playlist estimate as the clock base: the first decoded
  // frame's PTS may be several seconds away from it. The worker rebases when
  // the target segment is ready.
  seekPending_.store(true, std::memory_order_relaxed);
  lastPositionMs_.store(positionMs, std::memory_order_relaxed);

  // The flush is sent by the worker before its first buffer: a flush queued
  // from here could run after the first new buffer and cut it away.

  const uint64_t seekPtsNs = static_cast<uint64_t>(clampedMs) * 1000000ULL;
  emit positionChanged(positionMs);
  traceStream(QStringLiteral("seek request ms=%1 seg=%2 clamped=%3").arg(positionMs).arg(targetSeg).arg(clampedMs));
  startWorker([this, session, targetSeg, seekPtsNs](uint64_t gen, const std::atomic<bool>& cancel) {
    pushFramesForSegmentRange(session, targetSeg, seekPtsNs, gen, cancel);
  });
}

QString AudioPlayer::qualityLabel() const {
  std::lock_guard<std::mutex> lock(labelMutex_);
  return qualityLabel_;
}

void AudioPlayer::setQualityLabel(const QString& label) {
  {
    std::lock_guard<std::mutex> lock(labelMutex_);
    qualityLabel_ = label;
  }
  emit qualityChanged(label);
}

void AudioPlayer::setVolume(double volume01) {
  volume_.store(std::clamp(volume01, 0.0, 1.0), std::memory_order_relaxed);
  postLifecycle([this] {
    GstElement* volume = nullptr;
    bool hasEq = false;
    bool hasPunch = false;
    {
      std::lock_guard<std::mutex> lock(gstMutex_);
      if (gst_->volume) volume = GST_ELEMENT(gst_object_ref(gst_->volume));
      hasEq = gst_->equalizer != nullptr;
      hasPunch = gst_->punch != nullptr;
    }
    if (!volume) return;
    // Keep the Sound-FX headroom/make-up even while the user moves the slider.
    const double effective =
        soundFxVolume(volume_.load(std::memory_order_relaxed),
                      hasEq ? bassBoost_.load(std::memory_order_relaxed) : 0.0,
                      hasPunch && punchEnabled_.load(std::memory_order_relaxed));
    g_object_set(volume, "volume", effective, nullptr);
    gst_object_unref(volume);
  });
}

void AudioPlayer::setBassBoost(double amount01) {
  bassBoost_.store(std::clamp(amount01, 0.0, 1.0), std::memory_order_relaxed);
  applySoundFxToPipeline();
}

void AudioPlayer::setPunchEnabled(bool enabled) {
  punchEnabled_.store(enabled, std::memory_order_relaxed);
  applySoundFxToPipeline();
}

void AudioPlayer::applySoundFxToPipeline() {
  if (soundFxJobQueued_.exchange(true, std::memory_order_relaxed)) return;
  postLifecycle([this] {
    // Clear before reading the atomics: a value that changes during this job
    // then queues the next one instead of being lost.
    soundFxJobQueued_.store(false, std::memory_order_relaxed);
    GstElement* eq = nullptr;
    GstElement* punch = nullptr;
    GstElement* volume = nullptr;
    {
      std::lock_guard<std::mutex> lock(gstMutex_);
      if (gst_->equalizer) eq = GST_ELEMENT(gst_object_ref(gst_->equalizer));
      if (gst_->punch) punch = GST_ELEMENT(gst_object_ref(gst_->punch));
      if (gst_->volume) volume = GST_ELEMENT(gst_object_ref(gst_->volume));
    }
    if (!eq && !punch && !volume) return;
    applySoundFx(eq, punch, volume, bassBoost_.load(std::memory_order_relaxed),
                 punchEnabled_.load(std::memory_order_relaxed),
                 volume_.load(std::memory_order_relaxed));
    if (eq) gst_object_unref(eq);
    if (punch) gst_object_unref(punch);
    if (volume) gst_object_unref(volume);
  });
}

qint64 AudioPlayer::queryPositionMs() const {
  GstElement* pipeline = nullptr;
  {
    std::lock_guard<std::mutex> lock(const_cast<std::mutex&>(gstMutex_));
    if (!gst_->pipeline) return seekBaseMs_.load(std::memory_order_relaxed);
    pipeline = GST_ELEMENT(gst_object_ref(gst_->pipeline));
  }
  // Query outside the lock: a sink that is slow to answer must not stall the
  // lifecycle poll behind the mutex.
  gint64 pos = 0;
  qint64 result = seekBaseMs_.load(std::memory_order_relaxed);
  if (gst_element_query_position(pipeline, GST_FORMAT_TIME, &pos) && pos >= 0) {
    result += pos / GST_MSECOND;
  }
  gst_object_unref(pipeline);
  return result;
}

void AudioPlayer::fallBackFromDecoder(const QString& reason) {
  QString preview;
  {
    std::lock_guard<std::mutex> lock(sessionMutex_);
    preview = fallbackPreviewUrl_;
  }
  stopWithError(reason);
  if (preview.isEmpty()) return;
  setQualityLabel(QStringLiteral("Preview"));
  // stopWithError() already invalidates the worker; no extra join is needed.
  startPreview(preview);
}

void AudioPlayer::stopWithError(const QString& reason) {
  // Called from the UI thread or from the lifecycle thread. The teardown is
  // queued (and runs in place on the lifecycle thread) so a wedged sink cannot
  // freeze the window; the state and message change right away.
  cancelWorker();
  postLifecycle([this] { teardownPipeline(); });
  setState(PlaybackState::Stopped);
  emit errorOccurred(reason);
}

void AudioPlayer::pollOnce() {
  if (!polling_.load(std::memory_order_relaxed)) return;
  // A poll can start just before a click replaces the track; every state change
  // below must belong to the generation whose pipeline produced it, or an old
  // EOS/error would stop the new track.
  const uint64_t gen = generation_.load(std::memory_order_relaxed);
  const auto stale = [this, gen] {
    return gen != generation_.load(std::memory_order_relaxed);
  };

  GstElement* busOwner = nullptr;
  bool uriMode = false;
  {
    std::lock_guard<std::mutex> lock(gstMutex_);
    if (!gst_->pipeline || stale()) return;
    busOwner = GST_ELEMENT(gst_object_ref(gst_->pipeline));
    uriMode = gst_->isUriMode;
  }

  if (uriMode && durationMs_.load(std::memory_order_relaxed) <= 0) {
    gint64 dur = 0;
    if (gst_element_query_duration(busOwner, GST_FORMAT_TIME, &dur) && dur > 0 &&
        !stale()) {
      runIfCurrent(gen, [this, dur] {
        durationMs_.store(dur / GST_MSECOND, std::memory_order_relaxed);
        emit durationChanged(durationMs_.load(std::memory_order_relaxed));
      });
    }
  }
  if (stale()) {
    gst_object_unref(busOwner);
    return;
  }

  if (state_.load(std::memory_order_relaxed) == PlaybackState::Playing) {
    const qint64 pos = queryPositionMs();
    if (stale()) {
      gst_object_unref(busOwner);
      return;
    }
    // During a deferred seek the old pipeline still supplies this POSITION.
    // It must not overwrite the target the user just selected; the producer
    // rebases once the new target segment is ready.
    if (!seekPending_.load(std::memory_order_relaxed)) {
      runIfCurrent(gen, [this, pos] {
        lastPositionMs_.store(pos, std::memory_order_relaxed);
        emit positionChanged(pos);
      });
    }

    // Pushed AAC is not proof of audible audio: a decoder that rejects every
    // frame leaves the sink running on its clock (progress moves) while the
    // speaker stays silent. Catch both "nothing decoded" and "only silence".
    if (!uriMode && !decodeFallbackDone_.load(std::memory_order_relaxed) &&
        decodeProbeAttached_.load(std::memory_order_relaxed) &&
        buffersPushed_.load(std::memory_order_relaxed) > 0) {
      const auto now = std::chrono::steady_clock::now();
      if (decodeSince_.load(std::memory_order_relaxed) ==
          std::chrono::steady_clock::time_point{}) {
        decodeSince_.store(now, std::memory_order_relaxed);
      }
      const auto waitedMs = std::chrono::duration_cast<std::chrono::milliseconds>(
                                now - decodeSince_.load(std::memory_order_relaxed))
                                .count();
      const uint64_t decoded = decodeStats_.buffers.load(std::memory_order_relaxed);
      const uint64_t inspectedNs = decodeStats_.inspectedNs.load(std::memory_order_relaxed);
      const uint64_t silentNs = decodeStats_.silentNs.load(std::memory_order_relaxed);
      QString reason;
      if (waitedMs > 5000 && decoded == 0) {
        reason = QStringLiteral(
            "Decoder produced no audio (AAC/decryption) — playing preview.");
      } else if (inspectedNs >= 8000000000ULL && silentNs >= inspectedNs) {
        reason = QStringLiteral(
            "Decoder produced only silence (AAC/decryption) — playing preview.");
      }
      if (!reason.isEmpty()) {
        decodeFallbackDone_.store(true, std::memory_order_relaxed);
        gst_object_unref(busOwner);
        // Queue the fallback on the GUI thread; it tears down and starts a
        // preview, which must not run while holding the generation lock.
        QMetaObject::invokeMethod(this, [this, gen, reason] {
          if (gen != generation_.load(std::memory_order_relaxed)) return;
          fallBackFromDecoder(reason);
        }, Qt::QueuedConnection);
        return;
      }
    }
    // A pipeline can be "PLAYING" while its clock never moves (no device, dead
    // sink). Stop pretending to play and say so instead of spinning forever.
    // A preview (uri mode) only provides evidence once its duration is known.
    {
      const auto now = std::chrono::steady_clock::now();
      const bool evidence =
          uriMode ? durationMs_.load(std::memory_order_relaxed) > 0
                  : buffersPushed_.load(std::memory_order_relaxed) > 0;
      // A segment fetch (or the deferred seek that waits for it) legitimately
      // holds the position still. Blaming the output device then was the
      // wrong diagnosis, and stopping was the wrong reaction.
      const bool waitingForAudio =
          segmentFetchActive_.load(std::memory_order_relaxed) ||
          seekPending_.load(std::memory_order_relaxed);
      if (!evidence || waitingForAudio) {
        watchdogPosMs_.store(-1, std::memory_order_relaxed);
        watchdogSince_.store(now, std::memory_order_relaxed);
        watchdogReported_.store(false, std::memory_order_relaxed);
      } else if (pos != watchdogPosMs_.load(std::memory_order_relaxed)) {
        watchdogPosMs_.store(pos, std::memory_order_relaxed);
        watchdogSince_.store(now, std::memory_order_relaxed);
        watchdogReported_.store(false, std::memory_order_relaxed);
      } else if (!watchdogReported_.load(std::memory_order_relaxed) &&
                 std::chrono::duration_cast<std::chrono::milliseconds>(
                     now - watchdogSince_.load(std::memory_order_relaxed))
                         .count() > 8000) {
        watchdogReported_.store(true, std::memory_order_relaxed);
        gst_object_unref(busOwner);
        QMetaObject::invokeMethod(this, [this, gen] {
          if (gen != generation_.load(std::memory_order_relaxed)) return;
          stopWithError(QStringLiteral(
              "Audio output produced no sound (GStreamer/PipeWire) — please check your output device."));
        }, Qt::QueuedConnection);
        return;
      }
    }
  }

  GstBus* bus = gst_element_get_bus(busOwner);
  while (GstMessage* msg = gst_bus_pop(bus)) {
    if (stale()) {
      gst_message_unref(msg);
      gst_object_unref(bus);
      gst_object_unref(busOwner);
      return;
    }
    const GstMessageType type = GST_MESSAGE_TYPE(msg);
    if (type == GST_MESSAGE_EOS) {
      gst_message_unref(msg);
      gst_object_unref(bus);
      gst_object_unref(busOwner);
      runIfCurrent(gen, [this] {
        setState(PlaybackState::Stopped);
        emit trackFinished();
      });
      return;
    }
    if (type == GST_MESSAGE_WARNING) {
      GError* err = nullptr;
      gchar* debug = nullptr;
      gst_message_parse_warning(msg, &err, &debug);
      traceStream(QStringLiteral("gst warning: %1 (%2)")
                      .arg(err ? QString::fromUtf8(err->message) : QString())
                      .arg(debug ? QString::fromUtf8(debug) : QString()));
      if (err) g_error_free(err);
      g_free(debug);
    }
    if (type == GST_MESSAGE_ERROR) {
      GError* err = nullptr;
      gst_message_parse_error(msg, &err, nullptr);
      const QString msgStr = err ? QString::fromUtf8(err->message) : QStringLiteral("Audio error");
      if (err) g_error_free(err);
      gst_message_unref(msg);
      gst_object_unref(bus);
      gst_object_unref(busOwner);
      runIfCurrent(gen, [this, msgStr] {
        setState(PlaybackState::Stopped);
        emit errorOccurred(msgStr);
      });
      return;
    }
    gst_message_unref(msg);
  }

  gst_object_unref(bus);
  gst_object_unref(busOwner);
}

void AudioPlayer::startLifecycle() {
  lifecycle_ = std::thread([this] {
    lifecycleId_.store(std::this_thread::get_id(), std::memory_order_relaxed);
    for (;;) {
      std::function<void()> job;
      {
        std::unique_lock<std::mutex> lock(lifecycleMutex_);
        lifecycleCv_.wait_for(lock, std::chrono::milliseconds(120), [this] {
          return lifecycleStop_ || !lifecycleJobs_.empty();
        });
        if (lifecycleStop_ && lifecycleJobs_.empty()) break;
        if (!lifecycleJobs_.empty()) {
          job = std::move(lifecycleJobs_.front());
          lifecycleJobs_.pop_front();
        }
      }
      if (job) {
        job();
        continue;
      }
      if (polling_.load(std::memory_order_relaxed)) pollOnce();
    }
    {
      std::lock_guard<std::mutex> lock(lifecycleDoneMutex_);
      lifecycleDone_ = true;
    }
    lifecycleDoneCv_.notify_all();
  });
}

bool AudioPlayer::onLifecycleThread() const {
  return std::this_thread::get_id() ==
         lifecycleId_.load(std::memory_order_relaxed);
}

void AudioPlayer::postLifecycle(std::function<void()> job) {
  {
    std::lock_guard<std::mutex> lock(lifecycleMutex_);
    if (lifecycleStop_) return;
  }
  // Re-entrant: a job posted from the lifecycle thread (a fallback or a stop
  // that runs inside the poll) must not queue behind itself.
  if (onLifecycleThread()) {
    job();
    return;
  }
  {
    std::lock_guard<std::mutex> lock(lifecycleMutex_);
    if (lifecycleStop_) return;
    lifecycleJobs_.push_back(std::move(job));
  }
  lifecycleCv_.notify_one();
}

}  // namespace orchard

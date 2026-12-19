#pragma once

#include <QObject>
#include <QString>

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>

namespace orchard {

class WidevineCdmHost;

/**
 * Native Apple Music audio engine combining Widevine CDM decryption and
 * a GStreamer -> PipeWire playback pipeline (`appsrc -> aacparse -> avdec_aac -> pipewiresink`).
 */
class AudioPlayer final : public QObject {
  Q_OBJECT

 public:
  enum class PlaybackState { Stopped, Loading, Playing, Paused };
  Q_ENUM(PlaybackState)

  explicit AudioPlayer(QObject* parent = nullptr);
  ~AudioPlayer() override;

  void setCredentials(const QString& developerToken, const QString& musicUserToken);

  /// Plays an Apple Music song (full DRM track when signed in) or a direct unencrypted preview URL.
  void playAppleTrack(const QString& songId,
                      const QString& catalogId,
                      bool isLibraryItem,
                      const QString& fallbackPreviewUrl = {});

  /// Warms the next queue item off the GUI thread. The prepared CDM session,
  /// decoded first segment and licence are reused by playAppleTrack(), so a
  /// following track starts without another webPlayback/licence round trip.
  void prefetchAppleTrack(const QString& songId,
                          const QString& catalogId,
                          bool isLibraryItem,
                          const QString& fallbackPreviewUrl = {});

  void playDirectUrl(const QString& url);
  void pause();
  void resume();
  void togglePlayPause();
  void stop();
  void seekMs(qint64 positionMs);
  void setVolume(double volume01);
  /// 0 = neutral, 1 = full bass boost. Live-adjustable; the pipeline adds
  /// headroom so the low bands cannot simply clip the output.
  void setBassBoost(double amount01);
  /// Enables a soft-knee compressor after the EQ for a denser, punchier sound.
  void setPunchEnabled(bool enabled);
  /// Stops polling and the lifecycle queue before QML/process teardown; no join.
  void prepareForExit();

  PlaybackState state() const { return state_.load(std::memory_order_relaxed); }
  qint64 positionMs() const { return lastPositionMs_.load(std::memory_order_relaxed); }
  qint64 durationMs() const { return durationMs_.load(std::memory_order_relaxed); }
  double volume() const { return volume_.load(std::memory_order_relaxed); }
  double bassBoost() const { return bassBoost_.load(std::memory_order_relaxed); }
  bool punchEnabled() const { return punchEnabled_.load(std::memory_order_relaxed); }
  /// True when equalizer-10bands, audiodynamic and capsfilter are all present.
  /// Without the full chain playback stays neutral; the built-in safety
  /// limiter still protects the output.
  bool hasSoundFx() const;
  /// True once the background plugin probe has a definitive answer.
  bool soundFxProbed() const;
  /// Waits for the background GStreamer probe. Used by tests and diagnostics;
  /// the GUI intentionally never blocks on it.
  bool waitForSoundFx(int timeoutMs = 5000) const;
  QString qualityLabel() const;
  bool hasWidevineCdm() const;

  /// License request shape that worked last (-1: not known yet). Persisting it
  /// lets the first track after a restart skip refused variants.
  int licenseVariantHint() const { return licenseVariantHint_.load(std::memory_order_relaxed); }
  void setLicenseVariantHint(int kind) {
    if (kind >= -1) licenseVariantHint_.store(kind, std::memory_order_relaxed);
  }

 signals:
  void stateChanged(orchard::AudioPlayer::PlaybackState state);
  void positionChanged(qint64 positionMs);
  void durationChanged(qint64 durationMs);
  void qualityChanged(const QString& quality);
  void trackFinished();
  void errorOccurred(const QString& message);
  /// Emitted once the GStreamer plugin probe finishes. Audio output does not
  /// depend on this signal; it only lets the settings UI enable effects.
  void soundFxAvailabilityChanged(bool available);

 public:
  /// Buffers that actually reached the audio sink, and how many of the first
  /// few carried digital silence. A clock that runs while nothing is decoded is
  /// the "progress moves, no sound" failure, so it is measured instead of
  /// guessed.
  struct DecodeStats {
    std::atomic<uint64_t> buffers{0};
    std::atomic<uint64_t> inspectedNs{0};
    std::atomic<uint64_t> silentNs{0};
  };

 private:
  struct TrackSession;
  struct PreparedTrack;

  void cancelPrefetch();
  void clearPreparedTrack();
  void startWorker(std::function<void(uint64_t gen, const std::atomic<bool>& cancel)> task);
  void cancelWorker();
  void startLifecycle();
  /// Runs a pipeline/state job on the audio lifecycle thread; the GUI thread
  /// must never call GStreamer, a wedged sink would freeze the window.
  void postLifecycle(std::function<void()> job);
  /// Applies the current atomic Sound-FX settings to the live pipeline on the
  /// lifecycle thread. A missing pipeline is fine: setup picks the values up.
  void applySoundFxToPipeline();
  bool onLifecycleThread() const;
  void pollOnce();
  void setState(PlaybackState s);
  void setQualityLabel(const QString& label);
  void snapshotCredentials(QString* developerToken, QString* musicUserToken) const;
  /// Replaces an expired CDM session with a freshly licensed one using the
  /// stored licence request, so playback resumes without a track restart.
  bool renewTrackLicense(const std::shared_ptr<TrackSession>& session,
                         const QString& developerToken,
                         const QString& musicUserToken,
                         const std::atomic<bool>& cancel,
                         std::string* errorOut);
  bool setupAacPipeline(const std::vector<uint8_t>& audioSpecificConfig,
                        uint32_t sampleRate,
                        uint16_t channels);
  bool setupUriPipeline(const QString& uri);
  /// Starts a preview/direct stream without joining a running worker: used by
  /// the decode fallback, which must not block the UI on a cancelled request.
  /// Also closes the full-track CDM session so seeking targets the preview.
  void startPreview(const QString& uri);
  void startPreviewOnLifecycle(const QString& uri);
  void teardownPipeline();
  /// Stops sound, playback state and worker together, then reports why. Every
  /// failure while audio may already be queued goes through here so the UI and
  /// the speaker never disagree.
  void stopWithError(const QString& reason);
  /// Stops a pipeline that produces no audible PCM and, when a preview URL is
  /// known, starts the preview so the user hears sound instead of silence.
  void fallBackFromDecoder(const QString& reason);
  qint64 queryPositionMs() const;
  void pushFramesForSegmentRange(std::shared_ptr<TrackSession> session,
                                 size_t startSeg,
                                 uint64_t seekPtsNs,
                                 uint64_t gen,
                                 const std::atomic<bool>& cancel);

  /// Written on the GUI thread by setCredentials(), read by playback workers
  /// when they must renew an expired licence.
  mutable std::mutex credentialsMutex_;
  QString developerToken_;
  QString musicUserToken_;
  std::atomic<PlaybackState> state_{PlaybackState::Stopped};
  std::atomic<qint64> durationMs_{0};
  std::atomic<qint64> seekBaseMs_{0};
  /// While the old pipeline is still audible during a deferred seek, its clock
  /// must not overwrite the target position in the UI.
  std::atomic<bool> seekPending_{false};
  std::atomic<double> volume_{0.85};
  std::atomic<double> bassBoost_{0.0};
  std::atomic<bool> punchEnabled_{false};
  /// A drag emits many values; one queued lifecycle job is enough because it
  /// reads the latest atomics when it runs.
  std::atomic<bool> soundFxJobQueued_{false};
  std::atomic<qint64> lastPositionMs_{0};
  mutable std::mutex labelMutex_;
  QString qualityLabel_ = QStringLiteral("AAC");

  std::unique_ptr<WidevineCdmHost> cdm_;
  std::string cdmStorageDir_;
  bool cdmReady_ = false;

  std::mutex sessionMutex_;
  std::shared_ptr<TrackSession> activeSession_;

  /// One next-track warm-up slot. It owns a licensed CDM session, so it must
  /// be closed explicitly when a different track is chosen.
  std::mutex preparedMutex_;
  std::shared_ptr<PreparedTrack> preparedTrack_;
  std::atomic<uint64_t> prefetchGeneration_{0};
  std::atomic<bool> prefetchBusy_{false};
  std::shared_ptr<std::atomic<bool>> prefetchCancelToken_;
  std::thread prefetchWorker_;

  /// Apple's service certificate is stable for the session but currently
  /// fetched for every track. Cache it by URL; a failed/unavailable fetch is
  /// retried on the next track.
  std::mutex certMutex_;
  std::string certCacheUrl_;
  std::vector<uint8_t> certCacheBytes_;
  bool certInstalled_ = false;

  struct GstHandles;
  std::unique_ptr<GstHandles> gst_;
  std::mutex gstMutex_;

  std::atomic<uint64_t> generation_{0};
  /// Serializes a generation bump with a poll action that must not land on the
  /// track replacing it. Recursive because stopWithError() bumps it from a job.
  mutable std::recursive_mutex generationMutex_;
  bool runIfCurrent(uint64_t gen, std::function<void()> fn);
  /// One cancel token per worker: a worker that is left running must keep
  /// seeing its own cancellation, so the flag cannot be shared and reset by
  /// the next track.
  std::shared_ptr<std::atomic<bool>> cancelToken_;
  /// License-request variant kind that worked last (-1: still the web player's one).
  std::atomic<int> licenseVariantHint_{-1};
  /// Remaining extra license requests this session. Every refused variant costs
  /// one; at zero only the primary request is attempted per track, so a
  /// systematic refusal cannot retry every track against Apple's rate-limited
  /// endpoint. The first attempt of a track is never skipped.
  std::atomic<int> licenseRetryBudget_{12};
  /// A pipeline that is PLAYING but whose audio clock never advances is silent:
  /// report it instead of leaving the vinyl spinning forever. The watchdog only
  /// fires once the worker really handed audio to the pipeline.
  std::atomic<uint64_t> buffersPushed_{0};
  DecodeStats decodeStats_;
  /// False when the sink has no pad to attach the probe to: without it, zero
  /// decoded buffers means unknown, not silent, and must not trigger a fallback.
  std::atomic<bool> decodeProbeAttached_{false};
  /// Shared with the detached plugin probe: the worker owns no `this`
  /// pointer, so application shutdown never has to join a cold gst_init.
  /// -1 while the probe runs, 0 when effects are missing, 1 when the full FX
  /// chain can be built.
  struct SoundFxProbeState {
    std::atomic<int> state{-1};
    std::mutex mutex;
    std::condition_variable cv;
  };
  std::shared_ptr<SoundFxProbeState> soundFxProbe_;
  std::atomic<std::chrono::steady_clock::time_point> decodeSince_{};
  std::atomic<bool> decodeFallbackDone_{false};
  /// Preview Apple handed along with the full track, used when the full audio
  /// path turns out to be inaudible.
  QString fallbackPreviewUrl_;
  std::atomic<qint64> watchdogPosMs_{-1};
  std::atomic<std::chrono::steady_clock::time_point> watchdogSince_{};
  std::atomic<bool> watchdogReported_{false};
  /// True while the playback worker waits for (or retries) a media segment.
  /// The stall watchdog must then not blame the output device: the buffer is
  /// supplying sound, or the network is the thing that is late.
  std::atomic<bool> segmentFetchActive_{false};
  std::thread worker_;

  std::thread lifecycle_;
  std::atomic<std::thread::id> lifecycleId_{};
  mutable std::mutex lifecycleMutex_;
  std::condition_variable lifecycleCv_;
  std::deque<std::function<void()>> lifecycleJobs_;
  bool lifecycleStop_ = false;
  bool lifecycleDone_ = false;
  std::mutex lifecycleDoneMutex_;
  std::condition_variable lifecycleDoneCv_;
  std::atomic<bool> polling_{false};
};

}  // namespace orchard

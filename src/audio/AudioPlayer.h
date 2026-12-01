#pragma once

#include <QObject>
#include <QString>

#include <atomic>
#include <chrono>
#include <cstdint>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>

class QTimer;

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

  void playDirectUrl(const QString& url);
  void pause();
  void resume();
  void togglePlayPause();
  void stop();
  void seekMs(qint64 positionMs);
  void setVolume(double volume01);

  PlaybackState state() const { return state_; }
  qint64 positionMs() const;
  qint64 durationMs() const { return durationMs_; }
  double volume() const { return volume_; }
  QString qualityLabel() const { return qualityLabel_; }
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

 public:
  /// Buffers that actually reached the audio sink, and how many of the first
  /// few carried digital silence. A clock that runs while nothing is decoded is
  /// the "progress moves, no sound" failure, so it is measured instead of
  /// guessed.
  struct DecodeStats {
    std::atomic<uint64_t> buffers{0};
    std::atomic<uint64_t> inspected{0};
    std::atomic<uint64_t> inspectedNs{0};
    std::atomic<uint64_t> silentNs{0};
  };

 private:
  struct TrackSession;

  void startWorker(std::function<void(uint64_t gen, const std::atomic<bool>& cancel)> task);
  void cancelWorker();
  void setState(PlaybackState s);
  bool setupAacPipeline(const std::vector<uint8_t>& audioSpecificConfig,
                        uint32_t sampleRate,
                        uint16_t channels);
  bool setupUriPipeline(const QString& uri);
  /// Starts a preview/direct stream without joining a running worker: used by
  /// the decode fallback, which must not block the UI on a cancelled request.
  /// Also closes the full-track CDM session so seeking targets the preview.
  void startPreview(const QString& uri);
  void teardownPipeline();
  /// Stops sound, playback state and worker together, then reports why. Every
  /// failure while audio may already be queued goes through here so the UI and
  /// the speaker never disagree.
  void stopWithError(const QString& reason);
  /// Stops a pipeline that produces no audible PCM and, when a preview URL is
  /// known, starts the preview so the user hears sound instead of silence.
  void fallBackFromDecoder(const QString& reason);
  void pollBusAndPosition();
  void pushFramesForSegmentRange(std::shared_ptr<TrackSession> session,
                                 size_t startSeg,
                                 uint64_t seekPtsNs,
                                 uint64_t gen,
                                 const std::atomic<bool>& cancel);

  QString developerToken_;
  QString musicUserToken_;
  PlaybackState state_ = PlaybackState::Stopped;
  qint64 durationMs_ = 0;
  std::atomic<qint64> seekBaseMs_{0};
  double volume_ = 0.85;
  QString qualityLabel_ = QStringLiteral("AAC");

  std::unique_ptr<WidevineCdmHost> cdm_;
  std::string cdmStorageDir_;
  bool cdmReady_ = false;

  std::mutex sessionMutex_;
  std::shared_ptr<TrackSession> activeSession_;

  struct GstHandles;
  std::unique_ptr<GstHandles> gst_;
  std::mutex gstMutex_;

  std::atomic<uint64_t> generation_{0};
  std::atomic<bool> cancelFlag_{false};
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
  std::chrono::steady_clock::time_point decodeSince_{};
  bool decodeFallbackDone_ = false;
  /// Preview Apple handed along with the full track, used when the full audio
  /// path turns out to be inaudible.
  QString fallbackPreviewUrl_;
  qint64 watchdogPosMs_ = -1;
  std::chrono::steady_clock::time_point watchdogSince_{};
  bool watchdogReported_ = false;
  std::thread worker_;
  QTimer* pollTimer_ = nullptr;
};

}  // namespace orchard

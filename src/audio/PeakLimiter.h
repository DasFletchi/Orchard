#pragma once

#include <cstddef>
#include <vector>

namespace orchard {

/// Look-ahead peak limiter for interleaved 32-bit float audio.
///
/// Samples below the knee pass through unchanged. Louder peaks reduce a shared
/// gain for all channels before the delayed signal leaves the limiter. A hard
/// ceiling below full scale is the final guard against numerical overshoot and
/// leaves room for inter-sample peaks created by later resampling.
class PeakLimiter final {
 public:
  /// Limiting target is -1 dBFS, with a 2 dB soft knee starting at -2 dBFS.
  static constexpr double kThresholdDb = -1.0;
  static constexpr double kKneeDb = 2.0;
  /// Hard guard at -0.18 dBFS for attack overshoot before a peak leaves.
  static constexpr double kCeiling = 0.98;

  PeakLimiter() = default;

  /// Sets the sample rate and channel count, and clears the delay line.
  void configure(double sampleRate, int channels);
  /// Clears gain and delay state, for example after a flush or seek.
  void reset();
  /// Processes interleaved frames in place. The frame count stays unchanged.
  /// Call configure() first; without negotiated audio format the buffer is
  /// left unchanged.
  void process(float* samples, std::size_t frameCount);

  bool configured() const { return channels_ > 0 && !delay_.empty(); }
  int channels() const { return channels_; }
  std::size_t latencyFrames() const { return lookaheadFrames_; }
  double sampleRate() const { return sampleRate_; }
  double gain() const { return gain_; }

 private:
  double sampleRate_ = 0.0;
  int channels_ = 0;
  std::size_t lookaheadFrames_ = 0;
  std::size_t delayPos_ = 0;
  double gain_ = 1.0;
  double attackCoeff_ = 0.0;
  double releaseCoeff_ = 0.0;
  std::vector<float> delay_;
};

}  // namespace orchard

#include "PeakLimiter.h"

#include <algorithm>
#include <cmath>

namespace orchard {

namespace {

constexpr double kLookaheadMs = 8.0;
constexpr double kAttackMs = 1.5;
constexpr double kReleaseMs = 100.0;

double smoothingCoefficient(double timeMs, double sampleRate) {
  if (timeMs <= 0.0 || sampleRate <= 0.0) return 1.0;
  return 1.0 - std::exp(-1.0 / (timeMs / 1000.0 * sampleRate));
}

double toDb(double linear) {
  return 20.0 * std::log10(std::max(linear, 1e-12));
}

/// Gain reduction in dB for a peak that lies overDb above the threshold.
/// Quadratic soft knee over a width of kKneeDb.
double reductionDb(double overDb) {
  if (overDb <= -PeakLimiter::kKneeDb / 2.0) return 0.0;
  if (overDb >= PeakLimiter::kKneeDb / 2.0) return overDb;
  const double above = overDb + PeakLimiter::kKneeDb / 2.0;
  return (above * above) / (2.0 * PeakLimiter::kKneeDb);
}

}  // namespace

void PeakLimiter::configure(double sampleRate, int channels) {
  sampleRate_ = sampleRate > 0.0 ? sampleRate : 48000.0;
  channels_ = std::max(1, channels);
  const auto frames = static_cast<std::size_t>(
      std::llround(kLookaheadMs / 1000.0 * sampleRate_));
  lookaheadFrames_ = std::max<std::size_t>(1, frames);
  attackCoeff_ = smoothingCoefficient(kAttackMs, sampleRate_);
  releaseCoeff_ = smoothingCoefficient(kReleaseMs, sampleRate_);
  delay_.assign(lookaheadFrames_ * static_cast<std::size_t>(channels_), 0.0f);
  delayPos_ = 0;
  gain_ = 1.0;
}

void PeakLimiter::reset() {
  std::fill(delay_.begin(), delay_.end(), 0.0f);
  delayPos_ = 0;
  gain_ = 1.0;
}

void PeakLimiter::process(float* samples, std::size_t frameCount) {
  if (!samples || frameCount == 0 || channels_ <= 0 || delay_.empty()) return;

  const auto channels = static_cast<std::size_t>(channels_);
  const double thresholdDb = kThresholdDb;

  for (std::size_t frameIndex = 0; frameIndex < frameCount; ++frameIndex) {
    float* frame = samples + frameIndex * channels;

    double peak = 0.0;
    for (std::size_t c = 0; c < channels; ++c) {
      if (!std::isfinite(frame[c])) frame[c] = 0.0f;
      peak = std::max(peak, std::abs(static_cast<double>(frame[c])));
    }

    const double target =
        std::pow(10.0, -reductionDb(toDb(peak) - thresholdDb) / 20.0);
    const double coefficient = target < gain_ ? attackCoeff_ : releaseCoeff_;
    gain_ = std::clamp(gain_ + (target - gain_) * coefficient, 0.0, 1.0);

    // Push the incoming frame into the delay ring and emit the oldest one.
    // The gain was computed from the incoming peak, so the delayed peak leaves
    // after the attack has settled.
    const std::size_t base = delayPos_ * channels;
    for (std::size_t c = 0; c < channels; ++c) {
      const float delayed = delay_[base + c];
      delay_[base + c] = frame[c];
      double output = static_cast<double>(delayed) * gain_;
      if (!std::isfinite(output)) output = 0.0;
      frame[c] = static_cast<float>(std::clamp(output, -kCeiling, kCeiling));
    }
    delayPos_ = (delayPos_ + 1) % lookaheadFrames_;
  }
}

}  // namespace orchard

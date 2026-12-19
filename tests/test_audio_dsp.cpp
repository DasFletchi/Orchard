#include <algorithm>
#include <cassert>
#include <cmath>
#include <iostream>
#include <limits>
#include <vector>

#include "../src/audio/PeakLimiter.h"
#include "../src/audio/SoundFx.h"

namespace {

constexpr double kRate = 48000.0;
constexpr std::size_t kLookaheadFrames = 384;  // 8 ms at 48 kHz

float peakOf(const std::vector<float>& samples, std::size_t start = 0) {
  float peak = 0.0f;
  for (std::size_t i = start; i < samples.size(); ++i) {
    peak = std::max(peak, std::fabs(samples[i]));
  }
  return peak;
}

std::vector<float> makeFrames(std::size_t frames, int channels, float value) {
  return std::vector<float>(frames * static_cast<std::size_t>(channels), value);
}

void testQuietSignalPassesUntouched() {
  orchard::PeakLimiter limiter;
  limiter.configure(kRate, 2);
  assert(limiter.latencyFrames() == kLookaheadFrames);
  auto samples = makeFrames(4800, 2, 0.5f);
  limiter.process(samples.data(), 4800);

  assert(peakOf(std::vector<float>(samples.begin(),
                                    samples.begin() + kLookaheadFrames * 2)) == 0.0f);
  for (std::size_t i = kLookaheadFrames * 2; i < samples.size(); ++i) {
    assert(std::fabs(samples[i] - 0.5f) < 1e-6f);
  }
}

void testHotSignalIsLimitedBelowCeiling() {
  orchard::PeakLimiter limiter;
  limiter.configure(kRate, 2);
  constexpr std::size_t kFrames = 48000;
  std::vector<float> samples(kFrames * 2);
  for (std::size_t i = 0; i < kFrames; ++i) {
    const float value = static_cast<float>(2.0 * std::sin(2.0 * M_PI * 997.0 * i / kRate));
    samples[2 * i] = value;
    samples[2 * i + 1] = value;
  }
  limiter.process(samples.data(), kFrames);

  const float overall = peakOf(samples);
  const float settled = peakOf(samples, 4800 * 2);
  assert(overall <= static_cast<float>(orchard::PeakLimiter::kCeiling) + 1e-6f);
  assert(settled <= static_cast<float>(orchard::PeakLimiter::kCeiling));
  assert(settled > 0.85f);
}

void testTransientIsCaughtBeforeItLeaves() {
  orchard::PeakLimiter limiter;
  limiter.configure(kRate, 2);
  constexpr std::size_t kSilentFrames = 480;
  constexpr std::size_t kLoudFrames = 960;
  auto samples = makeFrames(kSilentFrames + kLoudFrames, 2, 0.0f);
  for (std::size_t i = kSilentFrames; i < kSilentFrames + kLoudFrames; ++i) {
    samples[2 * i] = 4.0f;
    samples[2 * i + 1] = 4.0f;
  }
  limiter.process(samples.data(), kSilentFrames + kLoudFrames);

  assert(peakOf(samples, 0) <= 0.95f);
  assert(peakOf(samples) > 0.85f);
  // The loud frames only reach the output after the look-ahead delay.
  assert(peakOf(std::vector<float>(
             samples.begin(), samples.begin() + (kSilentFrames + kLookaheadFrames) * 2)) ==
         0.0f);
}

void testStereoChannelsShareGain() {
  orchard::PeakLimiter limiter;
  limiter.configure(kRate, 2);
  constexpr std::size_t kFrames = 4800;
  std::vector<float> samples(kFrames * 2);
  for (std::size_t i = 0; i < kFrames; ++i) {
    samples[2 * i] = 2.0f;
    samples[2 * i + 1] = 0.25f;
  }
  limiter.process(samples.data(), kFrames);

  for (std::size_t i = kLookaheadFrames; i < kFrames; ++i) {
    assert(std::fabs(samples[2 * i + 1]) > 1e-4f);
    assert(std::fabs(samples[2 * i] / samples[2 * i + 1] - 8.0f) < 1e-3f);
  }
}

void testBlockBoundariesDoNotChangeOutput() {
  orchard::PeakLimiter whole;
  whole.configure(kRate, 2);
  constexpr std::size_t kFrames = 6000;
  std::vector<float> source(kFrames * 2);
  for (std::size_t i = 0; i < kFrames; ++i) {
    const float left = static_cast<float>(3.0 * std::sin(2.0 * M_PI * 80.0 * i / kRate));
    const float right = static_cast<float>(1.5 * std::cos(2.0 * M_PI * 1200.0 * i / kRate));
    source[2 * i] = left;
    source[2 * i + 1] = right;
  }

  auto single = source;
  whole.process(single.data(), kFrames);

  orchard::PeakLimiter chunked;
  chunked.configure(kRate, 2);
  auto split = source;
  const std::size_t chunkFrames[] = {1, 7, 256, 512, 333, 1024};
  std::size_t offset = 0;
  std::size_t chunkIndex = 0;
  while (offset < kFrames) {
    const std::size_t take = std::min(chunkFrames[chunkIndex % 6], kFrames - offset);
    chunked.process(split.data() + offset * 2, take);
    offset += take;
    ++chunkIndex;
  }

  for (std::size_t i = 0; i < single.size(); ++i) {
    assert(std::fabs(single[i] - split[i]) < 1e-6f);
  }
  assert(peakOf(split) <= static_cast<float>(orchard::PeakLimiter::kCeiling) + 1e-6f);
}

void testBadSamplesAreSanitized() {
  orchard::PeakLimiter limiter;
  limiter.configure(kRate, 1);
  auto samples = makeFrames(4800, 1, 100.0f);
  samples[10] = std::numeric_limits<float>::quiet_NaN();
  samples[20] = std::numeric_limits<float>::infinity();
  samples[30] = -std::numeric_limits<float>::infinity();
  limiter.process(samples.data(), samples.size());
  for (float value : samples) {
    assert(std::isfinite(value));
    assert(std::fabs(value) <= static_cast<float>(orchard::PeakLimiter::kCeiling) + 1e-6f);
  }
}

void testReleaseAndReset() {
  orchard::PeakLimiter limiter;
  limiter.configure(kRate, 1);
  auto loud = makeFrames(4410, 1, 4.0f);
  limiter.process(loud.data(), loud.size());
  const double heldGain = limiter.gain();
  assert(heldGain < 0.3);

  auto quiet = makeFrames(480, 1, 0.1f);
  limiter.process(quiet.data(), quiet.size());
  assert(limiter.gain() > heldGain);
  assert(limiter.gain() < 1.0);

  limiter.reset();
  auto fresh = makeFrames(1000, 1, 0.25f);
  limiter.process(fresh.data(), fresh.size());
  assert(peakOf(std::vector<float>(fresh.begin(), fresh.begin() + kLookaheadFrames)) == 0.0f);
  for (std::size_t i = kLookaheadFrames; i < fresh.size(); ++i) {
    assert(std::fabs(fresh[i] - 0.25f) < 1e-6f);
  }
}

void testSoundFxGainStaging() {
  using namespace orchard;
  assert(bassBandGainDb(-1, 1.0) == 0.0);
  assert(bassBandGainDb(10, 1.0) == 0.0);
  assert(bassBandGainDb(0, 1.0) == kMaxBassDb);
  assert(bassBandGainDb(0, 0.5) == kMaxBassDb * 0.5);
  assert(bassBandGainDb(4, 1.0) == 0.0);
  assert(std::fabs(soundFxVolume(0.85, 0.0, false) - 0.85) < 1e-12);
  assert(std::fabs(soundFxVolume(0.5, 0.5, false) -
                   0.5 * std::pow(10.0, kFxPreampDb * 0.5 / 20.0)) < 1e-12);
  assert(soundFxVolume(0.0, 1.0, true) == 0.0);
  // Full bass + make-up must leave headroom for the overlapping +6.3 dB bass peak.
  assert(kPunchRatio > 0.0 && kPunchRatio < 1.0);
  assert(kPunchRatio <= 0.3);
  assert(kFxPreampDb + kPunchMakeupDb <= -6.3);
  assert(soundFxVolume(1.0, 1.0, true) <= 0.49);
}

}  // namespace

int main() {
  testQuietSignalPassesUntouched();
  testHotSignalIsLimitedBelowCeiling();
  testTransientIsCaughtBeforeItLeaves();
  testStereoChannelsShareGain();
  testBlockBoundariesDoNotChangeOutput();
  testBadSamplesAreSanitized();
  testReleaseAndReset();
  testSoundFxGainStaging();
  std::cout << "Audio DSP tests passed.\n";
  return 0;
}

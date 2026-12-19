#pragma once

#include <algorithm>
#include <cmath>

namespace orchard {

/// Bass shelf and a gentle presence lift. The bands are those of
/// equalizer-10bands: 29, 59, 119, 237, 474, 947, 1889, 3770, 7523, 15011 Hz.
constexpr double kMaxBassDb = 8.0;

/// The ten cascaded IIR bands overlap. At full bass boost their combined
/// response is about +6.3 dB around 60-120 Hz and +10.6 dB near 20 Hz, not the
/// +8 dB of the loudest single band. This preamp keeps audible bass, together
/// with the punch makeup, at or below unity before the final safety limiter.
constexpr double kFxPreampDb = -8.0;
constexpr double kPunchMakeupDb = 1.5;

/// audiodynamic expects the compressor slope (output/input above the
/// threshold), not an X:1 ratio. 0.25 means 4:1 compression; values above 1.0
/// would expand peaks instead of taming them.
constexpr double kPunchThreshold = 0.8;
constexpr double kPunchRatio = 0.25;

/// Gain in dB for one equalizer-10bands band at the given bass amount. The
/// preamp constant above is tuned against the combined response of these bands.
inline double bassBandGainDb(int band, double bassAmount) {
  constexpr double kBandGainsDb[] = {kMaxBassDb, 7.0, 5.0, 2.0, 0.0,
                                     -1.0,      0.0, 0.75, 1.0, 0.5};
  if (band < 0 || band >= static_cast<int>(sizeof(kBandGainsDb) / sizeof(kBandGainsDb[0]))) {
    return 0.0;
  }
  return kBandGainsDb[band] * std::clamp(bassAmount, 0.0, 1.0);
}

/// The volume stage also owns the bass headroom and the punch make-up gain.
/// Keeping the formula here means setVolume() and a live FX change agree.
inline double soundFxVolume(double volume01, double bassAmount, bool punchEnabled) {
  const double bass = std::clamp(bassAmount, 0.0, 1.0);
  const double gainDb = kFxPreampDb * bass + (punchEnabled ? kPunchMakeupDb : 0.0);
  // Values above 1.0 are intentional: the look-ahead limiter after this stage
  // catches the peaks instead of letting the sink clip them.
  return std::clamp(volume01 * std::pow(10.0, gainDb / 20.0), 0.0, 2.0);
}

}  // namespace orchard

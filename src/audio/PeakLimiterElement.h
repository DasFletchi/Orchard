#pragma once

#include <gst/gst.h>

namespace orchard {

/// Creates the built-in final safety limiter element. It accepts interleaved
/// F32LE audio and never emits a sample above PeakLimiter::kCeiling.
GstElement* createPeakLimiterElement();

}  // namespace orchard

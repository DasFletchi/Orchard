#include "PeakLimiterElement.h"

#include <gst/base/gstbasetransform.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <new>

#include "PeakLimiter.h"

namespace {

typedef struct _OrchardPeakLimiter {
  GstBaseTransform parent;
  orchard::PeakLimiter* limiter;
  gboolean haveOutput;
  GstClockTime nextPts;
} OrchardPeakLimiter;

typedef struct _OrchardPeakLimiterClass {
  GstBaseTransformClass parent_class;
} OrchardPeakLimiterClass;

#define orchard_peak_limiter_parent_class parent_class
G_DEFINE_TYPE(OrchardPeakLimiter, orchard_peak_limiter, GST_TYPE_BASE_TRANSFORM)

GstStaticPadTemplate kSinkTemplate = GST_STATIC_PAD_TEMPLATE(
    "sink", GST_PAD_SINK, GST_PAD_ALWAYS,
    GST_STATIC_CAPS("audio/x-raw, "
                    "format = (string) F32LE, "
                    "layout = (string) interleaved, "
                    "rate = (int) [ 1, MAX ], "
                    "channels = (int) [ 1, MAX ]"));

GstStaticPadTemplate kSrcTemplate = GST_STATIC_PAD_TEMPLATE(
    "src", GST_PAD_SRC, GST_PAD_ALWAYS,
    GST_STATIC_CAPS("audio/x-raw, "
                    "format = (string) F32LE, "
                    "layout = (string) interleaved, "
                    "rate = (int) [ 1, MAX ], "
                    "channels = (int) [ 1, MAX ]"));

GstClockTime durationForFrames(const orchard::PeakLimiter* limiter, std::size_t frames) {
  if (!limiter || limiter->sampleRate() <= 0.0 || frames == 0) return GST_CLOCK_TIME_NONE;
  const double ns = static_cast<double>(frames) * static_cast<double>(GST_SECOND) /
                    limiter->sampleRate();
  if (!(ns >= 0.0) || ns > static_cast<double>(G_MAXUINT64)) return GST_CLOCK_TIME_NONE;
  return static_cast<GstClockTime>(std::llround(ns));
}

void resetLimiterState(OrchardPeakLimiter* self) {
  if (self->limiter) self->limiter->reset();
  self->haveOutput = FALSE;
  self->nextPts = GST_CLOCK_TIME_NONE;
}

/// The limiter holds the newest frames in its look-ahead ring. On EOS, run the
/// ring out with silence so the final samples reach the sink instead of being
/// cut off, and give that tail its own timestamp and duration.
void pushLimiterTail(GstBaseTransform* trans, OrchardPeakLimiter* self) {
  if (!self->haveOutput || !self->limiter || !self->limiter->configured()) return;
  self->haveOutput = FALSE;

  const std::size_t frames = self->limiter->latencyFrames();
  const auto channels = static_cast<std::size_t>(self->limiter->channels());
  if (frames == 0 || channels == 0) return;

  GstBuffer* tail =
      gst_buffer_new_allocate(nullptr, frames * channels * sizeof(float), nullptr);
  if (!tail) return;

  GstMapInfo map;
  if (!gst_buffer_map(tail, &map, GST_MAP_WRITE)) {
    gst_buffer_unref(tail);
    return;
  }
  auto* samples = reinterpret_cast<float*>(map.data);
  std::fill_n(samples, frames * channels, 0.0f);
  self->limiter->process(samples, frames);
  gst_buffer_unmap(tail, &map);

  const GstClockTime duration = durationForFrames(self->limiter, frames);
  if (GST_CLOCK_TIME_IS_VALID(self->nextPts)) {
    GST_BUFFER_PTS(tail) = self->nextPts;
    if (GST_CLOCK_TIME_IS_VALID(duration)) self->nextPts += duration;
  }
  if (GST_CLOCK_TIME_IS_VALID(duration)) GST_BUFFER_DURATION(tail) = duration;
  gst_pad_push(GST_BASE_TRANSFORM(trans)->srcpad, tail);
}

void orchard_peak_limiter_finalize(GObject* object) {
  auto* self = reinterpret_cast<OrchardPeakLimiter*>(object);
  delete self->limiter;
  self->limiter = nullptr;
  G_OBJECT_CLASS(orchard_peak_limiter_parent_class)->finalize(object);
}

void orchard_peak_limiter_class_init(OrchardPeakLimiterClass* klass) {
  auto* objectClass = G_OBJECT_CLASS(klass);
  auto* elementClass = GST_ELEMENT_CLASS(klass);
  auto* transformClass = GST_BASE_TRANSFORM_CLASS(klass);

  objectClass->finalize = orchard_peak_limiter_finalize;
  transformClass->set_caps = +[](GstBaseTransform* trans, GstCaps* incaps, GstCaps*) -> gboolean {
    auto* self = reinterpret_cast<OrchardPeakLimiter*>(trans);
    if (!self->limiter) return FALSE;
    const GstStructure* structure = gst_caps_get_structure(incaps, 0);
    if (!structure) return FALSE;
    gint rate = 0;
    gint channels = 0;
    if (!gst_structure_get_int(structure, "rate", &rate) ||
        !gst_structure_get_int(structure, "channels", &channels) || rate <= 0 ||
        channels <= 0) {
      return FALSE;
    }
    try {
      self->limiter->configure(static_cast<double>(rate), channels);
    } catch (...) {
      return FALSE;
    }
    self->haveOutput = FALSE;
    self->nextPts = GST_CLOCK_TIME_NONE;
    return TRUE;
  };
  transformClass->transform_ip = +[](GstBaseTransform* trans, GstBuffer* buf) -> GstFlowReturn {
    auto* self = reinterpret_cast<OrchardPeakLimiter*>(trans);
    if (!self->limiter || !self->limiter->configured()) return GST_FLOW_NOT_NEGOTIATED;
    if (GST_BUFFER_FLAG_IS_SET(buf, GST_BUFFER_FLAG_GAP)) return GST_FLOW_OK;

    GstMapInfo map;
    if (!gst_buffer_map(buf, &map, GST_MAP_READWRITE)) return GST_FLOW_ERROR;
    const auto frameBytes =
        sizeof(float) * static_cast<std::size_t>(self->limiter->channels());
    const std::size_t frames = frameBytes > 0 ? map.size / frameBytes : 0;
    self->limiter->process(reinterpret_cast<float*>(map.data), frames);
    gst_buffer_unmap(buf, &map);

    if (frames > 0) {
      GstClockTime duration = GST_BUFFER_DURATION(buf);
      if (!GST_CLOCK_TIME_IS_VALID(duration)) {
        duration = durationForFrames(self->limiter, frames);
      }
      const GstClockTime pts = GST_BUFFER_PTS(buf);
      self->nextPts = GST_CLOCK_TIME_IS_VALID(pts) ? pts + duration : GST_CLOCK_TIME_NONE;
      self->haveOutput = TRUE;
    }
    return GST_FLOW_OK;
  };
  transformClass->query = +[](GstBaseTransform* trans, GstPadDirection direction,
                              GstQuery* query) -> gboolean {
    auto* self = reinterpret_cast<OrchardPeakLimiter*>(trans);
    const gboolean result = GST_BASE_TRANSFORM_CLASS(orchard_peak_limiter_parent_class)
                                ->query(trans, direction, query);
    if (!result || direction != GST_PAD_SRC || GST_QUERY_TYPE(query) != GST_QUERY_LATENCY ||
        !self->limiter || !self->limiter->configured()) {
      return result;
    }

    gboolean live = FALSE;
    GstClockTime minLatency = GST_CLOCK_TIME_NONE;
    GstClockTime maxLatency = GST_CLOCK_TIME_NONE;
    gst_query_parse_latency(query, &live, &minLatency, &maxLatency);
    const GstClockTime delay =
        durationForFrames(self->limiter, self->limiter->latencyFrames());
    if (!GST_CLOCK_TIME_IS_VALID(delay)) return result;
    if (GST_CLOCK_TIME_IS_VALID(minLatency)) minLatency += delay;
    if (GST_CLOCK_TIME_IS_VALID(maxLatency)) maxLatency += delay;
    gst_query_set_latency(query, live, minLatency, maxLatency);
    return result;
  };
  transformClass->sink_event = +[](GstBaseTransform* trans, GstEvent* event) -> gboolean {
    auto* self = reinterpret_cast<OrchardPeakLimiter*>(trans);
    switch (GST_EVENT_TYPE(event)) {
      case GST_EVENT_FLUSH_STOP:
        resetLimiterState(self);
        break;
      case GST_EVENT_EOS:
        pushLimiterTail(trans, self);
        break;
      default:
        break;
    }
    return GST_BASE_TRANSFORM_CLASS(orchard_peak_limiter_parent_class)
        ->sink_event(trans, event);
  };
  transformClass->transform_ip_on_passthrough = FALSE;

  gst_element_class_add_static_pad_template(elementClass, &kSinkTemplate);
  gst_element_class_add_static_pad_template(elementClass, &kSrcTemplate);
  gst_element_class_set_static_metadata(
      elementClass, "Orchard peak limiter", "Filter/Effect/Audio",
      "Look-ahead safety limiter that keeps output below full scale", "Orchard");
}

void orchard_peak_limiter_init(OrchardPeakLimiter* self) {
  self->limiter = new (std::nothrow) orchard::PeakLimiter();
  self->haveOutput = FALSE;
  self->nextPts = GST_CLOCK_TIME_NONE;
  gst_base_transform_set_in_place(GST_BASE_TRANSFORM(self), TRUE);
  gst_base_transform_set_passthrough(GST_BASE_TRANSFORM(self), FALSE);
  gst_base_transform_set_gap_aware(GST_BASE_TRANSFORM(self), TRUE);
}

}  // namespace

namespace orchard {

GstElement* createPeakLimiterElement() {
  return GST_ELEMENT(
      g_object_new(orchard_peak_limiter_get_type(), "name", "safety-limiter", nullptr));
}

}  // namespace orchard

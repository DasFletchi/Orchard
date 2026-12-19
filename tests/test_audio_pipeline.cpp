#include <QCoreApplication>
#include <QTimer>
#include <gst/app/gstappsrc.h>
#include <gst/gst.h>
#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <vector>

#include "../src/audio/AudioPlayer.h"
#include "../src/audio/HlsPlaylist.h"
#include "../src/audio/Mp4Decryptor.h"
#include "../src/audio/PeakLimiter.h"
#include "../src/audio/PeakLimiterElement.h"
#include "../src/audio/SoundFx.h"
#include "../src/audio/WidevineCdmHost.h"

namespace {

struct LimiterCapture {
  float peak = 0.0f;
  gsize samplesSeen = 0;
  bool finite = true;
  bool sawNonZero = false;
};

GstPadProbeReturn captureLimiterOutput(GstPad*, GstPadProbeInfo* info, gpointer user) {
  auto* capture = static_cast<LimiterCapture*>(user);
  GstBuffer* buffer = GST_PAD_PROBE_INFO_BUFFER(info);
  if (!capture || !buffer) return GST_PAD_PROBE_OK;
  GstMapInfo map;
  if (gst_buffer_map(buffer, &map, GST_MAP_READ)) {
    const auto* samples = reinterpret_cast<const float*>(map.data);
    const gsize count = map.size / sizeof(float);
    capture->samplesSeen += count;
    for (gsize i = 0; i < count; ++i) {
      if (!std::isfinite(samples[i])) capture->finite = false;
      capture->peak = std::max(capture->peak, std::fabs(samples[i]));
      if (samples[i] != 0.0f) capture->sawNonZero = true;
    }
    gst_buffer_unmap(buffer, &map);
  }
  return GST_PAD_PROBE_OK;
}

}  // namespace

int main(int argc, char* argv[]) {
  QCoreApplication app(argc, argv);

  // 1. Test HLS master + media playlist parsing
  const std::string master = R"(#EXTM3U
#EXT-X-STREAM-INF:BANDWIDTH=64000,CODECS="mp4a.40.5"
low/prog.m3u8
#EXT-X-STREAM-INF:BANDWIDTH=256000,CODECS="mp4a.40.2"
high/prog.m3u8
)";
  const std::string picked =
      orchard::HlsPlaylist::selectBestVariantUrl(master, "https://example.com/music/master.m3u8");
  assert(picked == "https://example.com/music/high/prog.m3u8");

  const std::string media = R"(#EXTM3U
#EXT-X-MAP:URI="init.mp4"
#EXT-X-KEY:METHOD=SAMPLE-AES-CTR,KEYFORMAT="urn:uuid:edef8ba9-79d6-4ace-a3c8-27dcd51d21ed",URI="skd://ESIzRFVmd4iZqrvM3e7/AA=="
#EXTINF:6.000,
seg0.m4s
#EXTINF:5.500,
seg1.m4s
#EXT-X-ENDLIST
)";
  const auto parsed =
      orchard::HlsPlaylist::parseMediaPlaylist(media, "https://example.com/music/high/prog.m3u8");
  assert(parsed.initUrl == "https://example.com/music/high/init.mp4");
  assert(parsed.segments.size() == 2);
  assert(parsed.widevineKeys.size() == 1);
  assert(parsed.widevineKeys[0].psshBox.size() == 52);

  // 1b. Widevine keys of a master playlist arrive as `#EXT-X-SESSION-KEY`.
  const std::string masterWithKey = R"(#EXTM3U
#EXT-X-SESSION-KEY:METHOD=SAMPLE-AES-CTR,KEYFORMAT="urn:uuid:edef8ba9-79d6-4ace-a3c8-27dcd51d21ed",URI="data:text/plain;base64,AAAAOHBzc2gAAAAA7e+LqXnWSs6jyCfc1R0h7QAAABQIARIQESIzRFVmd4iZqrvM3e7/AA=="
#EXT-X-STREAM-INF:BANDWIDTH=256000,CODECS="mp4a.40.2"
high/prog.m3u8
)";
  const auto masterKeys = orchard::HlsPlaylist::parseWidevineKeys(masterWithKey);
  assert(masterKeys.size() == 1);
  assert(masterKeys[0].psshBox.size() == 52);
  assert(masterKeys[0].uri.rfind("data:text/plain", 0) == 0);

  // 1b2. Web playback often names its Widevine key without a KEYFORMAT; only
  // the `cenc` scheme of the init segment makes that key usable.
  const std::string untyped = R"(#EXTM3U
#EXT-X-KEY:METHOD=ISO-23001-7,URI="data:text/plain;base64,AAAAOHBzc2gAAAAA7e+LqXnWSs6jyCfc1R0h7QAAABQIARIQESIzRFVmd4iZqrvM3e7/AA=="
#EXTINF:6.000,
seg0.m4s
#EXT-X-ENDLIST
)";
  const auto untypedPlaylist = orchard::HlsPlaylist::parseMediaPlaylist(
      untyped, "https://example.com/music/prog.m3u8");
  assert(untypedPlaylist.widevineKeys.empty());
  assert(untypedPlaylist.untypedKeys.size() == 1);
  assert(untypedPlaylist.untypedKeys[0].keyFormat.empty());
  assert(untypedPlaylist.untypedKeys[0].psshBox.size() == 52);
  assert(untypedPlaylist.untypedKeys[0].uri.rfind("data:text/plain", 0) == 0);
  // A FairPlay key names its KEYFORMAT and must stay out of the untyped bucket.
  assert(orchard::HlsPlaylist::parseUntypedKeys(
             "#EXT-X-KEY:METHOD=SAMPLE-AES,KEYFORMAT=\"com.apple.streamingkeydelivery\","
             "URI=\"skd://AAAA\"")
             .empty());

  // 1b3. Apple lists FairPlay first and Widevine later; the key kind decides
  // which asset can play, never the asset order.
  const std::string fairplay = R"(#EXTM3U
#EXT-X-KEY:METHOD=SAMPLE-AES,URI="skd://itunes.apple.com/afs_1",KEYFORMAT="com.apple.streamingkeydelivery",KEYFORMATVERSIONS="1"
#EXT-X-MAP:URI="init.mp4"
#EXTINF:9.9,
seg0.m4s
)";
  assert(orchard::HlsPlaylist::keyKind(fairplay) ==
         orchard::HlsPlaylist::KeyKind::Unsupported);
  const std::string identity = R"(#EXTM3U
#EXT-X-KEY:METHOD=SAMPLE-AES,URI="https://play.itunes.apple.com/hls/identityKeyRequest/x",KEYFORMAT="identity",IV=0xe99daa21446bd1e5673d70f5fc6c1b27
)";
  assert(orchard::HlsPlaylist::keyKind(identity) ==
         orchard::HlsPlaylist::KeyKind::Unsupported);
  const std::string fairplayWithWidevine = R"(#EXTM3U
#EXT-X-KEY:METHOD=SAMPLE-AES,URI="skd://fairplay",KEYFORMAT="com.apple.streamingkeydelivery"
#EXT-X-KEY:METHOD=ISO-23001-7,URI="data:;base64,AAAAAFi3T/gAHZQU3cEXCA=="
#EXTINF:9.9,
seg0.m4s
)";
  assert(orchard::HlsPlaylist::keyKind(fairplayWithWidevine) ==
         orchard::HlsPlaylist::KeyKind::Widevine);
  assert(orchard::HlsPlaylist::keyKind(
             "#EXT-X-KEY:METHOD=ISO-23001-7,URI=\"data:;base64,AAAAAFi3T/gAHZQU3cEXCA==\"\n") ==
         orchard::HlsPlaylist::KeyKind::Widevine);

  // A named PlayReady key also uses ISO-23001-7, but is not extractable by
  // the Widevine or untyped key parsers and must not shadow a later rphq asset.
  assert(orchard::HlsPlaylist::keyKind(
             "#EXT-X-KEY:METHOD=ISO-23001-7,URI=\"data:;base64,AAAA\","
             "KEYFORMAT=\"com.microsoft.playready\"\n") ==
         orchard::HlsPlaylist::KeyKind::Unsupported);
  assert(orchard::HlsPlaylist::keyKind("#EXTM3U\n#EXTINF:1,\nseg.m4s\n") ==
         orchard::HlsPlaylist::KeyKind::None);
  assert(orchard::HlsPlaylist::keyKind("#EXT-X-KEY:METHOD=NONE\n") ==
         orchard::HlsPlaylist::KeyKind::None);

  // 1b3. CENC assets are probed before FairPlay so a cold start does not
  // spend a CDN request on a manifest the bundled CDM cannot license.
  assert(orchard::HlsPlaylist::assetPreference("ctrp256", "https://cdn/x.m3u8") == 2);
  assert(orchard::HlsPlaylist::assetPreference("", "https://cdn/x.ctrp.m3u8") == 2);
  assert(orchard::HlsPlaylist::assetPreference("cbcp256", "https://cdn/x.m3u8") == 0);
  assert(orchard::HlsPlaylist::assetPreference("", "https://cdn/master.m3u8") == 1);

  // 1b4. A FairPlay master may still contain a playable Widevine variant.
  // The resolver must keep it deferred instead of rejecting the master.
  const std::string fairplayMasterWithVariant = R"(#EXTM3U
#EXT-X-SESSION-KEY:METHOD=SAMPLE-AES,URI="skd://apple",KEYFORMAT="com.apple.streamingkeydelivery"
#EXT-X-STREAM-INF:BANDWIDTH=256000
widevine.m3u8
)";
  assert(orchard::HlsPlaylist::keyKind(fairplayMasterWithVariant) ==
         orchard::HlsPlaylist::KeyKind::Unsupported);
  assert(orchard::HlsPlaylist::selectBestVariantUrl(
             fairplayMasterWithVariant, "https://example.com/music/master.m3u8") ==
         "https://example.com/music/widevine.m3u8");

  // 1c. A KID from `tenc` becomes a valid 52-byte Widevine PSSH.
  const std::vector<uint8_t> kid = {0x11, 0x22, 0x33, 0x44, 0x55, 0x66, 0x77, 0x88,
                                    0x99, 0xaa, 0xbb, 0xcc, 0xdd, 0xee, 0xff, 0x00};
  const auto kidPssh = orchard::HlsPlaylist::psshFromKeyId(kid);
  assert(kidPssh.size() == 52);
  assert(kidPssh[4] == 'p' && kidPssh[5] == 's' && kidPssh[6] == 's' && kidPssh[7] == 'h');
  assert(kidPssh[12] == 0xed && kidPssh[27] == 0xed);
  assert(kidPssh[36] == 0x11 && kidPssh[51] == 0x00);
  assert(orchard::HlsPlaylist::psshFromKeyId({0x00, 0x01}).empty());
  assert(orchard::HlsPlaylist::psshFromKeyId(std::vector<uint8_t>(16, 0)).empty());


  // 2. Test fMP4 init + segment parsing using a real fragmented MP4 generated by ffmpeg
  const int rc = std::system(
      "ffmpeg -y -loglevel error -f lavfi -i sine=frequency=440:duration=0.4 "
      "-c:a aac -b:a 128k -movflags +frag_keyframe+empty_moov+default_base_moof "
      "/tmp/orchard_test_frag.mp4");
  if (rc == 0) {
    std::ifstream in("/tmp/orchard_test_frag.mp4", std::ios::binary);
    std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(in)), {});
    std::remove("/tmp/orchard_test_frag.mp4");

    orchard::Mp4InitInfo initInfo;
    std::string err;
    const bool okInit =
        orchard::Mp4Decryptor::parseInitSegment(bytes.data(), bytes.size(), &initInfo, &err);
    assert(okInit);
    assert(!initInfo.audioSpecificConfig.empty());
    assert(initInfo.sampleRate == 44100 || initInfo.sampleRate == 48000);

    orchard::WidevineCdmHost dummyCdm;
    std::vector<orchard::DecryptedAudioFrame> frames;
    const bool okSeg = orchard::Mp4Decryptor::decryptMediaSegment(
        bytes.data(), bytes.size(), initInfo, dummyCdm, &frames, &err);
    if (!okSeg) {
      std::cerr << "decryptMediaSegment error: " << err << "\n";
    }
    assert(okSeg);
    assert(!frames.empty());
    std::cout << "Parsed unencrypted fMP4 frames=" << frames.size()
              << " sampleRate=" << initInfo.sampleRate
              << " ascBytes=" << initInfo.audioSpecificConfig.size() << "\n";
  }

  // 3. Test AudioPlayer initialization & Widevine detection
  orchard::AudioPlayer player;
  // GStreamer now initializes off the GUI thread; wait for its probe here.
  const bool soundFx = player.waitForSoundFx();
  std::cout << "AudioPlayer Widevine ready=" << (player.hasWidevineCdm() ? "true" : "false")
            << " Sound-FX available=" << (soundFx ? "true" : "false") << "\n";
  assert(player.hasWidevineCdm());
  assert(soundFx);

  // Sound-FX settings are clamped before they ever reach the GStreamer thread.
  player.setBassBoost(2.0);
  assert(player.bassBoost() == 1.0);
  player.setBassBoost(-1.0);
  assert(player.bassBoost() == 0.0);
  player.setBassBoost(0.65);
  assert(std::abs(player.bassBoost() - 0.65) < 1e-9);
  player.setPunchEnabled(true);
  assert(player.punchEnabled());
  player.setPunchEnabled(false);
  assert(!player.punchEnabled());

  // 4. The full Sound-FX chain keeps a +6 dBFS hot master below the ceiling.
  {
    GstElement* pipeline = gst_pipeline_new("limiter-test");
    GstElement* appsrc = gst_element_factory_make("appsrc", "src");
    GstElement* capsFilter = gst_element_factory_make("capsfilter", "caps");
    GstElement* eq = gst_element_factory_make("equalizer-10bands", "eq");
    GstElement* volume = gst_element_factory_make("volume", "vol");
    GstElement* punch = gst_element_factory_make("audiodynamic", "punch");
    GstElement* limiter = orchard::createPeakLimiterElement();
    GstElement* sink = gst_element_factory_make("fakesink", "sink");
    assert(pipeline && appsrc && capsFilter && eq && volume && punch && limiter && sink);

    GstCaps* caps = gst_caps_new_simple(
        "audio/x-raw", "format", G_TYPE_STRING, "F32LE", "layout", G_TYPE_STRING,
        "interleaved", "rate", G_TYPE_INT, 48000, "channels", G_TYPE_INT, 2, nullptr);
    g_object_set(capsFilter, "caps", caps, nullptr);
    g_object_set(appsrc, "caps", caps, "format", GST_FORMAT_TIME, nullptr);
    gst_caps_unref(caps);
    const char* bandNames[] = {"band0", "band1", "band2", "band3", "band4",
                               "band5", "band6", "band7", "band8", "band9"};
    for (int band = 0; band < 10; ++band) {
      g_object_set(eq, bandNames[band], orchard::bassBandGainDb(band, 1.0), nullptr);
    }
    g_object_set(volume, "volume", orchard::soundFxVolume(1.0, 1.0, true), nullptr);
    g_object_set(punch, "mode", 0, "characteristics", 1,
                 "threshold", orchard::kPunchThreshold, "ratio", orchard::kPunchRatio, nullptr);
    g_object_set(sink, "sync", FALSE, nullptr);

    gst_bin_add_many(GST_BIN(pipeline), appsrc, capsFilter, eq, volume, punch, limiter, sink,
                     nullptr);
    assert(gst_element_link_many(appsrc, capsFilter, eq, volume, punch, limiter, sink, nullptr));

    LimiterCapture capture;
    GstPad* sinkPad = gst_element_get_static_pad(sink, "sink");
    assert(sinkPad);
    gst_pad_add_probe(sinkPad, GST_PAD_PROBE_TYPE_BUFFER, &captureLimiterOutput, &capture,
                      nullptr);
    gst_object_unref(sinkPad);
    assert(gst_element_set_state(pipeline, GST_STATE_PLAYING) != GST_STATE_CHANGE_FAILURE);

    constexpr int kFrames = 48000;
    GstBuffer* buffer =
        gst_buffer_new_allocate(nullptr, kFrames * 2 * sizeof(float), nullptr);
    GstMapInfo map;
    assert(gst_buffer_map(buffer, &map, GST_MAP_WRITE));
    auto* samples = reinterpret_cast<float*>(map.data);
    for (int i = 0; i < kFrames; ++i) {
      const float value =
          static_cast<float>(2.0 * std::sin(2.0 * M_PI * 100.0 * i / 48000.0));
      samples[2 * i] = value;
      samples[2 * i + 1] = value;
    }
    gst_buffer_unmap(buffer, &map);
    GST_BUFFER_PTS(buffer) = 0;
    GST_BUFFER_DURATION(buffer) = static_cast<GstClockTime>(kFrames) * GST_SECOND / 48000;
    assert(gst_app_src_push_buffer(GST_APP_SRC(appsrc), buffer) == GST_FLOW_OK);
    assert(gst_app_src_end_of_stream(GST_APP_SRC(appsrc)) == GST_FLOW_OK);

    GstBus* bus = gst_element_get_bus(pipeline);
    GstMessage* message = gst_bus_timed_pop_filtered(
        bus, 5 * GST_SECOND, static_cast<GstMessageType>(GST_MESSAGE_EOS | GST_MESSAGE_ERROR));
    const bool reachedEos = message && GST_MESSAGE_TYPE(message) == GST_MESSAGE_EOS;
    if (message) gst_message_unref(message);
    gst_object_unref(bus);

    // With negotiated caps the look-ahead delay is reported to upstream latency queries.
    GstPad* limiterSrc = gst_element_get_static_pad(limiter, "src");
    assert(limiterSrc);
    GstQuery* latency = gst_query_new_latency();
    const gboolean latencyOk = gst_pad_query(limiterSrc, latency);
    gboolean live = FALSE;
    GstClockTime minLatency = 0;
    GstClockTime maxLatency = 0;
    if (latencyOk) gst_query_parse_latency(latency, &live, &minLatency, &maxLatency);
    gst_query_unref(latency);
    gst_object_unref(limiterSrc);

    gst_element_set_state(pipeline, GST_STATE_NULL);
    gst_object_unref(pipeline);

    assert(reachedEos);
    assert(latencyOk);
    assert(minLatency >= 8 * GST_MSECOND);
    assert(capture.finite);
    assert(capture.sawNonZero);
    assert(capture.samplesSeen == static_cast<gsize>(kFrames + 384) * 2);
    assert(capture.peak > 0.5f);
    assert(capture.peak <= static_cast<float>(orchard::PeakLimiter::kCeiling) + 1e-5f);
    std::cout << "Sound-FX chain output peak=" << capture.peak
              << " frames=" << capture.samplesSeen / 2 << "\n";
  }

  QTimer::singleShot(50, &app, &QCoreApplication::quit);
  return app.exec();
}

#include <QCoreApplication>
#include <QTimer>
#include <cassert>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <vector>

#include "../src/audio/AudioPlayer.h"
#include "../src/audio/HlsPlaylist.h"
#include "../src/audio/Mp4Decryptor.h"
#include "../src/audio/WidevineCdmHost.h"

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

  QTimer::singleShot(50, &app, &QCoreApplication::quit);
  return app.exec();
}

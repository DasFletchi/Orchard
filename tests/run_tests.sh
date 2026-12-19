#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$ROOT"
mkdir -p build

MOC="${QT_MOC:-/usr/lib/qt6/moc}"
GST_CFLAGS="$(pkg-config --cflags gstreamer-1.0 gstreamer-app-1.0)"
GST_LIBS="$(pkg-config --libs gstreamer-1.0 gstreamer-app-1.0 libcurl)"

g++ -std=c++20 -O2 -Wall -Wextra -Ithird_party/cdm -Isrc/audio \
  src/audio/WidevineCdmHost.cpp tests/test_cdm.cpp -ldl -pthread -o build/test_cdm

g++ -std=c++20 -O2 -Wall -Wextra -Isrc/audio \
  src/audio/PeakLimiter.cpp tests/test_audio_dsp.cpp -o build/test_audio_dsp

"$MOC" src/audio/AudioPlayer.h -o build/moc_test_AudioPlayer.cpp
g++ -std=c++20 -O2 -Wall -Wextra -fPIC -I/usr/include/qt6 -I/usr/include/qt6/QtCore \
  $GST_CFLAGS -Ithird_party/cdm -Isrc -Isrc/audio -Isrc/core \
  build/moc_test_AudioPlayer.cpp src/core/HttpClient.cpp src/audio/WidevineCdmHost.cpp \
  src/audio/Mp4Decryptor.cpp src/audio/HlsPlaylist.cpp src/audio/PeakLimiter.cpp \
  src/audio/PeakLimiterElement.cpp src/audio/WidevineLicense.cpp \
  src/audio/AudioPlayer.cpp tests/test_audio_pipeline.cpp -lQt6Core $GST_LIBS -ldl -pthread \
  -o build/test_audio_pipeline

"$MOC" src/core/TokenStore.h -o build/moc_test_TokenStore.cpp
"$MOC" src/core/AppleMusicClient.h -o build/moc_test_AppleMusicClient.cpp
g++ -std=c++20 -O2 -Wall -Wextra -fPIC -I/usr/include/qt6 -I/usr/include/qt6/QtCore -Isrc -Isrc/core \
  build/moc_test_TokenStore.cpp src/core/HttpClient.cpp src/core/TokenStore.cpp \
  tests/test_token_api.cpp -lQt6Core -lcurl -o build/test_token_api

g++ -std=c++20 -O2 -Wall -Wextra -fPIC -I/usr/include/qt6 -I/usr/include/qt6/QtCore -Isrc -Isrc/core \
  build/moc_test_AppleMusicClient.cpp build/moc_test_TokenStore.cpp src/core/HttpClient.cpp \
  src/core/TokenStore.cpp src/core/LocalCache.cpp src/core/LyricsParser.cpp \
  src/core/AppleMusicClient.cpp tests/test_lyrics_cache.cpp -lQt6Core -lcurl -lsqlite3 \
  -o build/test_lyrics_cache

g++ -std=c++20 -O2 -Wall -Wextra -fPIC -I/usr/include/qt6 -I/usr/include/qt6/QtCore -Isrc -Isrc/core \
  build/moc_test_AppleMusicClient.cpp build/moc_test_TokenStore.cpp src/core/HttpClient.cpp \
  src/core/TokenStore.cpp src/core/LocalCache.cpp src/core/LyricsParser.cpp \
  src/core/AppleMusicClient.cpp tests/test_stations.cpp -lQt6Core -lcurl -lsqlite3 \
  -o build/test_stations

g++ -std=c++20 -O2 -Wall -Wextra -fPIC -I/usr/include/qt6 -I/usr/include/qt6/QtCore -Isrc -Isrc/core \
  build/moc_test_AppleMusicClient.cpp build/moc_test_TokenStore.cpp \
  src/core/TokenStore.cpp src/core/LocalCache.cpp src/core/LyricsParser.cpp \
  src/core/AppleMusicClient.cpp tests/test_pagination.cpp -lQt6Core -lcurl -lsqlite3 \
  -o build/test_pagination

g++ -std=c++20 -O2 -Wall -Wextra -fPIC -I/usr/include/qt6 -I/usr/include/qt6/QtCore \
  -Isrc -Isrc/audio src/audio/WidevineLicense.cpp src/audio/HlsPlaylist.cpp \
  tests/test_widevine_license.cpp -lQt6Core -o build/test_widevine_license

"$MOC" src/linux/DiscordRpc.h -o build/moc_test_DiscordRpc.cpp
g++ -std=c++20 -O2 -Wall -Wextra -fPIC -I/usr/include/qt6 -I/usr/include/qt6/QtCore -Isrc \
  build/moc_test_DiscordRpc.cpp src/linux/DiscordRpc.cpp tests/test_discord.cpp \
  -lQt6Core -pthread -o build/test_discord

./build/test_cdm
./build/test_audio_dsp
./build/test_audio_pipeline
./build/test_token_api
./build/test_lyrics_cache
./build/test_stations
./build/test_pagination
./build/test_widevine_license
./build/test_discord

rm -rf /tmp/orchard-cdm-test-storage ~/.config/orchard-test ~/.cache/orchard-cache-test
echo "All Orchard tests passed."

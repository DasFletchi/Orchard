QT += core gui qml quick quickcontrols2 dbus network svg
CONFIG += c++20 link_pkgconfig
PKGCONFIG += gstreamer-1.0 gstreamer-app-1.0 libcurl sqlite3
TARGET = orchard
DESTDIR = $$PWD/build/bin

INCLUDEPATH += \
    $$PWD/third_party/cdm \
    $$PWD/src \
    $$PWD/src/audio \
    $$PWD/src/core \
    $$PWD/src/linux \
    $$PWD/src/ui

LIBS += -ldl -lpthread

HEADERS += \
    $$PWD/src/audio/AudioPlayer.h \
    $$PWD/src/audio/HlsPlaylist.h \
    $$PWD/src/audio/Mp4Decryptor.h \
    $$PWD/src/audio/PeakLimiter.h \
    $$PWD/src/audio/PeakLimiterElement.h \
    $$PWD/src/audio/SoundFx.h \
    $$PWD/src/audio/WidevineCdmHost.h \
    $$PWD/src/audio/WidevineLicense.h \
    $$PWD/src/core/AppleMusicClient.h \
    $$PWD/src/core/HttpClient.h \
    $$PWD/src/core/LocalCache.h \
    $$PWD/src/core/LyricsParser.h \
    $$PWD/src/core/TokenStore.h \
    $$PWD/src/linux/DiscordRpc.h \
    $$PWD/src/linux/MprisController.h \
    $$PWD/src/ui/AppController.h \
    $$PWD/src/ui/ArtworkProvider.h

SOURCES += \
    $$PWD/src/audio/AudioPlayer.cpp \
    $$PWD/src/audio/HlsPlaylist.cpp \
    $$PWD/src/audio/Mp4Decryptor.cpp \
    $$PWD/src/audio/PeakLimiter.cpp \
    $$PWD/src/audio/PeakLimiterElement.cpp \
    $$PWD/src/audio/WidevineCdmHost.cpp \
    $$PWD/src/audio/WidevineLicense.cpp \
    $$PWD/src/core/AppleMusicClient.cpp \
    $$PWD/src/core/HttpClient.cpp \
    $$PWD/src/core/LocalCache.cpp \
    $$PWD/src/core/LyricsParser.cpp \
    $$PWD/src/core/TokenStore.cpp \
    $$PWD/src/linux/DiscordRpc.cpp \
    $$PWD/src/linux/MprisController.cpp \
    $$PWD/src/main.cpp \
    $$PWD/src/ui/AppController.cpp \
    $$PWD/src/ui/ArtworkProvider.cpp

RESOURCES += $$PWD/qml/qml.qrc

# Embed QML bytecode in the resource so a cold start does not compile QML.
CONFIG += qtquickcompiler

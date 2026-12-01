#include <QCoreApplication>

#include <cassert>
#include <cstdio>

#include "core/AppleMusicClient.h"

int main(int argc, char* argv[]) {
  QCoreApplication app(argc, argv);

  // Recommendation feed: the personal mixes sit inside relationships.contents.
  const QByteArray recommendations = R"({
    "data": [
      {
        "id": "rec-1",
        "type": "personal-recommendation",
        "attributes": { "title": "Favoriten-Mix" },
        "relationships": {
          "contents": {
            "data": [
              { "id": "ra.u-fav", "type": "stations",
                "attributes": { "name": "Favoriten-Mix", "isLive": false,
                  "artwork": { "url": "https://example.com/{w}x{h}bb.jpg",
                               "bgColor": "112233" } } },
              { "id": "pl.pm-chill", "type": "playlists",
                "attributes": { "name": "Chill-Mix",
                  "artwork": { "url": "https://example.com/{w}x{h}bb.jpg" } } }
            ]
          }
        }
      }
    ]
  })";
  const auto mixes = orchard::AppleMusicClient::parseStations(recommendations);
  assert(mixes.size() == 2);
  assert(mixes[0].id == QStringLiteral("ra.u-fav"));
  assert(mixes[0].title == QStringLiteral("Favoriten-Mix"));
  assert(mixes[0].artworkUrl == QStringLiteral("https://example.com/480x480bb.jpg"));
  assert(mixes[0].bgColorHex == QStringLiteral("#112233"));
  assert(!mixes[0].isLive);
  assert(!mixes[0].isPlaylist);

  // Made-for-You mixes arrive as playlists (`pl.pm-…`), not stations.
  assert(mixes[1].id == QStringLiteral("pl.pm-chill"));
  assert(mixes[1].title == QStringLiteral("Chill-Mix"));
  assert(mixes[1].isPlaylist);
  assert(!mixes[1].isLive);

  // Personal station list: flat data[], live radio filtered, duplicates merged.
  const QByteArray personal = R"({
    "data": [
      { "id": "ra.u-me", "type": "stations",
        "attributes": { "name": "Dein Sender", "isLive": false } },
      { "id": "ra.1", "type": "stations",
        "attributes": { "name": "Apple Music 1", "isLive": true } },
      { "id": "ra.u-me", "type": "stations",
        "attributes": { "name": "Dein Sender", "isLive": false } }
    ]
  })";
  const auto station = orchard::AppleMusicClient::parseStations(personal);
  assert(station.size() == 1);
  assert(station[0].id == QStringLiteral("ra.u-me"));

  // Malformed or empty bodies must not crash the loader.
  assert(orchard::AppleMusicClient::parseStations(QByteArray("{}")).isEmpty());
  assert(orchard::AppleMusicClient::parseStations(QByteArray("not json")).isEmpty());
  assert(orchard::AppleMusicClient::parseStations(QByteArray()).isEmpty());

  std::printf("station parsing ok: for-you=%lld personal=%lld\n",
              static_cast<long long>(mixes.size()), static_cast<long long>(station.size()));
  return 0;
}

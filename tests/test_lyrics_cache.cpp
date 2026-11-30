#include <QCoreApplication>
#include <cassert>
#include <iostream>

#include "../src/core/AppleMusicClient.h"
#include "../src/core/LocalCache.h"
#include "../src/core/LyricsParser.h"
#include "../src/core/TokenStore.h"

int main(int argc, char* argv[]) {
  QCoreApplication app(argc, argv);
  app.setApplicationName(QStringLiteral("orchard-cache-test"));

  const QString ttml = QStringLiteral(R"(
    <tt xmlns="http://www.w3.org/ns/ttml">
      <body>
        <div>
          <p begin="0:12.340" end="0:15.500"><span>First</span> <span>line</span></p>
          <p begin="16.250s" end="19.000s">Second line</p>
        </div>
      </body>
    </tt>
  )");

  bool synced = false;
  const auto lines = orchard::LyricsParser::parseTtml(ttml, &synced);
  assert(synced);
  assert(lines.size() == 2);
  assert(lines[0].startMs == 12340);
  assert(lines[0].text == QStringLiteral("First line"));
  assert(lines[1].startMs == 16250);

  orchard::LocalCache cache;
  assert(cache.open());
  cache.put(QStringLiteral("test:key"), QStringLiteral("{\"ok\":true}"));
  const auto val = cache.get(QStringLiteral("test:key"));
  assert(val.has_value() && *val == QStringLiteral("{\"ok\":true}"));
  cache.remove(QStringLiteral("test:key"));

  std::cout << "LyricsParser + LocalCache OK\n";
  return 0;
}

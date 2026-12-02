#include <QCoreApplication>
#include <QStandardPaths>
#include <cassert>
#include <iostream>
#include <sqlite3.h>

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
  qint64 age = -1;
  const auto fresh = cache.get(QStringLiteral("test:key"), 60, &age);
  assert(fresh.has_value() && age >= 0 && age <= 5);

  // Age the row directly, then verify the freshness filter hides it while the
  // unfiltered read still reports its age. This is what keeps a five-minute
  // library cache from being treated as fresh forever.
  const QString dbPath =
      QStandardPaths::writableLocation(QStandardPaths::CacheLocation) +
      QStringLiteral("/orchard.db");
  sqlite3* raw = nullptr;
  assert(sqlite3_open(dbPath.toUtf8().constData(), &raw) == SQLITE_OK);
  assert(sqlite3_exec(raw,
                      "UPDATE kv_cache SET updated_at=updated_at-1000 WHERE key='test:key';",
                      nullptr, nullptr, nullptr) == SQLITE_OK);
  sqlite3_close(raw);
  assert(!cache.get(QStringLiteral("test:key"), 60));
  age = -1;
  const auto stale = cache.get(QStringLiteral("test:key"), -1, &age);
  assert(stale.has_value() && age >= 995);

  cache.remove(QStringLiteral("test:key"));

  std::cout << "LyricsParser + LocalCache OK\n";
  return 0;
}

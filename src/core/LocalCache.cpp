#include "LocalCache.h"

#include <QDir>
#include <QStandardPaths>

#include <sqlite3.h>
#include <ctime>
#include <mutex>

namespace orchard {

struct LocalCache::Impl {
  sqlite3* db = nullptr;
  std::mutex mutex;
};

LocalCache::LocalCache() : impl_(new Impl()) {}

LocalCache::~LocalCache() {
  if (impl_->db) {
    sqlite3_close(impl_->db);
    impl_->db = nullptr;
  }
  delete impl_;
}

bool LocalCache::open() {
  std::lock_guard<std::mutex> lock(impl_->mutex);
  if (impl_->db) return true;

  const QString dir = QStandardPaths::writableLocation(QStandardPaths::CacheLocation);
  QDir().mkpath(dir);
  const QString dbPath = dir + QStringLiteral("/orchard.db");

  if (sqlite3_open(dbPath.toUtf8().constData(), &impl_->db) != SQLITE_OK) {
    return false;
  }

  const char* kSql =
      "PRAGMA journal_mode=WAL;"
      "CREATE TABLE IF NOT EXISTS kv_cache ("
      "  key TEXT PRIMARY KEY,"
      "  value TEXT NOT NULL,"
      "  updated_at INTEGER NOT NULL"
      ");";
  return sqlite3_exec(impl_->db, kSql, nullptr, nullptr, nullptr) == SQLITE_OK;
}

void LocalCache::put(const QString& key, const QString& jsonValue) {
  std::lock_guard<std::mutex> lock(impl_->mutex);
  if (!impl_->db) return;

  const char* sql =
      "INSERT INTO kv_cache (key, value, updated_at) VALUES (?, ?, ?) "
      "ON CONFLICT(key) DO UPDATE SET value=excluded.value, updated_at=excluded.updated_at;";
  sqlite3_stmt* stmt = nullptr;
  if (sqlite3_prepare_v2(impl_->db, sql, -1, &stmt, nullptr) != SQLITE_OK) return;

  const QByteArray k = key.toUtf8();
  const QByteArray v = jsonValue.toUtf8();
  sqlite3_bind_text(stmt, 1, k.constData(), k.size(), SQLITE_TRANSIENT);
  sqlite3_bind_text(stmt, 2, v.constData(), v.size(), SQLITE_TRANSIENT);
  sqlite3_bind_int64(stmt, 3, static_cast<sqlite3_int64>(std::time(nullptr)));
  sqlite3_step(stmt);
  sqlite3_finalize(stmt);
}

std::optional<QString> LocalCache::get(const QString& key,
                                      qint64 maxAgeSeconds,
                                      qint64* ageSeconds) const {
  std::lock_guard<std::mutex> lock(impl_->mutex);
  if (!impl_->db) return std::nullopt;

  const char* sql = "SELECT value, updated_at FROM kv_cache WHERE key = ? LIMIT 1;";
  sqlite3_stmt* stmt = nullptr;
  if (sqlite3_prepare_v2(impl_->db, sql, -1, &stmt, nullptr) != SQLITE_OK) return std::nullopt;

  const QByteArray k = key.toUtf8();
  sqlite3_bind_text(stmt, 1, k.constData(), k.size(), SQLITE_TRANSIENT);

  std::optional<QString> result;
  if (sqlite3_step(stmt) == SQLITE_ROW) {
    const qint64 updatedAt = sqlite3_column_int64(stmt, 1);
    const qint64 now = static_cast<qint64>(std::time(nullptr));
    const qint64 age = now - updatedAt;
    if (ageSeconds) *ageSeconds = age;
    if (maxAgeSeconds < 0 || age <= maxAgeSeconds) {
      const char* txt = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 0));
      const int len = sqlite3_column_bytes(stmt, 0);
      if (txt) {
        result = QString::fromUtf8(txt, len);
      }
    }
  }
  sqlite3_finalize(stmt);
  return result;
}

void LocalCache::remove(const QString& key) {
  std::lock_guard<std::mutex> lock(impl_->mutex);
  if (!impl_->db) return;

  sqlite3_stmt* stmt = nullptr;
  if (sqlite3_prepare_v2(impl_->db, "DELETE FROM kv_cache WHERE key = ?;", -1, &stmt, nullptr) !=
      SQLITE_OK) {
    return;
  }
  const QByteArray k = key.toUtf8();
  sqlite3_bind_text(stmt, 1, k.constData(), k.size(), SQLITE_TRANSIENT);
  sqlite3_step(stmt);
  sqlite3_finalize(stmt);
}

}  // namespace orchard

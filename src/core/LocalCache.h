#pragma once

#include <QString>
#include <optional>

namespace orchard {

/**
 * Lightweight SQLite key-value cache for instant cold starts and persistent player settings.
 */
class LocalCache final {
 public:
  LocalCache();
  ~LocalCache();

  LocalCache(const LocalCache&) = delete;
  LocalCache& operator=(const LocalCache&) = delete;

  bool open();
  void put(const QString& key, const QString& jsonValue);
  /// Returns the cached value and, when `ageSeconds` is given, how old it is.
  /// `maxAgeSeconds` filters the result; a negative value disables the filter.
  std::optional<QString> get(const QString& key,
                             qint64 maxAgeSeconds = -1,
                             qint64* ageSeconds = nullptr) const;
  void remove(const QString& key);

 private:
  struct Impl;
  Impl* impl_ = nullptr;
};

}  // namespace orchard

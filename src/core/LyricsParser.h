#pragma once

#include <QString>
#include <QVector>

namespace orchard {

struct LyricLine {
  qint64 startMs = -1;
  qint64 endMs = -1;
  QString text;
};

/**
 * Parses Apple Music TTML (time-synced and plain-text) lyric payloads.
 */
class LyricsParser {
 public:
  static QVector<LyricLine> parseTtml(const QString& ttmlXml, bool* isSyncedOut = nullptr);
  static qint64 parseTimestampMs(const QString& ts);
};

}  // namespace orchard

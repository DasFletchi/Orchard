#include "LyricsParser.h"

#include <QStringList>
#include <QXmlStreamReader>

#include <algorithm>

namespace orchard {

qint64 LyricsParser::parseTimestampMs(const QString& raw) {
  const QString ts = raw.trimmed();
  if (ts.isEmpty()) return -1;

  if (ts.endsWith(QStringLiteral("ms"))) {
    bool ok = false;
    const double ms = ts.chopped(2).toDouble(&ok);
    return ok ? static_cast<qint64>(ms) : -1;
  }
  if (ts.endsWith(QLatin1Char('s'))) {
    bool ok = false;
    const double sec = ts.chopped(1).toDouble(&ok);
    return ok ? static_cast<qint64>(sec * 1000.0) : -1;
  }

  // Handle MM:SS.mmm or HH:MM:SS.mmm
  const QStringList parts = ts.split(QLatin1Char(':'));
  if (parts.size() == 1) {
    bool ok = false;
    const double sec = parts[0].toDouble(&ok);
    return ok ? static_cast<qint64>(sec * 1000.0) : -1;
  }
  if (parts.size() == 2) {
    bool okM = false, okS = false;
    const double m = parts[0].toDouble(&okM);
    const double s = parts[1].toDouble(&okS);
    return (okM && okS) ? static_cast<qint64>((m * 60.0 + s) * 1000.0) : -1;
  }
  if (parts.size() == 3) {
    bool okH = false, okM = false, okS = false;
    const double h = parts[0].toDouble(&okH);
    const double m = parts[1].toDouble(&okM);
    const double s = parts[2].toDouble(&okS);
    return (okH && okM && okS) ? static_cast<qint64>((h * 3600.0 + m * 60.0 + s) * 1000.0) : -1;
  }
  return -1;
}

QVector<LyricLine> LyricsParser::parseTtml(const QString& ttmlXml, bool* isSyncedOut) {
  QVector<LyricLine> lines;
  bool anySynced = false;

  QXmlStreamReader xml(ttmlXml);
  bool insideP = false;
  LyricLine current;
  QString accumulated;

  while (!xml.atEnd()) {
    xml.readNext();
    if (xml.isStartElement()) {
      if (xml.name() == QLatin1String("p")) {
        insideP = true;
        current = {};
        accumulated.clear();
        const auto attrs = xml.attributes();
        current.startMs = parseTimestampMs(attrs.value(QLatin1String("begin")).toString());
        current.endMs = parseTimestampMs(attrs.value(QLatin1String("end")).toString());
        if (current.startMs >= 0) anySynced = true;
      } else if (insideP && xml.name() == QLatin1String("span")) {
        // Ignore background/translation annotations unless plain text, keep spacing clean.
        const QString role = xml.attributes().value(QLatin1String("role")).toString();
        if (role == QLatin1String("x-translation") || role == QLatin1String("x-roman")) {
          xml.skipCurrentElement();
        }
      }
    } else if (xml.isCharacters() && insideP && !xml.isWhitespace()) {
      if (!accumulated.isEmpty() && !accumulated.endsWith(QLatin1Char(' '))) {
        accumulated += QLatin1Char(' ');
      }
      accumulated += xml.text().toString().trimmed();
    } else if (xml.isEndElement() && xml.name() == QLatin1String("p") && insideP) {
      insideP = false;
      current.text = accumulated.simplified();
      if (!current.text.isEmpty()) {
        lines.push_back(current);
      }
    }
  }

  if (anySynced) {
    std::stable_sort(lines.begin(), lines.end(),
                     [](const LyricLine& a, const LyricLine& b) { return a.startMs < b.startMs; });
  }
  if (isSyncedOut) *isSyncedOut = anySynced;
  return lines;
}

}  // namespace orchard

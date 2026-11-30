#pragma once

#include <QObject>
#include <QString>
#include <QVariantMap>

namespace orchard {

class AppController;

/**
 * Exposes `org.mpris.MediaPlayer2` and `org.mpris.MediaPlayer2.Player` on the session
 * D-Bus so KDE Plasma media widgets, lockscreen, and hardware media keys control Orchard.
 */
class MprisController final : public QObject {
  Q_OBJECT

 public:
  explicit MprisController(AppController* controller, QObject* parent = nullptr);
  ~MprisController() override;

  void notifyTrackChanged();
  void notifyPlaybackStateChanged();
  void notifySeeked(qint64 positionMs);

 private:
  void emitPropertiesChanged(const QString& interfaceName, const QVariantMap& changed);
  QVariantMap buildMetadata() const;
  QString playbackStatusString() const;

  AppController* controller_;
  bool registered_ = false;
};

}  // namespace orchard

#include "MprisController.h"

#include <QDBusAbstractAdaptor>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusObjectPath>

#include "../ui/AppController.h"

namespace orchard {

namespace {

class MprisRootAdaptor final : public QDBusAbstractAdaptor {
  Q_OBJECT
  Q_CLASSINFO("D-Bus Interface", "org.mpris.MediaPlayer2")
  Q_PROPERTY(bool CanQuit READ canQuit CONSTANT)
  Q_PROPERTY(bool CanRaise READ canRaise CONSTANT)
  Q_PROPERTY(bool HasTrackList READ hasTrackList CONSTANT)
  Q_PROPERTY(QString Identity READ identity CONSTANT)
  Q_PROPERTY(QString DesktopEntry READ desktopEntry CONSTANT)
  Q_PROPERTY(QStringList SupportedUriSchemes READ supportedUriSchemes CONSTANT)
  Q_PROPERTY(QStringList SupportedMimeTypes READ supportedMimeTypes CONSTANT)

 public:
  explicit MprisRootAdaptor(AppController* ctrl, QObject* parent)
      : QDBusAbstractAdaptor(parent), ctrl_(ctrl) {}

  bool canQuit() const { return true; }
  bool canRaise() const { return true; }
  bool hasTrackList() const { return false; }
  QString identity() const { return QStringLiteral("Orchard"); }
  QString desktopEntry() const { return QStringLiteral("orchard"); }
  QStringList supportedUriSchemes() const { return {QStringLiteral("https")}; }
  QStringList supportedMimeTypes() const { return {QStringLiteral("audio/mp4")}; }

 public slots:
  void Raise() { emit ctrl_->raiseRequested(); }
  void Quit() { emit ctrl_->quitRequested(); }

 private:
  AppController* ctrl_;
};

class MprisPlayerAdaptor final : public QDBusAbstractAdaptor {
  Q_OBJECT
  Q_CLASSINFO("D-Bus Interface", "org.mpris.MediaPlayer2.Player")
  Q_PROPERTY(QString PlaybackStatus READ playbackStatus)
  Q_PROPERTY(QString LoopStatus READ loopStatus WRITE setLoopStatus)
  Q_PROPERTY(double Rate READ rate WRITE setRate)
  Q_PROPERTY(bool Shuffle READ shuffle WRITE setShuffle)
  Q_PROPERTY(QVariantMap Metadata READ metadata)
  Q_PROPERTY(double Volume READ volume WRITE setVolume)
  Q_PROPERTY(qlonglong Position READ position)
  Q_PROPERTY(double MinimumRate READ minimumRate CONSTANT)
  Q_PROPERTY(double MaximumRate READ maximumRate CONSTANT)
  Q_PROPERTY(bool CanGoNext READ canGoNext CONSTANT)
  Q_PROPERTY(bool CanGoPrevious READ canGoPrevious CONSTANT)
  Q_PROPERTY(bool CanPlay READ canPlay CONSTANT)
  Q_PROPERTY(bool CanPause READ canPause CONSTANT)
  Q_PROPERTY(bool CanSeek READ canSeek CONSTANT)
  Q_PROPERTY(bool CanControl READ canControl CONSTANT)

 public:
  MprisPlayerAdaptor(AppController* ctrl,
                     std::function<QVariantMap()> metaFn,
                     std::function<QString()> statusFn,
                     QObject* parent)
      : QDBusAbstractAdaptor(parent),
        ctrl_(ctrl),
        metaFn_(std::move(metaFn)),
        statusFn_(std::move(statusFn)) {}

  QString playbackStatus() const { return statusFn_(); }
  QString loopStatus() const {
    return ctrl_->repeatMode() ? QStringLiteral("Playlist") : QStringLiteral("None");
  }
  void setLoopStatus(const QString& val) {
    ctrl_->setRepeatMode(val != QLatin1String("None"));
  }
  double rate() const { return 1.0; }
  void setRate(double) {}
  bool shuffle() const { return ctrl_->shuffleMode(); }
  void setShuffle(bool s) { ctrl_->setShuffleMode(s); }
  QVariantMap metadata() const { return metaFn_(); }
  double volume() const { return ctrl_->volume(); }
  void setVolume(double v) { ctrl_->setVolume(v); }
  qlonglong position() const { return ctrl_->positionMs() * 1000LL; }
  double minimumRate() const { return 1.0; }
  double maximumRate() const { return 1.0; }
  bool canGoNext() const { return true; }
  bool canGoPrevious() const { return true; }
  bool canPlay() const { return true; }
  bool canPause() const { return true; }
  bool canSeek() const { return true; }
  bool canControl() const { return true; }

 public slots:
  void Next() { ctrl_->nextTrack(); }
  void Previous() { ctrl_->previousTrack(); }
  void Pause() { ctrl_->pause(); }
  void PlayPause() { ctrl_->togglePlayPause(); }
  void Stop() { ctrl_->stop(); }
  void Play() { ctrl_->resume(); }
  void Seek(qlonglong offsetUs) { ctrl_->seekMs(ctrl_->positionMs() + (offsetUs / 1000LL)); }
  void SetPosition(const QDBusObjectPath&, qlonglong positionUs) {
    ctrl_->seekMs(positionUs / 1000LL);
  }
  void OpenUri(const QString&) {}

 signals:
  void Seeked(qlonglong Position);

 private:
  AppController* ctrl_;
  std::function<QVariantMap()> metaFn_;
  std::function<QString()> statusFn_;
};

}  // namespace

MprisController::MprisController(AppController* controller, QObject* parent)
    : QObject(parent), controller_(controller) {
  new MprisRootAdaptor(controller_, this);
  new MprisPlayerAdaptor(
      controller_, [this]() { return buildMetadata(); },
      [this]() { return playbackStatusString(); }, this);

  auto bus = QDBusConnection::sessionBus();
  if (bus.registerService(QStringLiteral("org.mpris.MediaPlayer2.orchard")) &&
      bus.registerObject(QStringLiteral("/org/mpris/MediaPlayer2"), this)) {
    registered_ = true;
  }
}

MprisController::~MprisController() {
  if (registered_) {
    QDBusConnection::sessionBus().unregisterObject(QStringLiteral("/org/mpris/MediaPlayer2"));
    QDBusConnection::sessionBus().unregisterService(QStringLiteral("org.mpris.MediaPlayer2.orchard"));
  }
}

QString MprisController::playbackStatusString() const {
  if (controller_->isPlaying()) return QStringLiteral("Playing");
  if (controller_->hasActiveTrack() && controller_->isPaused()) return QStringLiteral("Paused");
  return QStringLiteral("Stopped");
}

QVariantMap MprisController::buildMetadata() const {
  const QVariantMap cur = controller_->currentTrack();
  if (cur.isEmpty()) return {};

  QVariantMap meta;
  const QString id = cur.value(QStringLiteral("id")).toString();
  const QString safeId = id.isEmpty() ? QStringLiteral("none") : id;
  meta[QStringLiteral("mpris:trackid")] = QVariant::fromValue(QDBusObjectPath(
      QStringLiteral("/org/mpris/MediaPlayer2/Track/") +
      QString::fromLatin1(safeId.toUtf8().toHex())));
  meta[QStringLiteral("mpris:length")] =
      static_cast<qlonglong>(controller_->durationMs() * 1000LL);
  const QString art = cur.value(QStringLiteral("artworkUrl")).toString();
  if (!art.isEmpty()) {
    meta[QStringLiteral("mpris:artUrl")] = art;
  }
  meta[QStringLiteral("xesam:title")] = cur.value(QStringLiteral("title")).toString();
  meta[QStringLiteral("xesam:artist")] =
      QStringList{cur.value(QStringLiteral("artist")).toString()};
  meta[QStringLiteral("xesam:album")] = cur.value(QStringLiteral("album")).toString();
  return meta;
}

void MprisController::emitPropertiesChanged(const QString& interfaceName,
                                            const QVariantMap& changed) {
  if (!registered_) return;
  QDBusMessage sig = QDBusMessage::createSignal(
      QStringLiteral("/org/mpris/MediaPlayer2"),
      QStringLiteral("org.freedesktop.DBus.Properties"),
      QStringLiteral("PropertiesChanged"));
  sig << interfaceName << changed << QStringList{};
  QDBusConnection::sessionBus().send(sig);
}

void MprisController::notifyTrackChanged() {
  QVariantMap changed;
  changed[QStringLiteral("Metadata")] = buildMetadata();
  changed[QStringLiteral("PlaybackStatus")] = playbackStatusString();
  emitPropertiesChanged(QStringLiteral("org.mpris.MediaPlayer2.Player"), changed);
}

void MprisController::notifyPlaybackStateChanged() {
  QVariantMap changed;
  changed[QStringLiteral("PlaybackStatus")] = playbackStatusString();
  emitPropertiesChanged(QStringLiteral("org.mpris.MediaPlayer2.Player"), changed);
}

void MprisController::notifySeeked(qint64 positionMs) {
  if (!registered_) return;
  QDBusMessage sig = QDBusMessage::createSignal(
      QStringLiteral("/org/mpris/MediaPlayer2"),
      QStringLiteral("org.mpris.MediaPlayer2.Player"),
      QStringLiteral("Seeked"));
  sig << static_cast<qlonglong>(positionMs * 1000LL);
  QDBusConnection::sessionBus().send(sig);
}

}  // namespace orchard

#include "MprisController.moc"

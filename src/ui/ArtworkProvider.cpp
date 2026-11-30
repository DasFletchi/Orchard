#include "ArtworkProvider.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QImage>
#include <QRunnable>
#include <QSemaphore>
#include <QStandardPaths>
#include <QThreadPool>

#include <atomic>

#include "../core/HttpClient.h"

namespace orchard {

namespace {

// Cap concurrent CDN fetches to 6 so mzstatic.com never resets connections.
QSemaphore& downloadSemaphore() {
  static QSemaphore sem(6);
  return sem;
}

QThreadPool& artworkPool() {
  static QThreadPool pool;
  static bool configured = [] {
    pool.setMaxThreadCount(6);
    return true;
  }();
  (void)configured;
  return pool;
}

class ArtworkResponse final : public QQuickImageResponse, public QRunnable {
 public:
  ArtworkResponse(QString url, QSize requestedSize, QString cacheDir)
      : url_(std::move(url)), requestedSize_(requestedSize), cacheDir_(std::move(cacheDir)) {
    setAutoDelete(false);
  }

  QQuickTextureFactory* textureFactory() const override {
    return image_.isNull() ? nullptr : QQuickTextureFactory::textureFactoryForImage(image_);
  }

  QString errorString() const override { return error_; }

  void cancel() override { cancelled_.store(true, std::memory_order_relaxed); }

  void run() override {
    if (cancelled_.load(std::memory_order_relaxed) || url_.isEmpty()) {
      emit finished();
      return;
    }

    const QByteArray hash =
        QCryptographicHash::hash(url_.toUtf8(), QCryptographicHash::Sha256).toHex();
    const QString cachePath = cacheDir_ + QLatin1Char('/') + QString::fromLatin1(hash) + QStringLiteral(".img");

    QImage img;
    if (QFile::exists(cachePath)) {
      img.load(cachePath);
    }

    if (img.isNull()) {
      downloadSemaphore().acquire();
      if (!cancelled_.load(std::memory_order_relaxed)) {
        const HttpResponse resp = HttpClient::get(url_.toStdString(), {}, &cancelled_);
        if (resp.ok() && !resp.body.empty()) {
          img.loadFromData(resp.body.data(), static_cast<int>(resp.body.size()));
          if (!img.isNull()) {
            const QString tmpPath = cachePath + QStringLiteral(".tmp");
            QFile out(tmpPath);
            if (out.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
              out.write(reinterpret_cast<const char*>(resp.body.data()),
                        static_cast<qsizetype>(resp.body.size()));
              out.close();
              QFile::rename(tmpPath, cachePath);
            }
          }
        } else if (!resp.error.empty()) {
          error_ = QString::fromStdString(resp.error);
        }
      }
      downloadSemaphore().release();
    }

    if (!img.isNull() && requestedSize_.isValid() && requestedSize_.width() > 0 &&
        requestedSize_.height() > 0 &&
        (img.width() > requestedSize_.width() || img.height() > requestedSize_.height())) {
      img = img.scaled(requestedSize_, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
    }

    image_ = img;
    emit finished();
  }

 private:
  QString url_;
  QSize requestedSize_;
  QString cacheDir_;
  QImage image_;
  QString error_;
  std::atomic<bool> cancelled_{false};
};

}  // namespace

ArtworkProvider::ArtworkProvider() {
  cacheDir_ =
      QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + QStringLiteral("/artwork");
  QDir().mkpath(cacheDir_);
}

QQuickImageResponse* ArtworkProvider::requestImageResponse(const QString& id,
                                                           const QSize& requestedSize) {
  auto* resp = new ArtworkResponse(id, requestedSize, cacheDir_);
  artworkPool().start(resp);
  return resp;
}

}  // namespace orchard

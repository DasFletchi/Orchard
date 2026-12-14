#include "ArtworkProvider.h"

#include <QCryptographicHash>
#include <QBuffer>
#include <QDir>
#include <QFile>
#include <QImage>
#include <QImageReader>
#include <QPainter>
#include <QPainterPath>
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

/// Decodes a cached or downloaded cover at (or just above) its display size.
/// A 640 px cover shown in a 72 px row used to be decoded at full resolution
/// and then scaled; libjpeg can skip most of that work when the reader knows
/// the target size up front. Large hero images keep the full decode so their
/// quality is unchanged.
QImage readScaled(QIODevice* device, const QSize& requestedSize) {
  if (!device) return {};
  QImageReader reader(device);
  reader.setAutoTransform(true);

  // Grid cards ask for width*2 (276 px on a 138 px tile), album headers up
  // to 336 px; both still benefit. A 640 px hero keeps the full decode.
  const bool thumbnail = requestedSize.isValid() && requestedSize.width() <= 512 &&
                         requestedSize.height() <= 512;
  const QSize source = reader.size();
  if (thumbnail && source.isValid()) {
    const QSize target = source.scaled(requestedSize, Qt::KeepAspectRatioByExpanding);
    if (target.width() < source.width() || target.height() < source.height()) {
      reader.setScaledSize(target);
    }
  }

  QImage img = reader.read();
  if (img.isNull() && device->isOpen() && device->seek(0)) {
    // Some formats do not support scaled decoding. Retry at full size so a
    // cover still appears instead of falling through to another download.
    QImageReader retry(device);
    retry.setAutoTransform(true);
    img = retry.read();
  }
  return img;
}

QImage readScaled(const QString& path, const QSize& requestedSize) {
  QFile file(path);
  if (!file.open(QIODevice::ReadOnly)) return {};
  return readScaled(&file, requestedSize);
}

QImage readScaled(const QByteArray& data, const QSize& requestedSize) {
  QBuffer buffer;
  buffer.setData(data);
  if (!buffer.open(QIODevice::ReadOnly)) return {};
  return readScaled(&buffer, requestedSize);
}

class ArtworkResponse final : public QQuickImageResponse, public QRunnable {
 public:
  ArtworkResponse(QString url, QSize requestedSize, QString cacheDir, bool round)
      : url_(std::move(url)),
        requestedSize_(requestedSize),
        cacheDir_(std::move(cacheDir)),
        round_(round) {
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
      img = readScaled(cachePath, requestedSize_);
    }

    if (img.isNull()) {
      downloadSemaphore().acquire();
      if (!cancelled_.load(std::memory_order_relaxed)) {
        const HttpResponse resp = HttpClient::get(url_.toStdString(), {}, &cancelled_);
        if (resp.ok() && !resp.body.empty()) {
          const QByteArray body(reinterpret_cast<const char*>(resp.body.data()),
                                static_cast<qsizetype>(resp.body.size()));
          img = readScaled(body, requestedSize_);
          if (!img.isNull()) {
            const QString tmpPath = cachePath + QStringLiteral(".tmp");
            QFile out(tmpPath);
            if (out.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
              out.write(body);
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

    if (round_ && !img.isNull()) img = roundImage(img);

    image_ = img;
    emit finished();
  }

 private:
  /// Center-crops the cover into a square and clears everything outside the
  /// circle. Artist pages and search cards then paint one pre-masked image;
  /// QML's rectangle clip cannot cut a child image to a round shape.
  static QImage roundImage(const QImage& source) {
    const int side = std::max(1, std::min(source.width(), source.height()));
    QImage square = source.scaled(side, side, Qt::KeepAspectRatioByExpanding,
                                  Qt::SmoothTransformation);
    const QRect crop((square.width() - side) / 2, (square.height() - side) / 2, side, side);
    square = square.copy(crop);

    QImage masked(side, side, QImage::Format_ARGB32_Premultiplied);
    masked.fill(Qt::transparent);
    QPainter painter(&masked);
    painter.setRenderHint(QPainter::Antialiasing, true);
    QPainterPath circle;
    circle.addEllipse(QRectF(0, 0, side, side));
    painter.setClipPath(circle);
    painter.drawImage(0, 0, square);
    painter.end();
    return masked;
  }

  QString url_;
  QSize requestedSize_;
  QString cacheDir_;
  bool round_ = false;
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
  // `round:` asks for the circular artist portrait; everything else stays a
  // normal square cover. The prefix is stripped before the URL is fetched.
  const bool round = id.startsWith(QStringLiteral("round:"));
  const QString url = round ? id.mid(6) : id;
  auto* resp = new ArtworkResponse(url, requestedSize, cacheDir_, round);
  artworkPool().start(resp);
  return resp;
}

}  // namespace orchard

#pragma once

#include <QQuickAsyncImageProvider>

namespace orchard {

/**
 * Asynchronous QML image provider (`image://art/<https_url>`) using libcurl
 * with persistent disk caching under `~/.cache/Orchard/artwork/` and bounded
 * concurrency so Apple's `mzstatic.com` CDN never drops multiplexed HTTP/2 streams.
 */
class ArtworkProvider final : public QQuickAsyncImageProvider {
 public:
  explicit ArtworkProvider();
  QQuickImageResponse* requestImageResponse(const QString& id,
                                            const QSize& requestedSize) override;

 private:
  QString cacheDir_;
};

}  // namespace orchard

#pragma once

#include "art/CachedNetworkFactory.h"
#include "art/DeadLinks.h"
#include "art/LocalPictures.h"

#include <QColor>
#include <QImage>
#include <QPointer>
#include <QQuickAsyncImageProvider>
#include <QQuickImageResponse>
#include <QSize>
#include <QString>
#include <QUrl>

#include <memory>

class QNetworkAccessManager;
class QNetworkReply;

namespace halo::app {

/// Artwork drawn as sharply as the screen allows: `image://art/<w>x<h>/<url>`
/// fetches the picture at `<url>` (percent-encoded; http, https, or a file in
/// a folder `LocalPictures` allows) for a frame of `w` by `h` device pixels, through the same disk
/// cache as Qt's own image loading, keeps the part that fills the frame
/// (`PreserveAspectCrop`'s crop) and area-averages it to exactly that size
/// (`areaScale`), so it lands on the screen one to one. Qt's own path shrinks
/// with a softer filter and leaves the last step to the GPU, which reads as
/// blur next to Windows' own image scaling.
///
/// Requests run on Qt Quick's image loading thread, each with that thread's
/// network manager; picture bytes are untrusted, so a download is capped and
/// a picture must decode within bounds. The size rides in the address rather
/// than in `sourceSize`, which is whole logical pixels that Qt then scales by
/// the screen's ratio, so it cannot name a frame such as 215 device pixels at
/// 125%. A size of `0x0` brings the picture back as it is. A link that failed
/// for good earlier in the session (`DeadLinks`) fails again at once, so its
/// card moves on to its fallback without waiting on the network. The size may end
/// in `,<percent>`, where a taller picture is cut: `<w>x<h>,20/<url>` keeps
/// the part a fifth of the way down rather than the middle. In
/// `,ink<rrggbb>` it names the ink a black logo is drawn in, for a dark ground
/// (`readableOnDark`).
class ArtworkImageProvider final : public QQuickAsyncImageProvider {
public:
    static constexpr const char* kProviderId = "art";
    /// Larger downloads are abandoned: no poster or backdrop is this big.
    static constexpr qint64 kMaximumBytes = 24LL * 1024 * 1024;
    /// Larger pictures are not decoded at all.
    static constexpr int kMaximumSide = 8192;

    /// `pictures` outlives the provider.
    ArtworkImageProvider(QString cacheDirectory, const LocalPictures& pictures);

    QQuickImageResponse* requestImageResponse(const QString& id,
                                              const QSize& requestedSize) override;

private:
    CachedNetworkFactory factory_;
    const LocalPictures& pictures_;
    std::shared_ptr<DeadLinks> dead_ = std::make_shared<DeadLinks>();
};

/// What an `image://art/` address asks for.
struct ArtworkRequest {
    QUrl url;
    /// The frame in device pixels; 0 on a side for the picture's own.
    QSize frame;
    double alignY = 0.5;
    /// Not valid for a picture drawn as it is.
    QColor ink;
};

/// One picture on its way. Lives on the thread that asked for it.
class ArtworkResponse final : public QQuickImageResponse {
    Q_OBJECT

public:
    /// `dead` records the link when it fails for good; it may be null.
    ArtworkResponse(ArtworkRequest request, QNetworkAccessManager* network,
                    std::shared_ptr<DeadLinks> dead);

    [[nodiscard]] QQuickTextureFactory* textureFactory() const override;
    [[nodiscard]] QString errorString() const override { return error_; }
    void cancel() override;

private:
    void onReplyFinished();
    /// Turns the bytes into the frame-sized picture, or says why it cannot.
    void deliver(const QByteArray& bytes);
    /// Ends the response once, with a picture or an error.
    void finish(QImage image, QString error);

    ArtworkRequest request_;
    QPointer<QNetworkReply> reply_;
    std::shared_ptr<DeadLinks> dead_;
    QImage image_;
    QString error_;
    bool finished_ = false;
};

/// The picture in `bytes` cut and scaled to fill `requested` (either side 0
/// keeps the aspect from the other; both 0 keeps the picture's own size),
/// cutting a taller picture at `alignY` (`coverCrop`), or a null image with
/// `error` set. Exposed for tests.
[[nodiscard]] QImage decodeArtwork(const QByteArray& bytes, QSize requested, double alignY,
                                   QString* error);

}  // namespace halo::app

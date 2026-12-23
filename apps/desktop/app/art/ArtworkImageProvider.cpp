#include "art/ArtworkImageProvider.h"

#include "art/AreaScale.h"
#include "art/LogoInk.h"

#include <QBuffer>
#include <QFile>
#include <QImageReader>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QQuickTextureFactory>
#include <QTimer>

#include <cmath>
#include <memory>
#include <optional>
#include <utility>

namespace halo::app {

namespace {

using Qt::Literals::StringLiterals::operator""_s;

constexpr int kTransferTimeoutMilliseconds = 30'000;
constexpr QStringView kInkPrefix = u"ink";

/// One network manager per loading thread, made by the cache factory and
/// gone with the thread (destroyed on it, as a manager must be).
QNetworkAccessManager* managerFor(CachedNetworkFactory& factory) {
    thread_local std::unique_ptr<QNetworkAccessManager> manager;
    if (!manager) {
        manager.reset(factory.create(nullptr));
    }
    return manager.get();
}

/// The frame a picture of `source` size fills for `requested`.
QSize frameFor(QSize source, QSize requested) {
    if (requested.width() > 0 && requested.height() > 0) {
        return requested;
    }
    if (requested.width() > 0) {
        return {requested.width(),
                std::max(1, static_cast<int>(std::lround(static_cast<double>(source.height()) *
                                                         requested.width() / source.width())))};
    }
    if (requested.height() > 0) {
        return {std::max(1, static_cast<int>(std::lround(static_cast<double>(source.width()) *
                                                         requested.height() / source.height()))),
                requested.height()};
    }
    return source;
}

/// `<w>x<h>` as a frame no larger than a picture may be.
std::optional<QSize> parseFrame(QStringView text) {
    const qsizetype cross = text.indexOf(u'x');
    if (cross <= 0) {
        return std::nullopt;
    }
    bool wide = false;
    bool tall = false;
    const QSize frame(text.first(cross).toInt(&wide), text.sliced(cross + 1).toInt(&tall));
    constexpr int kMaximum = ArtworkImageProvider::kMaximumSide;
    const bool withinBounds = frame.width() >= 0 && frame.height() >= 0 &&
                              frame.width() <= kMaximum && frame.height() <= kMaximum;
    if (!wide || !tall || !withinBounds) {
        return std::nullopt;
    }
    return frame;
}

/// Reads one `,<option>` into `request`; false for one that means nothing.
bool parseOption(QStringView option, ArtworkRequest& request) {
    if (option.startsWith(kInkPrefix)) {
        request.ink = QColor::fromString(u"#%1"_s.arg(option.sliced(kInkPrefix.size())));
        return request.ink.isValid();
    }
    bool isNumber = false;
    const int percent = option.toInt(&isNumber);
    request.alignY = percent / 100.0;
    return isNumber && percent >= 0 && percent <= 100;
}

/// `<w>x<h>[,<percent>][,ink<rrggbb>]/<url>`; see `ArtworkImageProvider` for
/// why the size is not Qt's `requestedSize`.
std::optional<ArtworkRequest> parseRequest(const QString& id) {
    const qsizetype slash = id.indexOf(u'/');
    if (slash <= 0) {
        return std::nullopt;
    }
    const QList<QStringView> parts = QStringView(id).first(slash).split(u',');
    const std::optional<QSize> frame = parseFrame(parts.first());
    if (!frame) {
        return std::nullopt;
    }
    ArtworkRequest request;
    request.frame = *frame;
    for (const QStringView option : parts.sliced(1)) {
        if (!parseOption(option, request)) {
            return std::nullopt;
        }
    }
    request.url = QUrl(QUrl::fromPercentEncoding(id.sliced(slash + 1).toUtf8()));
    return request;
}

}  // namespace

QImage decodeArtwork(const QByteArray& bytes, QSize requested, double alignY, QString* error) {
    const auto fail = [error](const QString& why) {
        if (error != nullptr) {
            *error = why;
        }
        return QImage();
    };
    QBuffer buffer;
    buffer.setData(bytes);
    if (!buffer.open(QIODevice::ReadOnly)) {
        return fail(u"the picture could not be read"_s);
    }
    QImageReader reader(&buffer);
    reader.setAutoTransform(true);
    const QSize size = reader.size();
    if (!size.isValid() || size.isEmpty() || size.width() > ArtworkImageProvider::kMaximumSide ||
        size.height() > ArtworkImageProvider::kMaximumSide) {
        return fail(u"not a picture within bounds"_s);
    }
    // A photo stored turned, with a note to turn it upright: the clip and the
    // scaled size apply to the picture as stored, before it is turned, so a
    // crop worked out here would cut the wrong shape. Such pictures are rare
    // in artwork; it is read whole, upright, and cut afterwards.
    if (reader.transformation() != QImageIOHandler::TransformationNone) {
        const QImage whole = reader.read();
        if (whole.isNull()) {
            return fail(reader.errorString());
        }
        const QSize uprightFrame = frameFor(whole.size(), requested);
        return areaScale(whole.copy(coverCrop(whole.size(), uprightFrame, alignY)), uprightFrame);
    }
    const QSize frame = frameFor(size, requested);
    const QRect crop = coverCrop(size, frame, alignY);
    reader.setClipRect(crop);
    // A picture many times the frame (an add-on's original upload) is read
    // at twice the frame first, which the decoder does cheaply, then averaged.
    if (crop.width() > frame.width() * 3 && crop.height() > frame.height() * 3) {
        reader.setScaledSize(frame * 2);
    }
    const QImage decoded = reader.read();
    if (decoded.isNull()) {
        return fail(reader.errorString());
    }
    return areaScale(decoded, frame);
}

ArtworkImageProvider::ArtworkImageProvider(QString cacheDirectory, const LocalPictures& pictures)
    : factory_(std::move(cacheDirectory)), pictures_(pictures) {}

QQuickImageResponse* ArtworkImageProvider::requestImageResponse(const QString& id,
                                                                const QSize& requestedSize) {
    static_cast<void>(requestedSize);
    std::optional<ArtworkRequest> request = parseRequest(id);
    // Known dead: answered at once, without the network. A file outside the
    // app's own folders is refused the same way, before anything opens it.
    const bool refused = !request || dead_->contains(request->url.toString()) ||
                         (request->url.isLocalFile() && !pictures_.allows(request->url));
    // The response is the engine's to delete once it has finished.
    if (refused) {
        return new ArtworkResponse({}, nullptr, nullptr);  // NOLINT(cppcoreguidelines-owning-memory)
    }
    return new ArtworkResponse(  // NOLINT(cppcoreguidelines-owning-memory)
        std::move(*request), managerFor(factory_), dead_);
}

ArtworkResponse::ArtworkResponse(ArtworkRequest request, QNetworkAccessManager* network,
                                 std::shared_ptr<DeadLinks> dead)
    : request_(std::move(request)), dead_(std::move(dead)) {
    const QString scheme = request_.url.scheme().toLower();
    if (scheme == u"file"_s) {
        // Answered after this returns: the engine connects to `finished` first.
        QTimer::singleShot(0, this, [this, path = request_.url.toLocalFile()] {
            QFile file(path);
            if (!file.open(QIODevice::ReadOnly) || file.size() > ArtworkImageProvider::kMaximumBytes) {
                finish({}, u"the picture file could not be read"_s);
                return;
            }
            deliver(file.readAll());
        });
        return;
    }
    if ((scheme != u"http"_s && scheme != u"https"_s) || network == nullptr) {
        QTimer::singleShot(0, this, [this] { finish({}, u"not a picture address"_s); });
        return;
    }
    QNetworkRequest download(request_.url);
    download.setTransferTimeout(kTransferTimeoutMilliseconds);
    download.setAttribute(QNetworkRequest::CacheLoadControlAttribute, QNetworkRequest::PreferCache);
    reply_ = network->get(download);
    // Stop reading as soon as the download is known to be too large.
    connect(reply_, &QNetworkReply::downloadProgress, reply_, [reply = reply_](qint64 received, qint64 total) {
        if (reply && (received > ArtworkImageProvider::kMaximumBytes ||
                      total > ArtworkImageProvider::kMaximumBytes)) {
            reply->abort();
        }
    });
    connect(reply_, &QNetworkReply::finished, this, &ArtworkResponse::onReplyFinished);
}

void ArtworkResponse::onReplyFinished() {
    QNetworkReply* const reply = reply_;
    if (reply == nullptr) {
        return;
    }
    reply->deleteLater();
    if (reply->error() != QNetworkReply::NoError) {
        // Not there at all: remembered. Anything else (a timeout, no
        // network, a cancel) may pass, and is asked for again next time.
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (dead_ && (status == 404 || status == 410)) {
            dead_->add(request_.url.toString());
        }
        finish({}, reply->errorString());
        return;
    }
    deliver(reply->readAll());
}

void ArtworkResponse::deliver(const QByteArray& bytes) {
    QString error;
    QImage image = decodeArtwork(bytes, request_.frame, request_.alignY, &error);
    // The whole answer came and is not a picture: remembered.
    if (image.isNull() && dead_) {
        dead_->add(request_.url.toString());
    }
    if (!image.isNull() && request_.ink.isValid()) {
        image = readableOnDark(image, request_.ink);
    }
    finish(std::move(image), std::move(error));
}

void ArtworkResponse::finish(QImage image, QString error) {
    if (finished_) {
        return;
    }
    finished_ = true;
    image_ = std::move(image);
    error_ = image_.isNull() && error.isEmpty() ? u"the picture could not be loaded"_s : std::move(error);
    if (!image_.isNull()) {
        error_.clear();
    }
    emit finished();
}

void ArtworkResponse::cancel() {
    // The reply's own `finished` ends the response.
    if (reply_ != nullptr) {
        reply_->abort();
        return;
    }
    finish({}, u"cancelled"_s);
}

QQuickTextureFactory* ArtworkResponse::textureFactory() const {
    return QQuickTextureFactory::textureFactoryForImage(image_);
}

}  // namespace halo::app

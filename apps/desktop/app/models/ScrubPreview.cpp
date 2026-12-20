#include "models/ScrubPreview.h"

namespace halo::app {

void ScrubImageStore::set(QImage image) {
    const std::lock_guard lock(mutex_);
    image_ = std::move(image);
}

QImage ScrubImageStore::get() const {
    const std::lock_guard lock(mutex_);
    return image_;
}

ScrubImageProvider::ScrubImageProvider(std::shared_ptr<ScrubImageStore> store)
    : QQuickImageProvider(QQuickImageProvider::Image), store_(std::move(store)) {}

QImage ScrubImageProvider::requestImage(const QString& /*id*/, QSize* size,
                                        const QSize& /*requestedSize*/) {
    const QImage image = store_->get();
    if (size != nullptr) {
        *size = image.size();
    }
    return image;
}

ScrubPreview::ScrubPreview(std::shared_ptr<const mpv::MpvApi> api, QObject* parent)
    : QObject(parent) {
    if (!api) {
        return;
    }
    source_ = std::make_unique<mpv::ScrubPreviewSource>(std::move(api));
    connect(source_.get(), &mpv::ScrubPreviewSource::frameReady, this, &ScrubPreview::onFrame);
    connect(source_.get(), &mpv::ScrubPreviewSource::frameFailed, this, &ScrubPreview::onFailed);
}

void ScrubPreview::open(const QString& source, const QStringList& headerLines) {
    if (!source_) {
        return;
    }
    close();
    source_->open(source, headerLines);
}

void ScrubPreview::close() {
    if (!source_) {
        return;
    }
    source_->close();
    lastRequest_ = 0;
    store_->set({});
    setState(false, false);
    if (serial_ != 0) {
        serial_ = 0;
        emit frameChanged();
    }
}

void ScrubPreview::requestAt(double seconds) {
    if (!source_) {
        return;
    }
    requestedSeconds_ = seconds;
    lastRequest_ = source_->request(seconds);
    setState(true, false);
}

void ScrubPreview::onFrame(quint64 id, const mpv::ScrubFrame& frame) {
    // A picture for an older request would flash the wrong moment.
    if (id != lastRequest_) {
        return;
    }
    if (!frame.valid()) {
        onFailed(id);
        return;
    }
    const QImage view(reinterpret_cast<const uchar*>(frame.rgba.constData()), frame.width,
                      frame.height, frame.width * 4, QImage::Format_RGBX8888);
    store_->set(view.copy());
    frameSeconds_ = requestedSeconds_;
    aspect_ = static_cast<double>(frame.width) / frame.height;
    ++serial_;
    emit frameChanged();
    setState(false, true);
}

void ScrubPreview::onFailed(quint64 id) {
    if (id != lastRequest_) {
        return;
    }
    setState(false, false);
}

void ScrubPreview::setState(bool pending, bool current) {
    if (pending_ == pending && current_ == current) {
        return;
    }
    pending_ = pending;
    current_ = current;
    emit stateChanged();
}

}  // namespace halo::app

#include "art/HeroLogoJudge.h"

#include "browse/HeroLogoPolicy.h"

#include <QBuffer>
#include <QImage>
#include <QImageReader>
#include <QPromise>
#include <QThreadPool>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPointer>
#include <QUrl>

#include <algorithm>
#include <cmath>

namespace halo::app {

namespace {

using Qt::Literals::StringLiterals::operator""_s;

constexpr int kFetchTimeoutMilliseconds = 15'000;
constexpr qsizetype kCacheLimit = 24;
/// Larger pictures are not decoded at all: a side past this, or more
/// pixels than this in all (64 MB once decoded).
constexpr int kMaxSide = 8192;
constexpr qint64 kMaxPixels = 4096LL * 4096;

QString nameOf(core::HeroLogoTreatment treatment) {
    switch (treatment) {
    case core::HeroLogoTreatment::Original:
        return u"original"_s;
    case core::HeroLogoTreatment::Inked:
        return u"inked"_s;
    case core::HeroLogoTreatment::Name:
        break;
    }
    return u"name"_s;
}

}  // namespace

HeroLogoJudge::HeroLogoJudge(QObject* parent) : QObject(parent) {}

void HeroLogoJudge::judge(const QString& url, bool lightTheme) {
    current_ = url;
    if (url.isEmpty()) {
        setTreatment(u"name"_s);
        return;
    }
    if (!lightTheme) {
        setTreatment(u"original"_s);
        return;
    }
    if (const auto known = judged_.constFind(url); known != judged_.constEnd()) {
        settle(url, *known);
        return;
    }
    if (!core::isHeroLogoUrl(url)) {
        remember(url, std::nullopt);
        settle(url, std::nullopt);
        return;
    }
    setTreatment(u"pending"_s);
    fetch(url);
}

void HeroLogoJudge::prepare(const QStringList& urls, bool lightTheme) {
    // The dark theme draws every logo as it is: nothing to judge.
    if (!lightTheme) {
        return;
    }
    for (const QString& url : urls) {
        if (url.isEmpty() || judged_.contains(url)) {
            continue;
        }
        if (!core::isHeroLogoUrl(url)) {
            remember(url, std::nullopt);
            continue;
        }
        fetch(url);
    }
}

void HeroLogoJudge::fetch(const QString& url) {
    if (inFlight_.contains(url)) {
        return;
    }
    inFlight_.insert(url);
    QNetworkRequest request{QUrl(url)};
    request.setTransferTimeout(kFetchTimeoutMilliseconds);
    QNetworkReply* const reply = network_.get(request);
    const QPointer<HeroLogoJudge> self(this);
    // Stop reading as soon as the logo is known to be too large.
    connect(reply, &QNetworkReply::downloadProgress, reply, [reply](qint64 received, qint64 total) {
        if (received > core::kHeroLogoMaxBytes || total > core::kHeroLogoMaxBytes) {
            reply->abort();
        }
    });
    connect(reply, &QNetworkReply::finished, this, [self, reply, url] {
        reply->deleteLater();
        if (!self) {
            return;
        }
        // Picture bytes are untrusted: they must decode, within bounds.
        if (reply->error() != QNetworkReply::NoError) {
            self->answer(url, std::nullopt);
            return;
        }
        self->judgeBytes(url, reply->readAll());
    });
}

void HeroLogoJudge::judgeBytes(const QString& url, QByteArray bytes) {
    if (bytes.size() > core::kHeroLogoMaxBytes) {
        answer(url, std::nullopt);
        return;
    }
    auto promise = std::make_shared<QPromise<std::optional<Judged>>>();
    auto watcher = std::make_unique<QFutureWatcher<std::optional<Judged>>>();
    QFutureWatcher<std::optional<Judged>>* const watching = watcher.get();
    connect(watching, &QFutureWatcherBase::finished, this, [this, url, watching] {
        const auto found = decoding_.find(url);
        if (found == decoding_.end() || found->second.get() != watching) {
            return;
        }
        const QFuture<std::optional<Judged>> future = watching->future();
        const std::optional<Judged> judged =
            future.resultCount() > 0 ? future.result() : std::nullopt;
        // Not deleted inside its own signal.
        found->second.release()->deleteLater();
        decoding_.erase(found);
        answer(url, judged);
    });
    watching->setFuture(promise->future());
    decoding_[url] = std::move(watcher);
    QThreadPool::globalInstance()->start([promise, bytes = std::move(bytes)] {
        promise->start();
        promise->addResult(judgedOf(bytes));
        promise->finish();
    });
}

std::optional<HeroLogoJudge::Judged> HeroLogoJudge::judgedOf(const QByteArray& bytes) {
    QBuffer buffer;
    buffer.setData(bytes);
    if (!buffer.open(QIODevice::ReadOnly)) {
        return std::nullopt;
    }
    QImageReader reader(&buffer);
    const QSize size = reader.size();
    if (!size.isValid() || size.isEmpty() || size.width() > kMaxSide ||
        size.height() > kMaxSide ||
        static_cast<qint64>(size.width()) * size.height() > kMaxPixels) {
        return std::nullopt;
    }
    const QImage image = reader.read();
    if (image.isNull() || image.width() > kMaxSide || image.height() > kMaxSide) {
        return std::nullopt;
    }
    const int width = core::kHeroLogoSampleWidth;
    const int height = std::max(
        1, static_cast<int>(std::lround(static_cast<double>(image.height()) * width /
                                        image.width())));
    const QImage sample = image.scaled(width, height, Qt::IgnoreAspectRatio,
                                       Qt::SmoothTransformation)
                              .convertToFormat(QImage::Format_RGBA8888);
    QByteArray rgba;
    rgba.reserve(static_cast<qsizetype>(width) * height * 4);
    for (int y = 0; y < sample.height(); ++y) {
        rgba.append(
            QByteArrayView(sample.constScanLine(y), static_cast<qsizetype>(width) * 4));
    }
    return Judged{core::heroLogoLuminance(rgba), core::heroLogoCoverage(rgba)};
}

void HeroLogoJudge::answer(const QString& url, const std::optional<Judged>& judged) {
    inFlight_.remove(url);
    remember(url, judged);
    if (current_ == url) {
        settle(url, judged);
    }
}

void HeroLogoJudge::settle(const QString& url, const std::optional<Judged>& judged) {
    if (url != current_) {
        return;
    }
    if (!judged.has_value()) {
        setTreatment(u"name"_s);
        return;
    }
    setTreatment(
        nameOf(core::chooseHeroLogoTreatment(judged->luminance, judged->coverage, true)));
}

void HeroLogoJudge::setTreatment(const QString& treatment) {
    if (treatment == treatment_) {
        return;
    }
    treatment_ = treatment;
    emit changed();
}

void HeroLogoJudge::remember(const QString& url, const std::optional<Judged>& judged) {
    order_.removeAll(url);
    order_.append(url);
    judged_.insert(url, judged);
    while (order_.size() > kCacheLimit) {
        judged_.remove(order_.takeFirst());
    }
}

}  // namespace halo::app

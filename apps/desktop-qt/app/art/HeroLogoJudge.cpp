#include "art/HeroLogoJudge.h"

#include "browse/HeroLogoPolicy.h"

#include <QImage>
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
/// Larger pictures are not decoded at all.
constexpr int kMaxSide = 8192;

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
        self->inFlight_.remove(url);
        std::optional<Judged> judged;
        // Picture bytes are untrusted: they must decode, within bounds.
        if (reply->error() == QNetworkReply::NoError) {
            const QByteArray bytes = reply->readAll();
            QImage image;
            if (bytes.size() <= core::kHeroLogoMaxBytes && image.loadFromData(bytes) &&
                !image.isNull() && image.width() <= kMaxSide && image.height() <= kMaxSide) {
                const int width = core::kHeroLogoSampleWidth;
                const int height = std::max(
                    1, static_cast<int>(std::lround(static_cast<double>(image.height()) * width /
                                                    image.width())));
                const QImage sample =
                    image.scaled(width, height, Qt::IgnoreAspectRatio, Qt::SmoothTransformation)
                        .convertToFormat(QImage::Format_RGBA8888);
                QByteArray rgba;
                rgba.reserve(static_cast<qsizetype>(width) * height * 4);
                for (int y = 0; y < sample.height(); ++y) {
                    rgba.append(QByteArrayView(sample.constScanLine(y),
                                               static_cast<qsizetype>(width) * 4));
                }
                judged = Judged{core::heroLogoLuminance(rgba), core::heroLogoCoverage(rgba)};
            }
        }
        self->remember(url, judged);
        if (self->current_ == url) {
            self->settle(url, judged);
        }
    });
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

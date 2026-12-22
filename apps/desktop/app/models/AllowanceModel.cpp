#include "models/AllowanceModel.h"

#include <QDateTime>

#include <algorithm>

namespace halo::app {

namespace {

using Qt::Literals::StringLiterals::operator""_s;

/// Asked a little after the change is due, so the server has made it.
constexpr qint64 kAfterTheChangeMilliseconds = 2000;
/// A time already past (a clock that runs ahead) must not ask in a loop.
constexpr qint64 kShortestWaitMilliseconds = 60'000;
/// Well inside what a timer can hold; the next wait goes on from there.
constexpr qint64 kLongestWaitMilliseconds = 6 * 60 * 60 * 1000;

}  // namespace

AllowanceModel::AllowanceModel(AppData& data, QObject* parent, int retryMilliseconds)
    : QObject(parent), data_(data), retryMilliseconds_(retryMilliseconds) {
    refreshTimer_.setSingleShot(true);
    connect(&refreshTimer_, &QTimer::timeout, this, &AllowanceModel::refresh);
    connect(&data_.capabilities, &core::CapabilitiesRepository::changed, this,
            &AllowanceModel::refresh);
}

QVariantMap AllowanceModel::meter() const {
    if (!allowance_.meter.has_value()) {
        return {};
    }
    const core::PlayMeter& meter = *allowance_.meter;
    return {{u"text"_s, meter.text},
            {u"detail"_s, meter.detail},
            {u"segments"_s, meter.segments},
            {u"remaining"_s, meter.remaining},
            {u"tone"_s, meter.tone}};
}

void AllowanceModel::load(const QString& videoId) {
    if (videoId_ != videoId) {
        // The counter stays while the next title is asked about; its notice
        // was the last title's.
        core::Allowance kept = allowance_;
        kept.notice.reset();
        show(std::move(kept));
    }
    videoId_ = videoId;
    followed_ = true;
    ask();
}

void AllowanceModel::refresh() {
    if (followed_) {
        ask();
    }
}

void AllowanceModel::clear() {
    ++generation_;
    followed_ = false;
    videoId_.clear();
    refreshTimer_.stop();
    show({});
}

void AllowanceModel::ask() {
    const quint64 generation = ++generation_;
    core::HaloClient* const client = data_.client();
    if (client == nullptr || !data_.capabilities.capabilities().playbackRules) {
        refreshTimer_.stop();
        show({});
        return;
    }
    static_cast<void>(
        client->getAllowance(videoId_, [this, generation](core::Result<core::Allowance> answer) {
            if (generation != generation_) {
                return;
            }
            // A failure keeps what is shown and asks again later: the server
            // still has the last word when something plays, but a counter
            // that is back must not read as used up.
            if (!answer) {
                refreshTimer_.start(retryMilliseconds_);
                return;
            }
            show(std::move(*answer));
            scheduleRefresh();
            emit answered();
        }));
}

void AllowanceModel::show(core::Allowance allowance) {
    if (allowance_ == allowance) {
        return;
    }
    allowance_ = std::move(allowance);
    emit changed();
}

void AllowanceModel::scheduleRefresh() {
    if (!allowance_.refreshAt.has_value()) {
        refreshTimer_.stop();
        return;
    }
    const qint64 due =
        *allowance_.refreshAt - QDateTime::currentMSecsSinceEpoch() + kAfterTheChangeMilliseconds;
    refreshTimer_.start(
        static_cast<int>(std::clamp(due, kShortestWaitMilliseconds, kLongestWaitMilliseconds)));
}

}  // namespace halo::app

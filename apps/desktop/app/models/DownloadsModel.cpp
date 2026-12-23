#include "models/DownloadsModel.h"

#include "api/Bounded.h"
#include "api/PlaybackRules.h"
#include "art/ArtworkUrl.h"
#include "browse/DetailFacts.h"
#include "browse/SourcePresentation.h"
#include "downloads/DownloadsPresentation.h"
#include "downloads/Naming.h"
#include "rules/RequestHeaders.h"
#include "rules/StreamInfo.h"
#include "subtitles/Languages.h"
#include "subtitles/VideoHash.h"

#include <QDesktopServices>
#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonObject>
#include <QPointer>
#include <QProcess>
#include <QUrl>

#ifdef Q_OS_LINUX
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QStringList>
#endif

#include <algorithm>
#include <cmath>

namespace halo::app {

namespace {

using Qt::Literals::StringLiterals::operator""_s;
using namespace core::downloads;

/// How long a title whose details could not be had waits before it is asked
/// for again.
constexpr qint64 kLandscapeRetryMilliseconds = 5 * 60 * 1000;

std::optional<QString> optionalText(const QVariantMap& map, const QString& key) {
    const QString value = map.value(key).toString();
    return value.isEmpty() ? std::nullopt : std::optional(value);
}

/// A title's 16:9 picture for one of its videos: the episode's still when
/// the meta has one, else the title's backdrop; empty for neither (the card
/// then keeps the poster).
QString landscapeOf(const QJsonObject& meta, const QString& videoId) {
    for (const QJsonValue& value : meta.value(u"videos"_s).toArray()) {
        const QJsonObject video = value.toObject();
        if (video.value(u"id"_s).toString() == videoId) {
            const QString still = video.value(u"thumbnail"_s).toString();
            if (!still.isEmpty()) {
                return still;
            }
            break;
        }
    }
    return meta.value(u"background"_s).toString();
}

/// The rows of the model that pass its filter.
class FilterProxy final : public QSortFilterProxyModel {
public:
    void setFilter(DownloadFilter filter) {
        beginFilterChange();
        filter_ = filter;
        endFilterChange();
    }

protected:
    [[nodiscard]] bool filterAcceptsRow(int row, const QModelIndex& parent) const override {
        const QModelIndex index = sourceModel()->index(row, 0, parent);
        const auto status =
            statusFromName(sourceModel()->data(index, DownloadsModel::StatusRole).toString());
        return status.has_value() && matchesFilter(*status, filter_);
    }

private:
    DownloadFilter filter_ = DownloadFilter::All;
};

}  // namespace

DownloadsModel::DownloadsModel(DownloadService& engine, AppData& data, QObject* parent)
    : QAbstractListModel(parent), engine_(engine), data_(data) {
    shown_ = std::make_unique<FilterProxy>();
    shown_->setSourceModel(this);
    connect(&engine_, &DownloadService::changed, this, [this](const QString& jobId) {
        // A picture may have been saved beside it, or its file have gone.
        pictures_.remove(jobId);
        reload();
    });
    connect(&engine_, &DownloadService::removed, this, [this](const QString& jobId) {
        pictures_.remove(jobId);
        reload();
    });
    connect(&engine_, &DownloadService::deletionIncomplete, this, [this] {
        setActionError(tr("Halo could not delete every file for this download. It will try "
                          "again the next time Halo starts."));
    });
    // Only the signed-in account's downloads run.
    connect(&data_.session(), &core::SessionManager::stateChanged, this, [this] {
        engine_.setActiveAccount(accountKey());
        reload();
    });
    connect(&data_.session(), &core::SessionManager::downloadOwnerChanged, this, [this] {
        engine_.setActiveAccount(accountKey());
        reload();
    });
    engine_.setActiveAccount(accountKey());
    sampler_.setInterval(kThroughputSampleMilliseconds);
    connect(&sampler_, &QTimer::timeout, this, &DownloadsModel::sample);
    reload();
}

void DownloadsModel::sample() {
    throughput_ = pushThroughputSample(throughput_, aggregateRate(rows_));
    // Stops once nothing moves and the chart has rested on the floor.
    const bool moving = std::ranges::any_of(
        rows_, [](const Record& record) { return record.status == Status::Downloading; });
    if (!moving && std::ranges::all_of(throughput_, [](double value) { return value == 0.0; })) {
        sampler_.stop();
    }
    present();
}

void DownloadsModel::present() {
    QList<DownloadRow> all;
    all.reserve(rows_.size());
    for (const Record& record : std::as_const(rows_)) {
        all.append(rowOf(record));
    }
    const auto filter = static_cast<DownloadFilter>(filter_);
    QVariantList attention;
    QVariantList running;
    QVariantList waiting;
    QVariantList ready;
    quint64 readyBytes = 0;
    int readyCount = 0;
    for (qsizetype i = 0; i < all.size(); ++i) {
        const DownloadRow& row = all.at(i);
        const Record& record = rows_.at(i);
        if (row.status == Status::Done) {
            ++readyCount;
            readyBytes += record.totalBytes > 0 ? record.totalBytes : record.downloadedBytes;
        }
        if (!matchesFilter(row.status, filter)) {
            continue;
        }
        // The pictures saved beside the video, so they show with no network.
        const SavedPictures& saved = picturesOf(record);
        QString artwork = row.rowArtwork;
        if (!saved.art.isEmpty()) {
            artwork = saved.art;
        } else if (!record.media.landscapeArtwork.has_value() && !saved.poster.isEmpty()) {
            artwork = saved.poster;
        }
        const QString metaId = record.media.metaId.value_or(QString());
        const QString logo = !saved.logo.isEmpty() ? saved.logo : core::metahubLogoUrl(metaId);
        const QString tone = row.tone == RowTone::Caution
                                 ? u"caution"_s
                                 : (row.tone == RowTone::Critical ? u"critical"_s : u"normal"_s);
        const QVariantMap entry{
            {u"jobId"_s, row.id},
            {u"name"_s, row.name},
            {u"episodeLabel"_s, row.episodeLabel},
            {u"sub"_s, row.sub},
            {u"status"_s, statusName(row.status)},
            {u"progress"_s, row.progress},
            {u"lead"_s, row.lead},
            {u"tone"_s, tone},
            {u"downloadedLine"_s, row.downloadedLine},
            {u"transferMeta"_s, row.transferMeta},
            {u"cardSub"_s, row.cardSub},
            {u"cardMeta"_s, row.cardMeta},
            {u"qualityBadge"_s, row.qualityBadge},
            {u"qualityGold"_s, row.qualityGold},
            {u"qualityLine"_s, row.qualityLine},
            {u"subs"_s, row.subs},
            {u"added"_s, addedFact(row.addedLabel)},
            {u"fileName"_s, row.fileName},
            {u"artwork"_s, artwork},
            {u"logo"_s, logo},
            {u"metaId"_s, record.media.metaId.value_or(QString())},
            {u"mediaType"_s, record.media.mediaType},
            {u"canPause"_s, row.canPause},
            {u"canResume"_s, row.canResume},
            {u"canRetry"_s, row.canRetry},
            {u"requiresNewSource"_s, row.requiresNewSource},
        };
        switch (row.status) {
        case Status::Failed:
            attention.append(entry);
            break;
        case Status::Downloading:
        case Status::Paused:
            running.append(entry);
            break;
        case Status::Queued:
            waiting.append(entry);
            break;
        case Status::Done:
            ready.append(entry);
            break;
        }
    }

    // Free space where downloads go, when the system can say.
    const std::optional<quint64> freeBytes = engine_.freeBytes();
    const StorageFigures storage = storageFigures(rows_, freeBytes);
    const SplitBytes used =
        splitBytes(static_cast<double>(storage.storedBytes + storage.inFlightBytes));
    const bool pausedAll = allPaused();
    const RateFigure figure = rateFigure(aggregateRate(rows_), pausedAll);
    const QString rate = pausedAll ? tr("All paused")
                                   : (figure.unit.isEmpty() ? figure.value
                                                            : figure.value + u' ' + figure.unit);
    QVariantList bars;
    for (const ChartBar& bar : chartBars(throughput_)) {
        bars.append(QVariantMap{{u"fraction"_s, bar.fraction}, {u"opacity"_s, bar.opacity}});
    }
    const bool any = !rows_.isEmpty();
    page_ = {
        {u"attention"_s, attention},
        {u"running"_s, running},
        {u"waiting"_s, waiting},
        {u"ready"_s, ready},
        {u"summary"_s, summaryLine(all)},
        {u"statusLine"_s, rate + u" \u00b7 "_s + freeLine(freeBytes)},
        {u"peak"_s, peakText(throughput_)},
        {u"bars"_s, bars},
        {u"storage"_s,
         QVariantMap{
             {u"storedFraction"_s, storage.storedFraction},
             {u"flightFraction"_s, std::max(0.0, storage.usedFraction - storage.storedFraction)},
             {u"stored"_s, formatDownloadBytes(static_cast<double>(storage.storedBytes))},
             {u"arriving"_s, formatDownloadBytes(static_cast<double>(storage.inFlightBytes))},
             {u"total"_s, used.unit + u" \u00b7 "_s + freeLine(freeBytes)},
         }},
        {u"readyHeadline"_s, readyHeadline(readyCount, readyBytes)},
        {u"empty"_s, !any},
        {u"noMatches"_s, any && attention.isEmpty() && running.isEmpty() && waiting.isEmpty() &&
                             ready.isEmpty()},
    };
    attentionList_.setEntries(attention);
    runningList_.setEntries(running);
    waitingList_.setEntries(waiting);
    readyList_.setEntries(ready);
    emit pageChanged();
}

QString DownloadsModel::accountKey() const {
    // Downloads belong to the signed-in session's partition, which the session
    // keeps, so they are there before the server has answered (or with no
    // network at all). Halo without an account has its own partition.
    const core::SessionManager::State state = data_.session().state();
    if (state != core::SessionManager::State::SignedIn &&
        state != core::SessionManager::State::Device) {
        return {};
    }
    return data_.session().downloadOwner();
}

int DownloadsModel::rowCount(const QModelIndex& parent) const {
    return parent.isValid() ? 0 : static_cast<int>(rows_.size());
}

QHash<int, QByteArray> DownloadsModel::roleNames() const {
    return {{JobIdRole, "jobId"},       {TitleRole, "title"},      {SubtitleRole, "subtitle"},
            {EtaRole, "eta"},           {PosterRole, "poster"},    {StatusRole, "status"},
            {ProgressRole, "progress"}, {SizeRole, "size"},        {SpeedRole, "speed"},
            {FailureRole, "failure"},   {VideoIdRole, "videoId"},  {ItemIdRole, "itemId"},
            {CanPlayRole, "canPlay"},   {CanRetryRole, "canRetry"}};
}

QVariant DownloadsModel::data(const QModelIndex& index, int role) const {
    if (!index.isValid() || index.row() >= rows_.size()) {
        return {};
    }
    const Record& record = rows_.at(index.row());
    switch (role) {
    case JobIdRole:
        return record.jobId;
    case TitleRole:
        return record.media.showName.value_or(record.media.title);
    case SubtitleRole: {
        const QString tag = core::episodeLabel(record.media.episodeLabel.value_or(QString()));
        return record.media.showName.has_value()
                   ? (tag.isEmpty() ? record.media.title : tag + u"  ·  "_s + record.media.title)
                   : QString();
    }
    case PosterRole:
        return record.media.poster.value_or(QString());
    case StatusRole:
        return statusName(record.status);
    case ProgressRole:
        return record.totalBytes > 0 ? static_cast<double>(record.downloadedBytes) /
                                           static_cast<double>(record.totalBytes)
                                     : 0.0;
    case SizeRole:
        return static_cast<double>(record.totalBytes);
    case EtaRole: {
        const auto seconds =
            etaSeconds(record.totalBytes, record.downloadedBytes, record.bytesPerSecond);
        return record.status == Status::Downloading && seconds.has_value() ? formatEta(*seconds)
                                                                           : QString();
    }
    case SpeedRole:
        return static_cast<double>(record.bytesPerSecond);
    case FailureRole:
        return record.failure.has_value() ? failureMessage(*record.failure) : QString();
    case VideoIdRole:
        return record.media.videoId;
    case ItemIdRole:
        return record.media.itemId;
    case CanPlayRole:
        return record.status == Status::Done;
    case CanRetryRole:
        return record.status == Status::Failed &&
               !(record.failure.has_value() && requiresNewSource(*record.failure));
    default:
        break;
    }
    return {};
}

const DownloadsModel::SavedPictures& DownloadsModel::picturesOf(const Record& record) {
    const auto cached = pictures_.constFind(record.jobId);
    if (cached != pictures_.constEnd()) {
        return *cached;
    }
    SavedPictures saved;
    // Only a finished download has its pictures beside it.
    if (record.status == Status::Done) {
        const auto local = [](const QString& path) {
            return QFileInfo::exists(path) ? QUrl::fromLocalFile(path).toString() : QString();
        };
        saved.art = local(sidecarPath(record.target(), SidecarKind::Art));
        saved.logo = local(sidecarPath(record.target(), SidecarKind::Logo));
        saved.poster = local(posterSidecarPath(record.target()));
    }
    return *pictures_.insert(record.jobId, saved);
}

void DownloadsModel::askForLandscape(const Record& record) {
    const QString metaId = record.media.metaId.value_or(QString());
    if (record.media.landscapeArtwork.has_value() || metaId.isEmpty() ||
        record.media.mediaType.isEmpty() || landscapeAsked_.contains(record.jobId)) {
        return;
    }
    // A title whose details could not be had is asked again only after a
    // while, not on every progress tick of whatever else is downloading.
    if (const auto failed = landscapeFailed_.constFind(record.jobId);
        failed != landscapeFailed_.constEnd() && !failed->hasExpired()) {
        return;
    }
    landscapeFailed_.remove(record.jobId);
    landscapeAsked_.insert(record.jobId);
    const QPointer<DownloadsModel> self(this);
    data_.metas.get(record.media.mediaType, metaId,
                    [self, jobId = record.jobId,
                     videoId = record.media.videoId](core::Result<QJsonObject> answer) {
                        if (!self) {
                            return;
                        }
                        if (!answer) {
                            self->landscapeAsked_.remove(jobId);
                            self->landscapeFailed_.insert(
                                jobId, QDeadlineTimer(kLandscapeRetryMilliseconds));
                            return;
                        }
                        const QString picture =
                            landscapeOf(answer->value(u"meta"_s).toObject(), videoId);
                        if (!picture.isEmpty()) {
                            self->engine_.setLandscapeArtwork(jobId, picture);
                        }
                    });
}

void DownloadsModel::setFilter(int filter) {
    const int clamped = std::clamp(filter, 0, 3);
    if (clamped == filter_) {
        return;
    }
    filter_ = clamped;
    static_cast<FilterProxy*>(shown_.get())->setFilter(static_cast<DownloadFilter>(clamped));
    emit viewChanged();
    present();
}

QVariantList DownloadsModel::filterCounts() const {
    QList<Status> statuses;
    statuses.reserve(rows_.size());
    for (const Record& record : rows_) {
        statuses.append(record.status);
    }
    QVariantList counts;
    for (const int count : core::downloads::filterCounts(statuses)) {
        counts.append(count);
    }
    return counts;
}

QObject* DownloadsModel::shown() const {
    return shown_.get();
}

QString DownloadsModel::noMatchesText() const {
    return noMatchesLine(static_cast<DownloadFilter>(filter_));
}

namespace {

QList<PausableTransfer> transfersOf(const QList<Record>& rows) {
    QList<PausableTransfer> transfers;
    for (const Record& record : rows) {
        if (record.status != Status::Done) {
            transfers.append({record.jobId, record.status});
        }
    }
    return transfers;
}

}  // namespace

bool DownloadsModel::hasTransfers() const {
    return std::ranges::any_of(rows_, [](const Record& record) {
        return record.status == Status::Downloading || record.status == Status::Queued ||
               record.status == Status::Paused;
    });
}

bool DownloadsModel::allPaused() const {
    return isPausedAll(transfersOf(rows_), pausedByBulk_);
}

void DownloadsModel::togglePauseAll() {
    const QList<PausableTransfer> transfers = transfersOf(rows_);
    if (isPausedAll(transfers, pausedByBulk_)) {
        for (const QString& jobId : planResumeAll(transfers, pausedByBulk_)) {
            engine_.resume(jobId);
        }
        pausedByBulk_.clear();
    } else {
        const PauseAllPlan plan = planPauseAll(transfers, pausedByBulk_);
        for (const QString& jobId : plan.pause) {
            engine_.pause(jobId);
        }
        pausedByBulk_ = plan.remembered;
    }
    emit viewChanged();
}

void DownloadsModel::setActionError(const QString& message) {
    if (message == actionError_) {
        return;
    }
    actionError_ = message;
    emit actionErrorChanged();
}

void DownloadsModel::openFolder() {
    const QString folder = engine_.downloadRoot();
    if (folder.isEmpty() || !QDir().mkpath(folder)) {
        setActionError(tr("The download folder is not available yet."));
        return;
    }
    if (!QDesktopServices::openUrl(QUrl::fromLocalFile(folder))) {
        setActionError(tr("The download folder could not be opened."));
        return;
    }
    setActionError({});
}

void DownloadsModel::retryFailed() {
    for (const Record& record : std::as_const(rows_)) {
        if (record.status == Status::Failed &&
            !(record.failure.has_value() && requiresNewSource(*record.failure))) {
            engine_.resume(record.jobId);
        }
    }
}

void DownloadsModel::removeAll() {
    const QList<Record> rows = rows_;
    for (const Record& record : rows) {
        engine_.remove(record.jobId);
    }
    pausedByBulk_.clear();
}

void DownloadsModel::reload() {
    const QString key = accountKey();
    QList<Record> next = key.isEmpty() ? QList<Record>() : engine_.list(key);
    const bool sameRows = next.size() == rows_.size() &&
                          std::ranges::equal(next, rows_, [](const Record& a, const Record& b) {
                              return a.jobId == b.jobId;
                          });
    if (sameRows) {
        // Progress ticks arrive often: the rows change in place, so the list
        // keeps its scroll position and the pointer's hover.
        rows_ = std::move(next);
        if (!rows_.isEmpty()) {
            emit dataChanged(index(0), index(static_cast<int>(rows_.size()) - 1));
        }
    } else {
        beginResetModel();
        rows_ = std::move(next);
        endResetModel();
        emit countChanged();
    }
    for (const Record& record : std::as_const(rows_)) {
        askForLandscape(record);
    }
    int active = 0;
    for (const Record& record : rows_) {
        active += record.status == Status::Queued || record.status == Status::Downloading ? 1 : 0;
    }
    if (active != active_) {
        active_ = active;
        emit activeChanged();
    }
    emit recordsChanged();
    // What the filter counts, the bulk button and the empty text read from the rows.
    emit viewChanged();
    const bool moving = std::ranges::any_of(
        rows_, [](const Record& record) { return record.status == Status::Downloading; });
    if (moving && !sampler_.isActive()) {
        sampler_.start();
    }
    present();
}

QString DownloadsModel::save(const QVariantMap& subject, const QVariantMap& source, bool replace) {
    const QString key = accountKey();
    if (key.isEmpty()) {
        // Signed in, the partition is named once the server has said who is
        // signed in; a session from an older build waits for that.
        return data_.session().state() == core::SessionManager::State::SignedIn
                   ? tr("Halo needs to reach your server once before it can download.")
                   : tr("Sign in before downloading.");
    }
    const QJsonObject stream = QJsonObject::fromVariantMap(source.value(u"stream"_s).toMap());
    const QJsonObject hints = stream.value(u"behaviorHints"_s).toObject();
    StartRequest request;
    request.media.videoId = subject.value(u"videoId"_s).toString();
    request.media.itemId = subject.value(u"itemId"_s).toString();
    request.media.mediaType = subject.value(u"type"_s).toString();
    request.media.metaId = optionalText(subject, u"metaId"_s);
    request.media.title = subject.value(u"title"_s).toString();
    request.media.showName = subject.value(u"showName"_s).toString() != request.media.title
                                 ? optionalText(subject, u"showName"_s)
                                 : std::nullopt;
    request.media.episodeLabel = optionalText(subject, u"episodeLabel"_s);
    request.media.poster = optionalText(subject, u"poster"_s);
    request.media.filename = hints.value(u"filename"_s).isString()
                                 ? std::optional(hints.value(u"filename"_s).toString())
                                 : std::nullopt;
    if (const std::optional<quint64> size =
            core::boundedCast<quint64>(hints.value(u"videoSize"_s).toDouble());
        hints.value(u"videoSize"_s).isDouble() && size.has_value() && *size > 0) {
        request.media.videoSize = *size;
    }
    request.media.streamName = optionalText(source, u"file"_s);
    request.media.addonId = optionalText(source, u"addonId"_s);
    const QString title = stream.value(u"title"_s).toString();
    const QString description = stream.value(u"description"_s).toString();
    if (!title.isEmpty() || !description.isEmpty()) {
        request.media.streamTitle = !title.isEmpty() ? title : description;
    }
    if (const QString hash = hints.value(u"videoHash"_s).toString(); !hash.isEmpty()) {
        request.media.videoHash = hash;
    }
    // One of the server's own links is told it is a download: that takes none
    // of the account's screens.
    request.source.url = core::downloadLink(source.value(u"url"_s).toString(),
                                            data_.capabilities.capabilities().playLinks);
    // Headers the add-on says the file needs, checked as playback checks
    // them: none that belongs to the connection or the transfer.
    const QJsonObject headers =
        hints.value(u"proxyHeaders"_s).toObject().value(u"request"_s).toObject();
    for (const auto& [name, value] : core::playbackHeaders(headers)) {
        request.source.headers.insert(name, value);
    }
    request.replaceExisting = replace;
    const StartRequest asked = request;
    const StartOutcome outcome = engine_.start(std::move(request), key);
    reload();
    if (const auto* started = std::get_if<Started>(&outcome)) {
        saveSubtitleOf(started->download.jobId, asked, stream);
        return {};
    }
    if (std::holds_alternative<AlreadyExists>(outcome)) {
        return u"exists"_s;
    }
    if (std::holds_alternative<ReplacementRequired>(outcome)) {
        return u"replace"_s;
    }
    return std::get<StartError>(outcome).message;
}

void DownloadsModel::saveSubtitleOf(const QString& jobId, const StartRequest& request,
                                    const QJsonObject& stream) {
    // The account's subtitle language, when it has one, is saved with the video.
    const QString wanted = data_.settings.value().value(u"preferredSubtitleLang"_s).toString();
    const QString type = request.media.mediaType;
    const QString videoId = request.media.videoId;
    if (wanted.isEmpty() || type.isEmpty() || videoId.isEmpty()) {
        return;
    }
    // The stream's own subtitle in that language is made for this file.
    for (const QJsonValue& value : stream.value(u"subtitles"_s).toArray()) {
        const QJsonObject row = value.toObject();
        const QString url = row.value(u"url"_s).toString();
        if (core::languageMatches(row.value(u"lang"_s).toString(), wanted) &&
            (url.startsWith(u"https://"_s) || url.startsWith(u"http://"_s))) {
            engine_.attachSubtitle(jobId, SubtitleRequest{url, row.value(u"lang"_s).toString(),
                                                          row.value(u"id"_s).toVariant().toString(),
                                                          {}});
            return;
        }
    }
    // Else the add-ons are asked by the file's hash, size and name, so the
    // subtitle is timed to this release and not just to the title.
    const QPointer<DownloadsModel> self(this);
    const auto ask = [self, jobId, wanted, type, videoId](const core::SubtitleQuery& query) {
        core::Backend* const client = self ? self->data_.backend() : nullptr;
        if (client == nullptr) {
            return;
        }
        static_cast<void>(client->getSubtitles(
            type, videoId, query, [self, jobId, wanted](core::Result<QJsonObject> answer) {
                if (!self || !answer.has_value()) {
                    return;
                }
                for (const QJsonValue& group : answer->value(u"results"_s).toArray()) {
                    for (const QJsonValue& value :
                         group.toObject().value(u"subtitles"_s).toArray()) {
                        const QJsonObject row = value.toObject();
                        if (core::languageMatches(row.value(u"lang"_s).toString(), wanted)) {
                            self->engine_.attachSubtitle(
                                jobId, SubtitleRequest{row.value(u"url"_s).toString(),
                                                       row.value(u"lang"_s).toString(),
                                                       row.value(u"id"_s).toVariant().toString(),
                                                       {}});
                            return;
                        }
                    }
                }
            }));
    };
    core::SubtitleQuery query;
    query.filename = request.media.filename.value_or(QString());
    // The add-on's own hash and size, when it gave both.
    if (request.media.videoHash.has_value() && request.media.videoSize.has_value()) {
        query.videoHash = *request.media.videoHash;
        query.videoSize = static_cast<qint64>(*request.media.videoSize);
        ask(query);
        return;
    }
    // Else from the file itself, by range requests; by name only when the
    // host refuses them.
    const std::shared_ptr<core::HttpTransport> transport = data_.session().transport();
    if (!transport) {
        ask(query);
        return;
    }
    QList<QPair<QByteArray, QByteArray>> headers;
    for (auto it = request.source.headers.cbegin(); it != request.source.headers.cend(); ++it) {
        headers.append({it.key().toUtf8(), it.value().toUtf8()});
    }
    static_cast<void>(core::computeVideoHash(
        *transport, request.source.url,
        [ask, query](core::Result<core::VideoHash> hashed) mutable {
            if (hashed.has_value()) {
                query.videoHash = hashed->hash;
                query.videoSize = hashed->size;
            }
            ask(query);
        },
        std::move(headers)));
}

void DownloadsModel::pause(const QString& jobId) {
    engine_.pause(jobId);
}

void DownloadsModel::resume(const QString& jobId) {
    engine_.resume(jobId);
}

void DownloadsModel::remove(const QString& jobId) {
    engine_.remove(jobId);
}

void DownloadsModel::showInFolder(const QString& jobId) const {
    const auto record = engine_.find(jobId);
    if (!record.has_value()) {
        return;
    }
    // A finished download is its file; one under way is its part beside it.
    const QString file =
        record->status == core::downloads::Status::Done ? record->target() : record->partPath();
    const bool exists = QFileInfo::exists(file);
#ifdef Q_OS_WIN
    if (exists) {
        // Explorer wants the quotes around the path only: `/select,"C:\a b\c"`.
        // Qt would quote the whole argument once the path has a space, and
        // Explorer then opens its default folder instead. A Windows path
        // cannot hold a quote, so none needs escaping.
        QProcess explorer;
        explorer.setProgram(u"explorer.exe"_s);
        explorer.setNativeArguments(u"/select,\""_s + QDir::toNativeSeparators(file) + u'"');
        if (explorer.startDetached()) {
            return;
        }
    }
#elif defined(Q_OS_LINUX)
    if (exists) {
        // The file manager's own service opens the folder with the file
        // selected (GNOME Files, Dolphin and others; started on demand).
        // Without one, the folder opens as below.
        auto message = QDBusMessage::createMethodCall(
            u"org.freedesktop.FileManager1"_s, u"/org/freedesktop/FileManager1"_s,
            u"org.freedesktop.FileManager1"_s, u"ShowItems"_s);
        message << QStringList{QUrl::fromLocalFile(file).toString(QUrl::FullyEncoded)} << QString();
        auto* call = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(message));
        const QUrl folder = QUrl::fromLocalFile(QFileInfo(file).absolutePath());
        QObject::connect(call, &QDBusPendingCallWatcher::finished, call,
                         [folder](QDBusPendingCallWatcher* finished) {
                             if (finished->isError()) {
                                 QDesktopServices::openUrl(folder);
                             }
                             finished->deleteLater();
                         });
        return;
    }
#endif
    QDesktopServices::openUrl(
        QUrl::fromLocalFile(exists ? QFileInfo(file).absolutePath() : record->rootPath));
}

bool DownloadsModel::owns(const QString& jobId) const {
    return std::ranges::any_of(rows_,
                               [&jobId](const Record& record) { return record.jobId == jobId; });
}

QString DownloadsModel::fileOf(const QString& jobId) {
    // Only the signed-in account's downloads play: a job id from an older
    // notification may belong to an account that has since signed out.
    if (!owns(jobId)) {
        return {};
    }
    const std::optional<QString> file = engine_.playableFile(jobId);
    if (!file.has_value()) {
        engine_.reconcileFiles();
    }
    return file.value_or(QString());
}

void DownloadsModel::cancel(const QString& jobId) {
    engine_.cancel(jobId);
}

void DownloadsModel::checkFiles() {
    engine_.reconcileFiles();
}

QVariantMap DownloadsModel::copyOf(const QString& videoId) const {
    for (const Record& record : rows_) {
        if (record.media.videoId != videoId || record.status != Status::Done) {
            continue;
        }
        // The release's own name says its quality, codec and range.
        QJsonObject stream{
            {u"behaviorHints"_s,
             QJsonObject{{u"filename"_s, record.media.filename.value_or(record.fileName)}}}};
        if (record.media.streamName.has_value()) {
            stream.insert(u"name"_s, *record.media.streamName);
        }
        const core::StreamInfo info = core::parseStreamInfo(stream);
        const core::Medal medal = core::medalFor(info.quality, info.dynamicRange);
        QStringList parts;
        if (info.codec.has_value() && *info.codec != core::kNotParsed) {
            parts.append(info.codec->toUpper());
        }
        if (record.totalBytes > 0) {
            parts.append(core::formatStreamSize(static_cast<qint64>(record.totalBytes)).toUpper());
        }
        parts.append(record.subtitleLang.has_value() ? record.subtitleLang->toUpper()
                                                     : u"NO SUBS"_s);
        return {{u"jobId"_s, record.jobId},
                {u"plate"_s, medal.plate},
                {u"tag"_s, medal.tag.value_or(QString())},
                {u"finish"_s, core::finishName(medal.finish)},
                {u"meta"_s, parts.join(u" · "_s)}};
    }
    return {};
}

QVariantMap DownloadsModel::savedSourceOf(const QString& videoId) {
    const QString jobId = copyOf(videoId).value(u"jobId"_s).toString();
    const QString file = jobId.isEmpty() ? QString() : fileOf(jobId);
    if (file.isEmpty()) {
        return {};
    }
    return {{u"url"_s, file}, {u"subtitle"_s, subtitleOf(jobId)}};
}

QVariantMap DownloadsModel::saveStateOf(const QString& videoId, const QString& releaseFile) const {
    // The video's download: its finished copy when there is one, else the
    // first that is under way.
    const Record* current = nullptr;
    for (const Record& record : rows_) {
        if (record.media.videoId != videoId) {
            continue;
        }
        if (record.status == Status::Done) {
            current = &record;
            break;
        }
        if (current == nullptr) {
            current = &record;
        }
    }
    const auto ready = [](bool replaces) {
        return QVariantMap{{u"state"_s, u"ready"_s},
                           {u"label"_s, replaces ? tr("Save instead") : tr("Save for offline")}};
    };
    if (current == nullptr) {
        return ready(false);
    }
    // A debrid link is minted per resolve, so the release's name, not its
    // address, says whether this source is the saved file.
    const auto leaf = [](const QString& name) {
        const qsizetype slash = std::max(name.lastIndexOf(u'/'), name.lastIndexOf(u'\\'));
        return name.mid(slash + 1).trimmed();
    };
    const QString saved = leaf(current->media.streamName.value_or(current->media.filename.value_or(QString())));
    const QString offered = leaf(releaseFile);
    if (saved.isEmpty() || offered.isEmpty() || saved.compare(offered, Qt::CaseInsensitive) != 0) {
        return ready(true);
    }
    switch (current->status) {
    case Status::Done:
        return {{u"state"_s, u"saved"_s}, {u"label"_s, tr("Saved")}};
    case Status::Queued:
    case Status::Downloading: {
        if (current->totalBytes == 0) {
            return {{u"state"_s, u"saving"_s}, {u"label"_s, tr("Saving")}};
        }
        const auto percent = static_cast<int>(
            std::floor(static_cast<double>(current->downloadedBytes) * 100.0 /
                       static_cast<double>(current->totalBytes)));
        return {{u"state"_s, u"saving"_s}, {u"label"_s, tr("Saving %1%").arg(percent)}};
    }
    case Status::Paused:
    case Status::Failed:
        break;
    }
    return ready(false);
}

QString DownloadsModel::subtitleOf(const QString& jobId) const {
    if (!owns(jobId)) {
        return {};
    }
    return engine_.subtitleFile(jobId).value_or(QString());
}

QVariantMap DownloadsModel::subjectOf(const QString& jobId) const {
    const auto record = engine_.find(jobId);
    if (!record || !owns(jobId)) {
        return {};
    }
    QVariantMap subject{{u"type"_s, record->media.mediaType},
                        {u"videoId"_s, record->media.videoId},
                        {u"itemId"_s, record->media.itemId},
                        {u"metaId"_s, record->media.metaId.value_or(QString())},
                        {u"title"_s, record->media.title},
                        {u"showName"_s, record->media.showName.value_or(record->media.title)}};
    if (record->media.episodeLabel) {
        subject.insert(u"episodeLabel"_s, *record->media.episodeLabel);
    }
    if (record->media.poster) {
        subject.insert(u"poster"_s, *record->media.poster);
    }
    return subject;
}

bool DownloadsModel::saved(const QString& videoId) const {
    for (const Record& record : rows_) {
        if (record.media.videoId == videoId) {
            return true;
        }
    }
    return false;
}

}  // namespace halo::app

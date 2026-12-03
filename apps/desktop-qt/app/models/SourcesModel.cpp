#include "models/SourcesModel.h"

#include "browse/DetailFacts.h"
#include "browse/SourcePresentation.h"
#include "rules/Ranking.h"
#include "rules/StatusVideo.h"

#include <QGuiApplication>
#include <QJsonArray>
#include <QScreen>

#include <algorithm>

namespace halo::app {

namespace {

using Qt::Literals::StringLiterals::operator""_s;

/// The physical pixels of the screen's shorter side, which is what the
/// "does the picture exceed the screen" rule compares against.
int screenShortSidePixels() {
    const QScreen* const screen = QGuiApplication::primaryScreen();
    if (screen == nullptr) {
        return 0;
    }
    const QSize size = screen->size() * screen->devicePixelRatio();
    return std::min(size.width(), size.height());
}

}  // namespace

SourcesModel::SourcesModel(AppData& data, core::LocalPrefs& prefs, QObject* parent)
    : QObject(parent), data_(data), prefs_(prefs) {}

QStringList SourcesModel::sortNames() const {
    return {tr("Recommended"), tr("Best picture"), tr("Smallest file"), tr("Fastest start")};
}

void SourcesModel::setFilter(int filter) {
    if (filter_ != filter) {
        filter_ = filter;
        present();
    }
}

void SourcesModel::setSort(int sort) {
    if (sort_ != sort) {
        sort_ = sort;
        present();
    }
}

void SourcesModel::clear() {
    ++generation_;
    loading_ = false;
    subject_.clear();
    entries_.clear();
    availability_.clear();
    failedNames_.clear();
    present();
}

void SourcesModel::retry() {
    if (!subject_.isEmpty()) {
        load(subject_);
    }
}

void SourcesModel::load(const QVariantMap& subject) {
    const quint64 generation = ++generation_;
    subject_ = subject;
    entries_.clear();
    availability_.clear();
    failedNames_.clear();
    loading_ = true;
    filter_ = 0;
    present();
    core::HaloClient* const client = data_.client();
    if (client == nullptr) {
        loading_ = false;
        present();
        return;
    }
    const double runtimeSeconds = subject.value(u"runtimeMinutes"_s).toDouble() * 60.0;
    const core::StreamRankingInput input{prefs_.measuredLineMbps(), screenShortSidePixels(),
                                         static_cast<int>(runtimeSeconds)};
    static_cast<void>(client->getStreams(
        subject.value(u"type"_s).toString(), subject.value(u"videoId"_s).toString(), input,
        [this, generation, input](core::Result<QJsonObject> answer) {
            if (generation != generation_) {
                return;
            }
            loading_ = false;
            if (!answer) {
                failed_ = 1;
                answered_ = 0;
                present();
                return;
            }
            // Ranked here, across every add-on at once, by the one shared rule.
            const QJsonObject ranked = core::rankStreamResults(*answer, input);
            answered_ = static_cast<int>(ranked.value(u"results"_s).toArray().size());
            failed_ = static_cast<int>(ranked.value(u"errors"_s).toArray().size());
            for (const QJsonValue& error : ranked.value(u"errors"_s).toArray()) {
                const QString name = core::sanitizeAddonName(
                    error.toObject().value(u"name"_s).toString());
                failedNames_.append(name.isEmpty() ? tr("An add-on") : name);
            }
            QJsonArray allStreams;
            for (const QJsonValue& groupValue : ranked.value(u"results"_s).toArray()) {
                const QJsonObject group = groupValue.toObject();
                const QString provider = core::sanitizeAddonName(
                    group.value(u"addon"_s).toObject().value(u"name"_s).toString());
                for (const QJsonValue& streamValue : group.value(u"streams"_s).toArray()) {
                    const QJsonObject stream = streamValue.toObject();
                    allStreams.append(stream);
                    const core::StreamInfo info = core::parseStreamInfo(stream);
                    const auto rank = core::readSourceRank(stream.value(u"halo"_s));
                    const core::Medal medal = core::medalFor(info.quality, info.dynamicRange);
                    const core::SourceStatus status = core::statusOf(info);
                    Entry entry;
                    entry.tier = static_cast<int>(core::tierOf(info.quality));
                    entry.speed = static_cast<int>(core::speedOf(status));
                    entry.sizeBytes = info.sizeBytes.value_or(0);
                    entry.rank = rank ? rank->rank : 0;
                    QStringList subtitleCodes;
                    for (const QJsonValue& subtitle : stream.value(u"subtitles"_s).toArray()) {
                        const QString code = subtitle.toObject().value(u"lang"_s).toString();
                        if (!code.isEmpty()) {
                            subtitleCodes.append(code);
                        }
                    }
                    const core::SourceDetails details =
                        core::detailsFor(info, subtitleCodes, provider,
                                         core::neededMbps(info.sizeBytes, input.runtimeSeconds),
                                         prefs_.measuredLineMbps());
                    QVariantList detailRows;
                    for (const core::DetailRow& row : details.rows) {
                        detailRows.append(
                            QVariantMap{{u"label"_s, row.label}, {u"value"_s, row.value}});
                    }
                    entry.fields = {
                        {u"details"_s,
                         QVariantMap{{u"rows"_s, detailRows},
                                     {u"cacheLabel"_s, details.cacheLabel},
                                     {u"cacheGood"_s, details.cacheGood},
                                     {u"bandwidth"_s,
                                      details.bandwidth ? details.bandwidth->label : QString()},
                                     {u"bandwidthNote"_s,
                                      details.bandwidth ? details.bandwidth->note : QString()},
                                     {u"bandwidthFraction"_s,
                                      details.bandwidth ? details.bandwidth->fraction : 0.0}}},
                        {u"url"_s, stream.value(u"url"_s).toString()},
                        {u"provider"_s, provider},
                        {u"file"_s, info.filename},
                        {u"plate"_s, medal.plate},
                        {u"tag"_s, medal.tag.value_or(QString())},
                        {u"finish"_s, core::finishName(medal.finish)},
                        {u"meta"_s, core::metaLine(info)},
                        {u"status"_s, core::statusLabel(status)},
                        {u"instant"_s, status == core::SourceStatus::Instant},
                        {u"warning"_s, rank ? core::bitrateWarning(rank->fit) : QString()},
                        {u"languages"_s, info.languages.join(u" · "_s)},
                        {u"best"_s, false},
                        {u"stream"_s, stream.toVariantMap()},
                    };
                    entries_.append(entry);
                }
            }
            const core::Availability offered = core::summarizeAvailability(allStreams);
            QVariantList groups;
            for (const core::QualityGroup& group : offered.groups) {
                groups.append(QVariantMap{{u"label"_s, group.label},
                                          {u"gold"_s, group.gold},
                                          {u"plate"_s, group.medal.plate},
                                          {u"tag"_s, group.medal.tag.value_or(QString())},
                                          {u"finish"_s, core::finishName(group.medal.finish)},
                                          {u"count"_s, group.count}});
            }
            availability_ = {{u"groups"_s, groups},
                             {u"total"_s, offered.total},
                             {u"subtitleLanguages"_s, offered.subtitleLanguages}};
            present();
        }));
}

void SourcesModel::present() {
    QList<Entry> pool = entries_;
    // Counts per filter: all, 4K, Full HD, HD.
    counts_ = {static_cast<int>(pool.size()), 0, 0, 0};
    for (const Entry& entry : pool) {
        if (entry.tier <= 2) {
            counts_[entry.tier + 1] = counts_[entry.tier + 1].toInt() + 1;
        }
    }
    QList<Entry> kept;
    for (const Entry& entry : pool) {
        if (filter_ == 0 || entry.tier == filter_ - 1) {
            kept.append(entry);
        }
    }
    switch (sort_) {
    case 1:
        std::ranges::stable_sort(kept, [](const Entry& a, const Entry& b) {
            return a.tier != b.tier ? a.tier < b.tier : a.sizeBytes > b.sizeBytes;
        });
        break;
    case 2:
        // A source that never reported a size cannot claim to be the smallest.
        std::ranges::stable_sort(kept, [](const Entry& a, const Entry& b) {
            if ((a.sizeBytes == 0) != (b.sizeBytes == 0)) {
                return b.sizeBytes == 0;
            }
            return a.sizeBytes < b.sizeBytes;
        });
        break;
    case 3:
        std::ranges::stable_sort(kept, [](const Entry& a, const Entry& b) {
            return a.speed != b.speed ? a.speed < b.speed : a.rank < b.rank;
        });
        break;
    default:
        std::ranges::stable_sort(kept,
                                 [](const Entry& a, const Entry& b) { return a.rank < b.rank; });
        break;
    }
    shown_.clear();
    for (qsizetype index = 0; index < kept.size(); ++index) {
        QVariantMap fields = kept.at(index).fields;
        // The pick: the recommended order's first source, whichever order is shown.
        fields.insert(u"best"_s, kept.at(index).rank == 0 && sort_ == 0);
        shown_.append(fields);
    }
    if (loading_) {
        summary_ = tr("Asking your add-ons…");
    } else if (entries_.isEmpty() && answered_ == 0 && failed_ > 0) {
        summary_ = tr("Your add-ons could not be reached.");
    } else {
        const int count = static_cast<int>(entries_.size());
        summary_ = tr("%1 %2 from %3 %4")
                       .arg(count)
                       .arg(count == 1 ? tr("source") : tr("sources"))
                       .arg(answered_)
                       .arg(answered_ == 1 ? tr("add-on") : tr("add-ons"));
    }
    emit changed();
}

}  // namespace halo::app

#include "models/SourcesModel.h"

#include "models/NoticeMap.h"
#include "models/SheetSubject.h"

#include "browse/DetailFacts.h"
#include "browse/SourcePresentation.h"
#include "rules/Ranking.h"
#include "rules/StatusVideo.h"
#include "rules/StreamInfo.h"

#include <QJsonArray>

#include <algorithm>

namespace halo::app {

namespace {

using Qt::Literals::StringLiterals::operator""_s;

/// What went wrong with one add-on, in words that follow its name.
QString failureCopy(const QString& code) {
    if (code == u"timeout"_s) {
        return SourcesModel::tr("did not answer in time");
    }
    if (code == u"upstream_http"_s) {
        return SourcesModel::tr("returned an error");
    }
    if (code == u"blocked_target"_s) {
        return SourcesModel::tr("was blocked for safety");
    }
    if (code == u"invalid_response"_s) {
        return SourcesModel::tr("returned invalid data");
    }
    return SourcesModel::tr("is unavailable");
}

/// "1 source", "3 sources".
QString countLabel(qsizetype count, const QString& singular, const QString& plural) {
    return u"%1 %2"_s.arg(count).arg(count == 1 ? singular : plural);
}

}  // namespace

SourcesModel::SourcesModel(AppData& data, core::LocalPrefs& prefs, QObject* parent)
    : QObject(parent), data_(data), prefs_(prefs), allowance_(data) {
    connect(&allowance_, &AllowanceModel::changed, this, &SourcesModel::changed);
    connect(&allowance_, &AllowanceModel::answered, this, &SourcesModel::followAllowance);
}

QVariantMap SourcesModel::notice() const {
    // The account's own answer words the time for this place.
    return noticeMap(allowance_.notice().has_value() ? allowance_.notice() : heldBack_);
}

bool SourcesModel::blocked() const {
    return !loading_ && heldBack_.has_value() && entries_.isEmpty();
}

void SourcesModel::followAllowance() {
    if (!loading_ && !unreachable_ && !subject_.isEmpty() &&
        allowance_.notice().has_value() != heldBack_.has_value()) {
        loadStreams();
    }
}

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
    allowance_.clear();
    heldBack_.reset();
    entries_.clear();
    availability_.clear();
    failedNames_.clear();
    providers_.clear();
    firstFailure_.clear();
    unreachable_ = false;
    present();
}

void SourcesModel::revealCold() {
    coldRevealed_ = true;
    present();
}

void SourcesModel::retry() {
    if (!subject_.isEmpty()) {
        load(subject_);
    }
}

void SourcesModel::load(const QVariantMap& subject) {
    subject_ = subject;
    // First, so that nobody reads the last video's sources as this one's.
    loadStreams();
    allowance_.load(subject.value(u"videoId"_s).toString());
}

void SourcesModel::loadStreams() {
    const quint64 generation = ++generation_;
    const QVariantMap subject = subject_;
    heldBack_.reset();
    entries_.clear();
    coldRevealed_ = false;
    availability_.clear();
    failedNames_.clear();
    providers_.clear();
    firstFailure_.clear();
    unreachable_ = false;
    answered_ = 0;
    failed_ = 0;
    loading_ = true;
    filter_ = 0;
    sort_ = 0;
    present();
    core::Backend* const client = data_.backend();
    if (client == nullptr) {
        loading_ = false;
        present();
        return;
    }
    // Opened from a page that knew only the title and the video (History,
    // Continue, the next episode): its meta names the episode and holds the
    // poster, for the header and for a download made from here.
    const QString metaId = subject.value(u"metaId"_s).toString();
    if (sheetSubjectIncomplete(subject) && !metaId.isEmpty()) {
        static_cast<void>(client->getMeta(
            subject.value(u"type"_s).toString(), metaId,
            [this, generation](core::Result<QJsonObject> answer) {
                if (generation != generation_ || !answer) {
                    return;
                }
                subject_ = completeSheetSubject(subject_, answer->value(u"meta"_s).toObject());
                emit changed();
            }));
    }
    const double runtimeSeconds = subject.value(u"runtimeMinutes"_s).toDouble() * 60.0;
    const core::StreamRankingInput input{prefs_.measuredLineMbps(),
                                         static_cast<int>(runtimeSeconds)};
    static_cast<void>(client->getStreams(
        subject.value(u"type"_s).toString(), subject.value(u"videoId"_s).toString(), input,
        [this, generation, input](core::Result<QJsonObject> answer) {
            if (generation != generation_) {
                return;
            }
            loading_ = false;
            if (!answer) {
                // The title page's "Ways to watch" reads this as one failure.
                failed_ = 1;
                answered_ = 0;
                unreachable_ = true;
                present();
                return;
            }
            heldBack_ = core::readPlaybackNotice(answer->value(u"notice"_s));
            // Ranked here, across every add-on at once, by the one shared rule.
            const QJsonObject ranked = core::rankStreamResults(*answer, input);
            answered_ = static_cast<int>(ranked.value(u"results"_s).toArray().size());
            failed_ = static_cast<int>(ranked.value(u"errors"_s).toArray().size());
            QVariantList failures;
            for (const QJsonValue& error : ranked.value(u"errors"_s).toArray()) {
                const QString name = core::sanitizeAddonName(
                    error.toObject().value(u"name"_s).toString());
                const QString shown = name.isEmpty() ? tr("An add-on") : name;
                const QString note = failureCopy(error.toObject().value(u"code"_s).toString());
                failedNames_.append(shown);
                if (firstFailure_.isEmpty()) {
                    firstFailure_ = shown + u' ' + note;
                }
                failures.append(
                    QVariantMap{{u"name"_s, shown}, {u"value"_s, note}, {u"answered"_s, false}});
            }
            QJsonArray allStreams;
            for (const QJsonValue& groupValue : ranked.value(u"results"_s).toArray()) {
                const QJsonObject group = groupValue.toObject();
                const QString provider = core::sanitizeAddonName(
                    group.value(u"addon"_s).toObject().value(u"name"_s).toString());
                const QString addonId = group.value(u"addon"_s).toObject().value(u"id"_s).toString();
                const qsizetype before = entries_.size();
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
                                     {u"provider"_s, details.provider},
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
                        {u"addonId"_s, addonId},
                        {u"file"_s, info.filename},
                        // The name a saved copy is matched by; empty when the
                        // add-on named no file, which matches nothing.
                        {u"releaseFile"_s,
                         core::hasIdentifyingFilename(info) ? info.filename : QString()},
                        {u"plate"_s, medal.plate},
                        {u"tag"_s, medal.tag.value_or(QString())},
                        {u"finish"_s, core::finishName(medal.finish)},
                        {u"meta"_s, core::metaLine(info)},
                        {u"status"_s, core::statusLabel(status)},
                        {u"instant"_s, status == core::SourceStatus::Instant},
                        // The status dot's tone: instant green, caching amber, a wait grey.
                        {u"statusKind"_s, status == core::SourceStatus::Instant
                                              ? u"instant"_s
                                              : (status == core::SourceStatus::Caching ? u"caching"_s
                                                                                        : u"cold"_s)},
                        {u"warning"_s, rank ? core::bitrateWarning(rank->fit) : QString()},
                        {u"languages"_s, info.languages.join(u" · "_s)},
                        {u"best"_s, false},
                        {u"stream"_s, stream.toVariantMap()},
                    };
                    entries_.append(entry);
                }
                providers_.append(QVariantMap{
                    {u"name"_s, provider.isEmpty() ? tr("An add-on") : provider},
                    {u"value"_s, countLabel(entries_.size() - before, tr("source"), tr("sources"))},
                    {u"answered"_s, true}});
            }
            providers_.append(failures);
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
    // The pick is the whole pool's top-ranked source, shown in its own block
    // and not repeated below; the rest group by provider in the order shown,
    // and under Recommended the ones that must download first wait behind
    // one row.
    const auto top = std::ranges::min_element(
        entries_, [](const Entry& a, const Entry& b) { return a.rank < b.rank; });
    const bool pickShown = sort_ == 0 && top != entries_.end() &&
                           (filter_ == 0 || top->tier == filter_ - 1);
    constexpr int kNeedsDownload = 2;
    QList<std::pair<QString, QVariantList>> buckets;
    int hiddenCold = 0;
    for (const Entry& entry : std::as_const(kept)) {
        if (pickShown && entry.rank == top->rank &&
            entry.fields.value(u"url"_s) == top->fields.value(u"url"_s)) {
            continue;
        }
        if (sort_ == 0 && !coldRevealed_ && entry.speed == kNeedsDownload) {
            ++hiddenCold;
            continue;
        }
        const QString provider = entry.fields.value(u"provider"_s).toString();
        auto bucket = std::ranges::find_if(
            buckets, [&provider](const auto& candidate) { return candidate.first == provider; });
        QVariantMap row = entry.fields;
        row.insert(u"kind"_s, u"row"_s);
        if (bucket != buckets.end()) {
            bucket->second.append(row);
        } else {
            buckets.append({provider, {row}});
        }
    }
    QVariantList items;
    for (const auto& [provider, rows] : std::as_const(buckets)) {
        items.append(QVariantMap{
            {u"kind"_s, u"header"_s}, {u"name"_s, provider}, {u"count"_s, rows.size()}});
        items.append(rows);
    }
    if (hiddenCold > 0) {
        items.append(QVariantMap{
            {u"kind"_s, u"more"_s},
            {u"label"_s, hiddenCold == 1 ? tr("Show 1 source that needs downloading first")
                                         : tr("Show %1 sources that need downloading first")
                                               .arg(hiddenCold)}});
    }
    listing_ = {{u"pick"_s, pickShown ? QVariant(top->fields) : QVariant(QVariantMap())},
                {u"items"_s, items}};

    summary_ = summaryLine();
    banner_ = bannerNotice();
    qualityMix_ = qualityShares();
    pickerRules_ = rulesFromSettings();
    emit changed();
}

QString SourcesModel::summaryLine() const {
    if (loading_) {
        return tr("Asking your add-ons…");
    }
    if (unreachable_) {
        return tr("No add-on could be reached");
    }
    if (blocked()) {
        return {};
    }
    const int asked = answered_ + failed_;
    if (asked == 0) {
        return tr("No add-on answered");
    }
    const QString addons = failed_ == 0
                               ? countLabel(asked, tr("add-on"), tr("add-ons"))
                               : tr("%1 of %2").arg(answered_).arg(
                                     countLabel(asked, tr("add-on"), tr("add-ons")));
    return countLabel(entries_.size(), tr("source"), tr("sources")) + u" \u00B7 "_s + addons;
}

QVariantMap SourcesModel::bannerNotice() const {
    if (loading_) {
        return {};
    }
    if (unreachable_) {
        return {{u"kind"_s, u"info"_s},
                {u"title"_s, tr("You are offline")},
                {u"body"_s, tr("Only files already downloaded to this device can play right now.")},
                {u"action"_s, tr("Retry connection")}};
    }
    if (heldBack_.has_value()) {
        // Without other sources the notice takes the list's place instead.
        const QVariantMap notice = this->notice();
        return entries_.isEmpty() ? QVariantMap()
                                  : QVariantMap{{u"kind"_s, u"caution"_s},
                                                {u"title"_s, notice.value(u"title"_s)},
                                                {u"body"_s, notice.value(u"text"_s)}};
    }
    if (failed_ == 0) {
        return {};
    }
    const QString title = failed_ == 1 && !firstFailure_.isEmpty()
                              ? firstFailure_
                              : tr("%1 providers did not answer").arg(failed_);
    const QString body =
        answered_ == 0
            ? tr("Nothing was returned, so some sources may be missing.")
            : tr("Showing what the other %1 returned. Some sources may be missing.")
                  .arg(countLabel(answered_, tr("provider"), tr("providers")));
    return {{u"kind"_s, u"caution"_s},
            {u"title"_s, title},
            {u"body"_s, body},
            {u"action"_s, tr("Ask them again")}};
}

QVariantList SourcesModel::qualityShares() const {
    QVariantList shares;
    for (const core::QualityTier tier :
         {core::QualityTier::UltraHd, core::QualityTier::FullHd, core::QualityTier::Hd}) {
        const auto count = std::ranges::count_if(
            entries_, [tier](const Entry& entry) { return entry.tier == static_cast<int>(tier); });
        const double share = entries_.isEmpty() ? 0.0
                                                : static_cast<double>(count) /
                                                      static_cast<double>(entries_.size());
        shares.append(QVariantMap{{u"label"_s, core::tierLabel(tier)},
                                  {u"count"_s, static_cast<int>(count)},
                                  {u"share"_s, share},
                                  {u"tier"_s, static_cast<int>(tier)}});
    }
    return shares;
}

QVariantList SourcesModel::rulesFromSettings() const {
    const QJsonObject settings = data_.settings.value();
    const QString audio = settings.value(u"preferredAudioLang"_s).toString();
    const QString subtitles = settings.value(u"preferredSubtitleLang"_s).toString();
    // Autoplay is on unless the person turned it off.
    const bool autoplay = settings.value(u"autoplayNextEpisode"_s).toBool(true);
    return {
        QVariantMap{{u"name"_s, tr("Prefer sources that play instantly")}, {u"value"_s, tr("On")}},
        QVariantMap{{u"name"_s, tr("Preferred audio language")},
                    {u"value"_s, core::languageName(audio.isEmpty() ? tr("Automatic") : audio)}},
        QVariantMap{{u"name"_s, tr("Preferred subtitles")},
                    {u"value"_s, subtitles.isEmpty() ? tr("Off") : core::languageName(subtitles)}},
        QVariantMap{{u"name"_s, tr("Autoplay next episode")},
                    {u"value"_s, autoplay ? tr("On") : tr("Off")}},
    };
}

}  // namespace halo::app

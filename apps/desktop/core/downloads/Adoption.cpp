#include "downloads/Adoption.h"

#include <QHash>

#include <algorithm>
#include <tuple>

namespace halo::core::downloads {

AdoptionPlan planAdoption(const QList<Record>& records, const QString& from, const QString& to,
                          const QSet<QString>& unreachable, const QSet<QString>& playable) {
    if (from == to) {
        return {};
    }
    // The finished copy each record is replacing, hidden while it downloads.
    QHash<QString, QStringList> hiddenBehind;
    for (const Record& record : records) {
        if (!record.replacedBy.isEmpty() && !record.pendingDeletion) {
            hiddenBehind[record.replacedBy].append(record.jobId);
        }
    }
    QHash<QString, const Record*> byId;
    for (const Record& record : records) {
        byId.insert(record.jobId, &record);
    }
    const auto visible = [](const Record& record, const QString& account) {
        return record.accountKey == account && !record.pendingDeletion &&
               record.replacedBy.isEmpty();
    };
    const auto ownRank = [&unreachable, &playable](const Record& record) {
        if (record.status != Status::Done) {
            return 0;
        }
        if (unreachable.contains(record.jobId)) {
            return 1;
        }
        return playable.contains(record.jobId) ? 2 : 0;
    };
    const auto rank = [&](const Record& record) {
        int best = ownRank(record);
        for (const QString& id : hiddenBehind.value(record.jobId)) {
            if (const Record* backup = byId.value(id)) {
                best = std::max(best, ownRank(*backup));
            }
        }
        return best;
    };

    QSet<QString> discard;
    QSet<QString> forget;
    for (const Record& moving : records) {
        if (!visible(moving, from)) {
            continue;
        }
        const auto existing = std::find_if(records.cbegin(), records.cend(), [&](const Record& r) {
            return visible(r, to) && r.media.videoId == moving.media.videoId;
        });
        if (existing == records.cend()) {
            continue;
        }
        const bool movingWins = std::make_tuple(rank(moving), ownRank(moving)) >
                                std::make_tuple(rank(*existing), ownRank(*existing));
        const Record& loser = movingWins ? *existing : moving;
        QStringList going{loser.jobId};
        going.append(hiddenBehind.value(loser.jobId));
        for (const QString& id : going) {
            (unreachable.contains(id) ? forget : discard).insert(id);
        }
    }

    AdoptionPlan plan;
    for (const Record& record : records) {
        if (record.accountKey == from && !discard.contains(record.jobId) &&
            !forget.contains(record.jobId)) {
            plan.rekey.append(record.jobId);
        }
    }
    plan.discard = QStringList(discard.cbegin(), discard.cend());
    plan.forget = QStringList(forget.cbegin(), forget.cend());
    plan.rekey.sort();
    plan.discard.sort();
    plan.forget.sort();
    return plan;
}

}  // namespace halo::core::downloads

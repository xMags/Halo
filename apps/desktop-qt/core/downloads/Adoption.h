#pragma once

#include "downloads/DownloadTypes.h"

#include <QList>
#include <QSet>
#include <QString>
#include <QStringList>

namespace halo::core::downloads {

/// What moving one partition's downloads into another does, record by record.
struct AdoptionPlan {
    /// Records that change owner.
    QStringList rekey;
    /// Duplicates removed, files included.
    QStringList discard;
    /// Duplicates whose folder cannot be reached: the record goes, the files
    /// stay, since nothing can tell whether they are the only good copy.
    QStringList forget;
};

/// Every record of `from` moves to `to`, except where `to` already shows the
/// same video: there a finished download that plays beats one on a drive
/// that is away, which beats one that is not finished (or whose file is
/// gone), and on a tie the one already in `to` stays. A re-download in
/// progress ranks as the finished copy it is replacing, which would leave
/// with it if it lost; but that copy is hidden and does not play until the
/// re-download ends, so on a tie a copy that plays now wins. A losing
/// record's hidden copy goes with it, so it cannot come back as a second
/// copy, and a loser in `unreachable` is forgotten rather than deleted.
///
/// `playable` holds the finished records whose file is there. The same
/// rule as the retired engine's `plan_adoption`. Each list is sorted.
[[nodiscard]] AdoptionPlan planAdoption(const QList<Record>& records, const QString& from,
                                        const QString& to, const QSet<QString>& unreachable,
                                        const QSet<QString>& playable);

}  // namespace halo::core::downloads

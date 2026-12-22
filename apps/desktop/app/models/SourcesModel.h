#pragma once

#include "models/AllowanceModel.h"
#include "models/AppData.h"
#include "sync/LocalPrefs.h"

#include <QJsonObject>
#include <QObject>
#include <QVariantList>
#include <QVariantMap>
#include <QtQml/qqmlregistration.h>

#include <optional>

namespace halo::app {

/// The sources sheet's data: every stream the account's add-ons offer for one
/// video, ranked for this device by the shared rule, filtered by picture tier
/// and sorted. Streams are asked for with this device's line speed, screen
/// height and the title's runtime, and ranked again here from the same facts,
/// so the order never depends on the server version. GUI thread only.
class SourcesModel : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Created by the application")

    Q_PROPERTY(bool loading READ loading NOTIFY changed FINAL)
    Q_PROPERTY(QVariantMap subject READ subject NOTIFY changed FINAL)
    /// What the list shows: the sources that pass the filter, in the chosen order.
    Q_PROPERTY(QVariantList entries READ entries NOTIFY changed FINAL)
    /// How many sources each filter would show: all, 4K, Full HD, HD.
    Q_PROPERTY(QVariantList filterCounts READ filterCounts NOTIFY changed FINAL)
    /// How many add-ons answered, and how many did not.
    Q_PROPERTY(int answeredAddons READ answeredAddons NOTIFY changed FINAL)
    Q_PROPERTY(int failedAddons READ failedAddons NOTIFY changed FINAL)
    Q_PROPERTY(QString summary READ summary NOTIFY changed FINAL)
    /// What the add-ons offer per quality, for the title page's "Ways to
    /// watch": `groups` (label, gold, plate, tag, finish, count), `total`
    /// and `subtitleLanguages`.
    Q_PROPERTY(QVariantMap availability READ availability NOTIFY changed FINAL)
    /// The names of the add-ons that did not answer ("An add-on" when one
    /// has no name).
    Q_PROPERTY(QStringList failedNames READ failedNames NOTIFY changed FINAL)
    /// What the sheet lists (`buildListing` in sourcesModel.ts): `pick`, the
    /// recommended source in its own block (empty when another order is
    /// chosen or the filter hides it), and `items`, the rest grouped by
    /// provider: `{kind: "header", name, count}`, `{kind: "row", ...entry}`,
    /// and under Recommended one `{kind: "more", label}` standing for the
    /// sources that must download first, until they are revealed.
    Q_PROPERTY(QVariantMap listing READ listing NOTIFY changed FINAL)
    Q_PROPERTY(int filter READ filter WRITE setFilter NOTIFY changed FINAL)
    Q_PROPERTY(int sort READ sort WRITE setSort NOTIFY changed FINAL)
    Q_PROPERTY(QStringList sortNames READ sortNames CONSTANT FINAL)
    /// The request itself failed: no add-on could be asked at all.
    Q_PROPERTY(bool unreachable READ unreachable NOTIFY changed FINAL)
    /// The sheet's notice when add-ons did not answer: `kind` (`caution` when
    /// some failed, `info` when none could be reached), `title`, `body` and
    /// `action`; empty when there is nothing to say.
    Q_PROPERTY(QVariantMap banner READ banner NOTIFY changed FINAL)
    /// Who was asked, for the sheet's footer: `{name, value, answered}`, the
    /// add-ons that answered first with their source count, then the failures.
    Q_PROPERTY(QVariantList providers READ providers NOTIFY changed FINAL)
    /// The pool's share per tier: `{label, count, share, tier}` for 4K, Full
    /// HD and HD.
    Q_PROPERTY(QVariantList qualityMix READ qualityMix NOTIFY changed FINAL)
    /// The account settings that steer the pick: `{name, value}`.
    Q_PROPERTY(QVariantList pickerRules READ pickerRules NOTIFY changed FINAL)
    /// The account's counter of plays, asked for with each video.
    Q_PROPERTY(halo::app::AllowanceModel* allowance READ allowance CONSTANT FINAL)
    /// Why the server's own sources cannot play this video now (`title`,
    /// `text`, `label`, ...); empty when they can.
    Q_PROPERTY(QVariantMap notice READ notice NOTIFY changed FINAL)
    /// There is such a reason, and no other add-on has a source either.
    Q_PROPERTY(bool blocked READ blocked NOTIFY changed FINAL)

public:
    SourcesModel(AppData& data, core::LocalPrefs& prefs, QObject* parent = nullptr);

    [[nodiscard]] bool loading() const noexcept { return loading_; }
    [[nodiscard]] QVariantMap subject() const { return subject_; }
    [[nodiscard]] QVariantList entries() const { return shown_; }
    [[nodiscard]] QVariantList filterCounts() const { return counts_; }
    [[nodiscard]] int answeredAddons() const noexcept { return answered_; }
    [[nodiscard]] int failedAddons() const noexcept { return failed_; }
    [[nodiscard]] QString summary() const { return summary_; }
    [[nodiscard]] QVariantMap availability() const { return availability_; }
    [[nodiscard]] QStringList failedNames() const { return failedNames_; }
    [[nodiscard]] QVariantMap listing() const { return listing_; }
    [[nodiscard]] int filter() const noexcept { return filter_; }
    [[nodiscard]] int sort() const noexcept { return sort_; }
    [[nodiscard]] QStringList sortNames() const;
    [[nodiscard]] bool unreachable() const noexcept { return unreachable_; }
    [[nodiscard]] QVariantMap banner() const { return banner_; }
    [[nodiscard]] QVariantList providers() const { return providers_; }
    [[nodiscard]] QVariantList qualityMix() const { return qualityMix_; }
    [[nodiscard]] QVariantList pickerRules() const { return pickerRules_; }

    [[nodiscard]] AllowanceModel* allowance() noexcept { return &allowance_; }
    [[nodiscard]] QVariantMap notice() const;
    [[nodiscard]] bool blocked() const;

    void setFilter(int filter);
    void setSort(int sort);

    /// Asks every add-on for the subject's video (`type`, `videoId`,
    /// `runtimeMinutes`, ...) and lists what comes back.
    Q_INVOKABLE void load(const QVariantMap& subject);
    Q_INVOKABLE void clear();
    /// Asks the add-ons again for the same subject.
    Q_INVOKABLE void retry();
    /// Lists the sources that must download first, which Recommended folds away.
    Q_INVOKABLE void revealCold();

signals:
    void changed();

private:
    struct Entry {
        QVariantMap fields;
        int tier = 3;
        int speed = 2;
        qint64 sizeBytes = 0;
        int rank = 0;
    };

    /// Asks for the subject's sources, forgetting the ones listed.
    void loadStreams();
    /// Asks for the sources again when the account's answer changed whether
    /// the server lists its own, such as at midnight or after another play.
    void followAllowance();
    void present();
    /// The count line under the sheet's title.
    [[nodiscard]] QString summaryLine() const;
    [[nodiscard]] QVariantMap bannerNotice() const;
    [[nodiscard]] QVariantList qualityShares() const;
    [[nodiscard]] QVariantList rulesFromSettings() const;

    AppData& data_;
    core::LocalPrefs& prefs_;
    bool loading_ = false;
    QVariantMap subject_;
    QList<Entry> entries_;
    QVariantList shown_;
    QVariantList counts_;
    QString summary_;
    QVariantMap availability_;
    QStringList failedNames_;
    QVariantMap listing_;
    QVariantMap banner_;
    QVariantList providers_;
    QVariantList qualityMix_;
    QVariantList pickerRules_;
    /// The first failure in words ("AcmeStreams did not answer in time"), the
    /// banner's title when it is the only one.
    QString firstFailure_;
    bool unreachable_ = false;
    AllowanceModel allowance_;
    /// The server held its own sources back from the last list.
    std::optional<core::PlaybackNotice> heldBack_;
    bool coldRevealed_ = false;
    int filter_ = 0;
    int sort_ = 0;
    int answered_ = 0;
    int failed_ = 0;
    quint64 generation_ = 0;
};

}  // namespace halo::app

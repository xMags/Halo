#pragma once

#include "browse/HomeRows.h"
#include "models/AppData.h"

#include <QAbstractListModel>
#include <QHash>
#include <QJsonArray>
#include <QSet>
#include <QTimer>
#include <QVariantList>
#include <QtQml/qqmlregistration.h>

#include <optional>

namespace halo::app {

/// What Home draws: the featured carousel and one row per shelf (continue
/// watching, recently watched, the library, then a row per catalog). The rows
/// are rebuilt from the account's data whenever it changes, using the shared
/// rules in `core/browse/HomeRows`. GUI thread only.
class HomeModel : public QAbstractListModel {
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Created by the application")

    Q_PROPERTY(int filter READ filter WRITE setFilter NOTIFY filterChanged FINAL)
    /// Up to five titles for the carousel (objects with the preview's fields).
    Q_PROPERTY(QVariantList featured READ featured NOTIFY featuredChanged FINAL)
    /// True while the carousel's pick could still change as catalogs arrive.
    Q_PROPERTY(bool featuredSettled READ featuredSettled NOTIFY featuredChanged FINAL)
    Q_PROPERTY(bool loading READ loading NOTIFY loadingChanged FINAL)
    /// Why Home has nothing to show, or empty.
    Q_PROPERTY(QString note READ note NOTIFY loadingChanged FINAL)

public:
    enum Role {
        KindRole = Qt::UserRole + 1,
        TitleRole,
        SourceRole,
        ItemsRole,
        PendingRole,
        AllRole,
        MoreRole
    };
    Q_ENUM(Role)
    /// 0 all, 1 movies, 2 series: the order of the segmented control.
    enum Filter { All, Movies, Series };
    Q_ENUM(Filter)

    static constexpr int kMaxShelves = 16;
    static constexpr int kShelfLimit = 30;
    static constexpr int kFeaturedCount = 5;
    /// The longest Home waits for history and library before building shelves.
    static constexpr int kLocalWaitMilliseconds = 2500;

    HomeModel(AppData& data, QObject* parent = nullptr);

    [[nodiscard]] int rowCount(const QModelIndex& parent = {}) const override;
    [[nodiscard]] QVariant data(const QModelIndex& index, int role) const override;
    [[nodiscard]] QHash<int, QByteArray> roleNames() const override;

    [[nodiscard]] int filter() const noexcept { return filter_; }
    void setFilter(int filter);
    [[nodiscard]] QVariantList featured() const { return featured_; }
    [[nodiscard]] bool featuredSettled() const noexcept { return featuredSettled_; }
    [[nodiscard]] bool loading() const noexcept { return loading_; }
    [[nodiscard]] QString note() const { return note_; }

    /// Asks again for what failed or aged out; called when Home is shown.
    Q_INVOKABLE void refresh();
    /// Holds rebuilds while the player covers the pages: a playing video
    /// reports its progress every 20 seconds, and rebuilding a page no one
    /// sees holds up the GUI thread, which the video's frames wait on.
    /// Released, one rebuild catches up on what changed meanwhile.
    void setHeld(bool held);
    /// What the sources sheet opens for a featured film played straight from
    /// its card; empty for a series, or a film whose card does not name a
    /// playable video (that one opens its title page instead).
    Q_INVOKABLE QVariantMap playSubject(const QVariantMap& meta) const;

signals:
    void filterChanged();
    void featuredChanged();
    void loadingChanged();

private:
    struct Row {
        QString kind;
        QString title;
        QString source;
        QVariantList items;
        bool pending = false;
        /// Every title the filter keeps, for "See all".
        QVariantList all;
        /// Where more pages come from, for a catalog that takes `skip`.
        QVariantMap more;
    };

    void scheduleRebuild();
    void rebuild();
    /// Drops everything learned for the account that is ending, so the next
    /// one starts from Home's skeleton with nothing of the last one's.
    void forgetAccount();
    /// Makes `rows` the model's rows by the smallest change: rows are matched
    /// by kind, title and source, kept in place and updated role by role,
    /// moved, inserted or removed. Home rebuilds many times while it loads (a
    /// catalog answering, a still arriving), and resetting the model each
    /// time would recreate every shelf and card on the page.
    void publish(QList<Row> rows);
    [[nodiscard]] core::HomeFilter homeFilter() const;
    [[nodiscard]] core::NextEpisodeLookup lookupFor(const core::ContinueNextRequest& request);
    void askForNext(const core::ContinueNextRequest& request);
    /// Reads a continue card's meta once, for its still.
    void askForStill(const QString& type, const QString& metaId, const QString& videoId);
    /// A catalog's titles, asked for when they are not known yet; `waiting`
    /// becomes true while they may still come.
    [[nodiscard]] std::optional<QJsonArray> titlesOf(const core::CatalogRequest& request,
                                                     bool& waiting);
    /// Reads a featured title's meta once, for the logo its catalog entry
    /// lacks (catalog metas are often trimmed, such as TMDB's).
    void askForFeaturedLogo(const QString& type, const QString& metaId);

    AppData& data_;
    int filter_ = All;
    QList<Row> rows_;
    QVariantList featured_;
    bool featuredSettled_ = false;
    bool loading_ = true;
    QString note_;
    QTimer rebuildTimer_;
    bool held_ = false;
    /// A rebuild was asked for while held.
    bool stale_ = false;
    /// How long Home waits for history and library before building shelves
    /// without them (they failed to load, or the server is slow).
    QTimer localWait_;
    bool waitedForLocal_ = false;
    /// Counts accounts: an answer asked for under an earlier one is dropped.
    quint64 generation_ = 0;
    /// Successors already asked about: a failed ask stays unknown and is
    /// asked again on the next visit.
    QHash<QString, core::NextEpisodeLookup> nextEpisodes_;
    QSet<QString> asking_;
    /// What a continue card draws, read from its title's meta.
    struct CardArt {
        /// The episode's thumbnail, else the title's backdrop.
        QString still;
        /// The title's logo art, laid over the still; empty for none.
        QString logo;
    };
    /// By `type:metaId:videoId`, once the title's meta has been read.
    QHash<QString, CardArt> stills_;
    QSet<QString> stillsAsked_;
    /// Stills whose last request failed: their cards show the poster for now,
    /// and the still is asked for again on the next rebuild.
    QSet<QString> stillsFailed_;
    /// A featured title's logo by `type:metaId`, once its meta has been read
    /// or failed; empty for none (the hero shows the name).
    QHash<QString, QString> featuredLogos_;
    QSet<QString> featuredLogosAsked_;
};

}  // namespace halo::app

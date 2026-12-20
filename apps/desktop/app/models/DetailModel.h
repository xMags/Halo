#pragma once

#include "history/WatchMarks.h"
#include "models/AppData.h"
#include "sync/LocalPrefs.h"

#include <QJsonObject>
#include <QObject>
#include <QVariantList>
#include <QVariantMap>
#include <QtQml/qqmlregistration.h>

namespace halo::app {

/// One title's page: its details (asked for through the shared meta cache),
/// the season being shown, the episode playback resumes at, and whether it is
/// in the library. The rules are those of `core/browse/DetailFacts`, and the
/// page opens on the season of the most recently watched episode. GUI thread only.
class DetailModel : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Created by the application")

    Q_PROPERTY(bool loading READ loading NOTIFY changed FINAL)
    Q_PROPERTY(QString error READ error NOTIFY changed FINAL)
    /// The facts the page draws: name, art, facts line, synopsis, trailer...
    Q_PROPERTY(QVariantMap title READ title NOTIFY changed FINAL)
    Q_PROPERTY(QVariantList seasons READ seasons NOTIFY changed FINAL)
    Q_PROPERTY(int season READ season NOTIFY changed FINAL)
    Q_PROPERTY(QVariantList episodes READ episodes NOTIFY changed FINAL)
    Q_PROPERTY(QVariantList credits READ credits NOTIFY changed FINAL)
    /// Whether a cast card can open its person page: the server, or without
    /// an account the device's own TMDB key, answers people lookups.
    Q_PROPERTY(bool peopleAvailable READ peopleAvailable NOTIFY peopleAvailableChanged FINAL)
    Q_PROPERTY(QVariantList about READ about NOTIFY changed FINAL)
    /// "More like this": titles of the same genre, and the genre they share.
    Q_PROPERTY(QVariantList similar READ similar NOTIFY similarChanged FINAL)
    Q_PROPERTY(QString similarGenre READ similarGenre NOTIFY similarChanged FINAL)
    Q_PROPERTY(bool inLibrary READ inLibrary NOTIFY changed FINAL)
    /// What the main button plays: `Play` or `Resume`, with its episode tag.
    Q_PROPERTY(QString playLabel READ playLabel NOTIFY changed FINAL)
    Q_PROPERTY(double playProgress READ playProgress NOTIFY changed FINAL)
    /// `12 min left` on what the main button resumes; empty when nothing is
    /// under way.
    Q_PROPERTY(QString playTimeLeft READ playTimeLeft NOTIFY changed FINAL)
    /// The season's mono line: `10 episodes · 2012`.
    Q_PROPERTY(QString episodesNote READ episodesNote NOTIFY changed FINAL)
    /// A long season's pages (`Episodes 1-25`, ...); empty for one page.
    Q_PROPERTY(QStringList episodePages READ episodePages NOTIFY changed FINAL)
    Q_PROPERTY(int episodePage READ episodePage NOTIFY changed FINAL)

public:
    /// One shelf's worth: enough to page through, not a whole catalog.
    static constexpr int kSimilarLimit = 20;

    /// `prefs` says whether a video opens at its saved place, which the main
    /// button's wording follows.
    DetailModel(AppData& data, core::LocalPrefs& prefs, QObject* parent = nullptr);

    [[nodiscard]] bool loading() const noexcept { return loading_; }
    [[nodiscard]] QString error() const { return error_; }
    [[nodiscard]] QVariantMap title() const { return title_; }
    [[nodiscard]] QVariantList seasons() const { return seasons_; }
    [[nodiscard]] int season() const noexcept { return season_; }
    [[nodiscard]] QVariantList episodes() const { return episodes_; }
    [[nodiscard]] QVariantList credits() const { return credits_; }
    [[nodiscard]] bool peopleAvailable() const {
        return data_.capabilities.loaded() && data_.capabilities.capabilities().people;
    }
    [[nodiscard]] QVariantList about() const { return about_; }
    [[nodiscard]] QVariantList similar() const { return similar_; }
    [[nodiscard]] QString similarGenre() const { return similarGenre_; }
    [[nodiscard]] bool inLibrary() const noexcept { return inLibrary_; }
    [[nodiscard]] QString playLabel() const { return playLabel_; }
    [[nodiscard]] double playProgress() const noexcept { return playProgress_; }
    [[nodiscard]] QString playTimeLeft() const { return playTimeLeft_; }
    [[nodiscard]] QString episodesNote() const { return episodesNote_; }
    [[nodiscard]] QStringList episodePages() const { return episodePages_; }
    [[nodiscard]] int episodePage() const noexcept { return episodePage_; }

    /// Opens a title; its page loads at once, from the cache when it can.
    Q_INVOKABLE void open(const QString& type, const QString& id);
    Q_INVOKABLE void showSeason(int season);
    /// Shows one page of a long season.
    Q_INVOKABLE void showEpisodePage(int page);
    Q_INVOKABLE void toggleLibrary();
    /// Marks one video watched, or as never started. For an episode,
    /// `markEarlierWatched` does the same for every episode before it.
    Q_INVOKABLE void markWatched(const QString& videoId);
    Q_INVOKABLE void markUnwatched(const QString& videoId);
    Q_INVOKABLE void markEarlierWatched(const QString& videoId);
    /// The subject the sources sheet opens with: `videoId` empty is the main
    /// button's target (the episode resumed, the first of the season, or the film).
    Q_INVOKABLE QVariantMap sheetSubject(const QString& videoId = {}) const;

signals:
    void changed();
    void peopleAvailableChanged();
    void similarChanged();

private:
    void loadSimilar();
    [[nodiscard]] core::WatchMarkTarget markTarget(const QString& videoId) const;
    [[nodiscard]] std::optional<double> runtimeSeconds(const QString& videoId) const;
    QVariantList similar_;
    QString similarGenre_;
    core::Call similarCall_;
    void rebuild();

    AppData& data_;
    core::LocalPrefs& prefs_;
    QString type_;
    QString id_;
    QJsonObject meta_;
    bool haveMeta_ = false;
    bool loading_ = false;
    QString error_;
    QVariantMap title_;
    QVariantList seasons_;
    QVariantList episodes_;
    QVariantList credits_;
    QVariantList about_;
    int season_ = -1;
    bool seasonChosen_ = false;
    bool inLibrary_ = false;
    QString playLabel_;
    double playProgress_ = 0.0;
    QString playTimeLeft_;
    QString episodesNote_;
    QStringList episodePages_;
    int episodePage_ = 0;
    /// The page picked by hand; -1 opens on the page in progress.
    int chosenPage_ = -1;
    QString targetVideoId_;
    quint64 generation_ = 0;
};

}  // namespace halo::app

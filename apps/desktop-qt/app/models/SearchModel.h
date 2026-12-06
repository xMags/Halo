#pragma once

#include "api/HaloClient.h"
#include "magnets/MagnetPolicy.h"
#include "models/AppData.h"
#include "people/PeopleRows.h"
#include "search/SearchBoard.h"
#include "search/SearchInput.h"

#include <QElapsedTimer>
#include <QHash>
#include <QObject>
#include <QSet>
#include <QSettings>
#include <QTimer>
#include <QVariantList>
#include <QVariantMap>
#include <QtQml/qqmlregistration.h>

#include <memory>
#include <optional>

namespace halo::app {

/// One query's search, from the catalogs' answers to what the page shows:
/// every film and series catalog that can search is asked at once (one
/// immediate second try for a catalog that fails, none after a 429), and the
/// results are revealed once, when every catalog has answered or 1.2 s after
/// the query with something to show. From then on late answers only fill in
/// cards or add them after the last (`SearchBoard`), so nothing a viewer is
/// looking at moves. The saved library is matched against the query without
/// asking anyone. GUI thread only.
class SearchModel : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Created by the application")

    /// The text in the box; searching starts after a short pause.
    Q_PROPERTY(QString text READ text WRITE setText NOTIFY textChanged FINAL)
    /// 0 all, 1 movies, 2 series.
    Q_PROPERTY(int filter READ filter WRITE setFilter NOTIFY filterChanged FINAL)
    /// No query to search: the page shows its idle state.
    Q_PROPERTY(bool idle READ idle NOTIFY viewChanged FINAL)
    /// Waiting for this query's reveal, showing the previous one's results dimmed.
    Q_PROPERTY(bool stale READ stale NOTIFY viewChanged FINAL)
    /// Waiting for a first reveal with nothing to show: placeholders.
    Q_PROPERTY(bool skeleton READ skeleton NOTIFY viewChanged FINAL)
    Q_PROPERTY(QVariantMap topMatch READ topMatch NOTIFY viewChanged FINAL)
    Q_PROPERTY(QVariantList library READ library NOTIFY viewChanged FINAL)
    /// Up to three people the words name: `{tmdbId, name, photo, line}`.
    Q_PROPERTY(QVariantList people READ people NOTIFY viewChanged FINAL)
    Q_PROPERTY(QVariantList results READ results NOTIFY viewChanged FINAL)
    Q_PROPERTY(QString statusText READ statusText NOTIFY viewChanged FINAL)
    Q_PROPERTY(bool statusSpinner READ statusSpinner NOTIFY viewChanged FINAL)
    Q_PROPERTY(bool statusFailed READ statusFailed NOTIFY viewChanged FINAL)
    Q_PROPERTY(bool noAddons READ noAddons NOTIFY viewChanged FINAL)
    Q_PROPERTY(bool addonsUnreachable READ addonsUnreachable NOTIFY viewChanged FINAL)
    Q_PROPERTY(bool nothingFound READ nothingFound NOTIFY viewChanged FINAL)
    Q_PROPERTY(bool filteredEmpty READ filteredEmpty NOTIFY viewChanged FINAL)
    /// What the box holds when it is not words: a pasted link or id, as the
    /// card for it describes (`kind`, `title`, `message`, ...), or empty.
    Q_PROPERTY(QVariantMap pasted READ pasted NOTIFY pastedChanged FINAL)
    /// Recent searches, newest first: `{term, at}`.
    Q_PROPERTY(QVariantList recent READ recent NOTIFY recentChanged FINAL)
    /// Suggestions for what is typed: past searches holding it, then names found.
    Q_PROPERTY(QStringList suggestions READ suggestions NOTIFY viewChanged FINAL)
    /// What the server can do for Search: `people`, `lookup` (TVDB and IMDb
    /// person links) and `magnets`, for the hints and the placeholder.
    Q_PROPERTY(QVariantMap capabilities READ capabilities NOTIFY capabilitiesChanged FINAL)

public:
    enum Filter { All, Movies, Series };
    Q_ENUM(Filter)

    /// A catalog's answer so far.
    enum class Phase { Pending, Done, Failed };

    /// The most the search box holds: the longest web link it reads
    /// (`core::kSearchWebLinkMaxLength`).
    static constexpr int kFieldMaximumLength = core::kSearchWebLinkMaxLength;

    /// `data` and `settings` outlive this.
    SearchModel(AppData& data, QSettings& settings, QObject* parent = nullptr);
    ~SearchModel() override;

    [[nodiscard]] QString text() const { return text_; }
    void setText(const QString& text);
    [[nodiscard]] int filter() const noexcept { return filter_; }
    void setFilter(int filter);

    [[nodiscard]] bool idle() const noexcept;
    [[nodiscard]] bool stale() const noexcept;
    [[nodiscard]] bool skeleton() const noexcept;
    [[nodiscard]] QVariantMap topMatch() const;
    [[nodiscard]] QVariantList library() const;
    [[nodiscard]] QVariantList people() const { return cachedPeople_; }
    [[nodiscard]] QVariantMap capabilities() const;
    [[nodiscard]] QVariantList results() const;
    [[nodiscard]] QString statusText() const { return statusText_; }
    [[nodiscard]] bool statusSpinner() const noexcept { return statusSpinner_; }
    [[nodiscard]] bool statusFailed() const noexcept { return statusFailed_; }
    [[nodiscard]] bool noAddons() const noexcept { return noAddons_; }
    [[nodiscard]] bool addonsUnreachable() const noexcept { return addonsUnreachable_; }
    [[nodiscard]] bool nothingFound() const noexcept { return nothingFound_; }
    [[nodiscard]] bool filteredEmpty() const noexcept { return filteredEmpty_; }
    [[nodiscard]] QVariantMap pasted() const { return pasted_; }
    [[nodiscard]] QVariantList recent() const;
    [[nodiscard]] QStringList suggestions() const;

    /// Searches `text` now, without waiting for the pause (Enter, a recent
    /// search, a suggestion): the term also joins the recent searches.
    Q_INVOKABLE void submit(const QString& text);
    /// Enter in the box: the top match shown for exactly what the box holds
    /// opens, as the hint beside it says; any other text is searched now.
    Q_INVOKABLE void accept(const QString& text);
    /// Asks every catalog again for the same words.
    Q_INVOKABLE void retry();
    /// Empties the box and the results.
    Q_INVOKABLE void clear();
    /// Does what the pasted link or id says: opens the title, or plays the link.
    Q_INVOKABLE void openPasted();
    Q_INVOKABLE void removeRecent(const QString& term);
    Q_INVOKABLE void clearRecent();

signals:
    void capabilitiesChanged();
    void textChanged();
    void filterChanged();
    void viewChanged();
    void pastedChanged();
    void recentChanged();
    /// A pasted IMDb id was found to be this title: open its page.
    void openTitle(const QString& type, const QString& id);
    /// A pasted web link to play as it is, away from the history.
    void playLink(const QString& url, const QString& title);

private:
    struct Slot {
        core::BoardTarget target;
        int addonRank = 0;
        Phase phase = Phase::Pending;
        QList<core::SearchTitle> titles;
        core::Call call;
        /// Whether the board has been given this answer.
        bool absorbed = false;
        bool retried = false;
    };

    /// One query's board and what was decided at its reveal.
    struct Session {
        QString query;
        core::SearchBoard board;
        QElapsedTimer askedAt;
        bool revealed = false;
        QList<Slot> catalogs;
        bool addonsListed = false;
        QList<core::SearchTitle> library;
        QSet<QString> libraryIdentities;
        /// The people the server found for the words, once it has answered.
        bool peopleAsked = false;
        bool peopleDone = false;
        QList<core::PersonSummary> people;
        std::optional<int> bestTier;
        core::Call peopleCall;
        /// A person whose exact name was typed: their films are one more answer.
        bool named = false;
        bool creditsPending = false;
        bool creditsAbsorbed = false;
        bool personAdmitted = false;
        QList<core::SearchTitle> credits;
        core::Call creditsCall;
    };

    void stopSearch();
    void restartSearch();
    void begin(const QString& query);
    void askPeople();
    /// A pasted magnet, through the server's debrid account.
    void askMagnet(const QString& infoHash, const QString& name);
    void answerMagnet(core::Result<QJsonObject> answer, quint64 generation);
    void renderMagnet();
    void pollMagnet();
    /// Stops everything a pasted magnet set going and forgets it.
    void forgetMagnet();
    /// Stops asking about the magnet: no more polls, and an answer still on
    /// its way is dropped.
    void dropMagnetCall();
    void askCredits(qint64 tmdbId);
    void ask(int slotIndex);
    void answered(quint64 generation, int slotIndex, core::Result<QJsonObject> answer);
    void evaluate();
    [[nodiscard]] QList<core::SearchAnswer> collect(bool onlyNew);
    void rebuildView();
    void classifyPasted(const QString& trimmed);
    void rememberTerm(const QString& term);
    /// `text` cut to what the box holds, never splitting a surrogate pair.
    [[nodiscard]] static QString fieldText(const QString& text);
    /// What the catalogs are asked: the box's text cut to a query's length.
    [[nodiscard]] QString query() const;
    void writeRecent(const QList<QPair<QString, qint64>>& entries);
    [[nodiscard]] QList<QPair<QString, qint64>> readRecent() const;
    [[nodiscard]] QList<core::SearchTitle> libraryMatches(const QString& query) const;
    [[nodiscard]] QList<core::SearchTitle> ofKind(const QList<core::SearchTitle>& titles) const;

    AppData& data_;
    QSettings& settings_;
    QString text_;
    int filter_ = All;
    QTimer debounce_;
    QTimer revealCheck_;
    quint64 generation_ = 0;
    quint64 lookupGeneration_ = 0;
    std::unique_ptr<Session> session_;
    /// The last revealed session's results, shown dimmed while the next query is awaited.
    std::unique_ptr<Session> shown_;
    QVariantMap pasted_;
    QString magnetHash_;
    QString magnetName_;
    std::optional<core::MagnetRequest> magnetRequest_;
    core::MagnetPhase magnetPhase_ = core::MagnetPhase::Unavailable;
    core::Call magnetCall_;
    QTimer magnetPoll_;
    quint64 magnetGeneration_ = 0;
    /// A cancelled magnet's forget is on its way, so "Start again" waits for
    /// it: sent at once, the add could reach the server first and be undone.
    bool magnetForgetting_ = false;
    bool askAfterForget_ = false;
    quint64 magnetForgetTurn_ = 0;
    std::optional<core::MagnetCard> magnetCard_;
    QString statusText_;
    bool statusSpinner_ = false;
    bool statusFailed_ = false;
    bool noAddons_ = false;
    bool addonsUnreachable_ = false;
    bool nothingFound_ = false;
    bool filteredEmpty_ = false;
    QStringList suggestions_;
    QVariantList cachedResults_;
    QVariantList cachedLibrary_;
    QVariantList cachedPeople_;
    QVariantMap cachedTop_;
};

}  // namespace halo::app

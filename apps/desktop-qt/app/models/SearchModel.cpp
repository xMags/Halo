#include "models/SearchModel.h"

#include "api/Bounded.h"
#include "magnets/MagnetReaders.h"
#include "people/PeopleRows.h"
#include "rules/SearchResults.h"
#include "search/SearchInput.h"

#include <QDate>
#include <QDateTime>
#include <QElapsedTimer>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

#include <algorithm>
#include <memory>

namespace halo::app {

namespace {

using Qt::Literals::StringLiterals::operator""_s;

/// How often an unrevealed query checks whether its reveal is due.
constexpr int kRevealCheckMs = 100;
/// At most this many recent searches are kept.
constexpr qsizetype kRecentLimit = 20;
const QString kRecentKey = u"search/history"_s;

QVariantMap toMap(const core::SearchTitle& title) {
    return title.toVariantMap();
}

QVariantList toList(const QList<core::SearchTitle>& titles) {
    QVariantList list;
    list.reserve(titles.size());
    for (const core::SearchTitle& title : titles) {
        list.append(toMap(title));
    }
    return list;
}

QString kindOf(int filter) {
    return filter == SearchModel::Movies
               ? u"movie"_s
               : (filter == SearchModel::Series ? u"series"_s : QString());
}

QSet<QString> identitiesOf(const QList<core::SearchTitle>& titles) {
    QSet<QString> identities;
    for (const core::SearchTitle& title : titles) {
        for (const QString& identity : core::titleIdentities(title)) {
            identities.insert(identity);
        }
    }
    return identities;
}

}  // namespace

SearchModel::SearchModel(AppData& data, QSettings& settings, QObject* parent)
    : QObject(parent), data_(data), settings_(settings) {
    debounce_.setSingleShot(true);
    debounce_.setInterval(core::kSearchDebounceMs);
    connect(&debounce_, &QTimer::timeout, this, &SearchModel::restartSearch);
    revealCheck_.setInterval(kRevealCheckMs);
    magnetPoll_.setInterval(2000);
    connect(&magnetPoll_, &QTimer::timeout, this, &SearchModel::pollMagnet);
    connect(&revealCheck_, &QTimer::timeout, this, &SearchModel::evaluate);
    connect(&data_.addons, &core::AddonRepository::changed, this, &SearchModel::evaluate);
    connect(&data_.capabilities, &core::CapabilitiesRepository::changed, this, [this] {
        emit capabilitiesChanged();
        evaluate();
        // What a server offers can arrive after the paste: a magnet read as
        // unavailable is asked again once it says it opens them.
        if (!text_.isEmpty()) {
            classifyPasted(text_.trimmed());
        }
    });
    connect(&data_.library, &core::LibraryRepository::changed, this, &SearchModel::rebuildView);
    // Nothing of one account's search is shown to the next: the box, the
    // results and a pasted link's card go, and answers still coming are
    // dropped by the generations.
    connect(&data_, &AppData::accountEnding, this, [this] {
        ++lookupGeneration_;
        clear();
    });
}

SearchModel::~SearchModel() {
    ++generation_;
    if (session_) {
        for (Slot& slot : session_->catalogs) {
            if (slot.call) {
                slot.call->cancel();
            }
        }
    }
}

bool SearchModel::idle() const noexcept {
    return !session_;
}

bool SearchModel::stale() const noexcept {
    return session_ && !session_->revealed && shown_ != nullptr;
}

bool SearchModel::skeleton() const noexcept {
    return session_ && !session_->revealed && shown_ == nullptr;
}

QVariantMap SearchModel::topMatch() const {
    return cachedTop_;
}

QVariantList SearchModel::library() const {
    return cachedLibrary_;
}

QVariantList SearchModel::results() const {
    return cachedResults_;
}

QStringList SearchModel::suggestions() const {
    return suggestions_;
}

QVariantList SearchModel::recent() const {
    QVariantList list;
    for (const auto& [term, at] : readRecent()) {
        list.append(QVariantMap{{u"term"_s, term}, {u"at"_s, at}});
    }
    return list;
}

QList<QPair<QString, qint64>> SearchModel::readRecent() const {
    QList<QPair<QString, qint64>> entries;
    const QJsonArray stored =
        QJsonDocument::fromJson(settings_.value(kRecentKey).toString().toUtf8()).array();
    for (const QJsonValue& value : stored) {
        const QJsonObject row = value.toObject();
        const QString term = row.value(u"term"_s).toString();
        if (!term.isEmpty()) {
            entries.append(
                {term, core::boundedCast<qint64>(row.value(u"at"_s).toDouble()).value_or(0)});
        }
    }
    return entries;
}

void SearchModel::writeRecent(const QList<QPair<QString, qint64>>& entries) {
    QJsonArray array;
    for (const auto& [term, at] : entries) {
        array.append(QJsonObject{{u"term"_s, term}, {u"at"_s, static_cast<double>(at)}});
    }
    settings_.setValue(kRecentKey,
                       QString::fromUtf8(QJsonDocument(array).toJson(QJsonDocument::Compact)));
    emit recentChanged();
}

void SearchModel::rememberTerm(const QString& term) {
    const QString trimmed = term.trimmed();
    if (trimmed.size() < 2) {
        return;
    }
    QList<QPair<QString, qint64>> entries = readRecent();
    entries.removeIf([&trimmed](const auto& entry) {
        return entry.first.compare(trimmed, Qt::CaseInsensitive) == 0;
    });
    entries.prepend({trimmed, QDateTime::currentMSecsSinceEpoch()});
    while (entries.size() > kRecentLimit) {
        entries.removeLast();
    }
    writeRecent(entries);
}

void SearchModel::removeRecent(const QString& term) {
    QList<QPair<QString, qint64>> entries = readRecent();
    entries.removeIf([&term](const auto& entry) { return entry.first == term; });
    writeRecent(entries);
}

void SearchModel::clearRecent() {
    writeRecent({});
}

void SearchModel::setFilter(int filter) {
    if (filter_ == filter) {
        return;
    }
    filter_ = filter;
    emit filterChanged();
    rebuildView();
}

// The box keeps what was typed or pasted, up to the longest link it reads:
// a signed link or a magnet with a long name must be read whole. Only what
// the catalogs are asked is cut to a query's length (`query`).
void SearchModel::setText(const QString& text) {
    const QString kept = fieldText(text);
    if (text_ == kept) {
        return;
    }
    text_ = kept;
    emit textChanged();
    classifyPasted(kept.trimmed());
    if (!pasted_.isEmpty() || !core::isSearchableQuery(query())) {
        debounce_.stop();
        stopSearch();
        return;
    }
    debounce_.start();
}

void SearchModel::submit(const QString& text) {
    if (const QString kept = fieldText(text); text_ != kept) {
        text_ = kept;
        emit textChanged();
        classifyPasted(text_.trimmed());
    }
    if (!pasted_.isEmpty() || !core::isSearchableQuery(query())) {
        return;
    }
    debounce_.stop();
    rememberTerm(query());
    restartSearch();
}

void SearchModel::accept(const QString& text) {
    const QString type = cachedTop_.value(u"type"_s).toString();
    const bool shown = filter_ == All || type == (filter_ == Movies ? u"movie"_s : u"series"_s);
    if (session_ && session_->revealed && !cachedTop_.isEmpty() && shown &&
        fieldText(text) == text_ && session_->query == query().trimmed()) {
        rememberTerm(query());
        emit openTitle(type, cachedTop_.value(u"id"_s).toString());
        return;
    }
    submit(text);
}

QString SearchModel::fieldText(const QString& text) {
    if (text.size() <= kFieldMaximumLength) {
        return text;
    }
    qsizetype length = kFieldMaximumLength;
    if (text.at(length - 1).isHighSurrogate()) {
        length -= 1;
    }
    return text.left(length);
}

QString SearchModel::query() const {
    return core::cappedQuery(text_);
}

void SearchModel::stopSearch() {
    revealCheck_.stop();
    ++generation_;
    if (session_) {
        for (Slot& slot : session_->catalogs) {
            if (slot.call) {
                slot.call->cancel();
            }
        }
    }
    session_.reset();
    shown_.reset();
    rebuildView();
}

void SearchModel::clear() {
    debounce_.stop();
    stopSearch();
    if (!text_.isEmpty()) {
        text_.clear();
        emit textChanged();
    }
    classifyPasted({});
}

void SearchModel::openPasted() {
    const QString kind = pasted_.value(u"kind"_s).toString();
    if (kind == u"webLink"_s) {
        emit playLink(pasted_.value(u"url"_s).toString(), pasted_.value(u"title"_s).toString());
        return;
    }
    if (kind == u"magnet"_s) {
        if (!magnetCard_.has_value()) {
            return;
        }
        switch (magnetCard_->action) {
        case core::MagnetCardAction::OpenTitle:
            if (magnetCard_->identity.has_value()) {
                emit openTitle(magnetCard_->identity->type, magnetCard_->identity->id);
            }
            break;
        case core::MagnetCardAction::PlayUnidentified:
            if (magnetCard_->unidentifiedFile.has_value()) {
                emit playLink(magnetCard_->unidentifiedFile->playUrl,
                              magnetCard_->unidentifiedFile->name);
            }
            break;
        case core::MagnetCardAction::Cancel:
            if (magnetRequest_.has_value()) {
                if (core::HaloClient* const client = data_.client()) {
                    static_cast<void>(client->forgetMagnet(magnetRequest_->id,
                                                           [](core::Result<std::monostate>) {}));
                }
            }
            magnetPoll_.stop();
            magnetPhase_ = core::MagnetPhase::Stopped;
            renderMagnet();
            break;
        case core::MagnetCardAction::Retry: {
            const QString hash = magnetHash_;
            magnetHash_.clear();
            askMagnet(hash, magnetName_);
            break;
        }
        case core::MagnetCardAction::None:
            break;
        }
        return;
    }
    if (kind != u"imdbTitle"_s) {
        return;
    }
    // An IMDb id names a film or a series: ask the add-ons for both at once.
    const QString id = pasted_.value(u"imdbId"_s).toString();
    struct Pending {
        int left = 2;
        QString found;
    };
    auto pending = std::make_shared<Pending>();
    const quint64 generation = ++lookupGeneration_;
    for (const QString& type : {u"movie"_s, u"series"_s}) {
        data_.metas.get(
            type, id, [this, pending, generation, type, id](core::Result<QJsonObject> answer) {
                if (generation != lookupGeneration_) {
                    return;
                }
                if (answer.has_value() && pending->found.isEmpty()) {
                    pending->found = type;
                    emit openTitle(type, id);
                }
                if (--pending->left == 0 && pending->found.isEmpty()) {
                    pasted_.insert(u"title"_s, tr("No add-on knows this title"));
                    pasted_.insert(u"tone"_s, u"bad"_s);
                    pasted_.insert(u"message"_s,
                                   tr("%1 was not found by any of your add-ons.").arg(id));
                    emit pastedChanged();
                }
            });
    }
}

QVariantMap SearchModel::capabilities() const {
    const core::Capabilities& offered = data_.capabilities.capabilities();
    return {{u"people"_s, offered.people},
            {u"lookup"_s, offered.lookup},
            {u"magnets"_s, offered.magnets}};
}

void SearchModel::retry() {
    if (!core::isSearchableQuery(query())) {
        return;
    }
    data_.addons.refresh();
    restartSearch();
}

void SearchModel::restartSearch() {
    const QString asked = query().trimmed();
    if (!core::isSearchableQuery(asked) || !pasted_.isEmpty()) {
        return;
    }
    begin(asked);
}

void SearchModel::begin(const QString& query) {
    ++generation_;
    if (session_) {
        for (Slot& slot : session_->catalogs) {
            if (slot.call) {
                slot.call->cancel();
            }
        }
        if (session_->revealed) {
            shown_ = std::move(session_);
        }
    }
    session_ = std::make_unique<Session>();
    session_->query = query;
    session_->askedAt.start();
    if (!data_.addons.loaded()) {
        data_.addons.refresh();
    }
    askPeople();
    evaluate();
    revealCheck_.start();
    rebuildView();
}

void SearchModel::askPeople() {
    core::HaloClient* const client = data_.client();
    Session& session = *session_;
    if (session.peopleAsked || session.peopleDone) {
        return;
    }
    // What the server offers is read once signed in; until then the question waits.
    if (client == nullptr || !data_.capabilities.loaded()) {
        return;
    }
    if (!data_.capabilities.capabilities().people) {
        session.peopleDone = true;
        return;
    }
    session.peopleAsked = true;
    const quint64 generation = generation_;
    session.peopleCall =
        client->searchPeople(session.query, [this, generation](core::Result<QJsonObject> answer) {
            if (generation != generation_ || !session_) {
                return;
            }
            Session& current = *session_;
            current.peopleDone = true;
            if (answer.has_value()) {
                current.people.clear();
                for (const QJsonValue& value : answer->value(u"people"_s).toArray()) {
                    const QJsonObject row = value.toObject();
                    core::PersonSummary person;
                    person.tmdbId =
                        core::boundedCast<qint64>(row.value(u"tmdbId"_s).toDouble()).value_or(0);
                    person.name = row.value(u"name"_s).toString();
                    if (person.tmdbId <= 0 || person.name.isEmpty()) {
                        continue;
                    }
                    person.knownFor = row.value(u"knownFor"_s).toString();
                    // Photos only from TMDB's own image host.
                    const QString photo = row.value(u"photo"_s).toString();
                    if (photo.startsWith(u"https://image.tmdb.org/t/p/"_s)) {
                        person.photo = photo;
                    }
                    person.popularity = row.value(u"popularity"_s).toDouble();
                    for (const QJsonValue& title : row.value(u"knownForTitles"_s).toArray()) {
                        person.knownForTitles.append(title.toString());
                    }
                    current.people.append(person);
                }
            }
            // A misspelling is read, from here on, by the name the server corrected it to.
            const QString corrected =
                answer.has_value() ? answer->value(u"corrected"_s).toString() : QString();
            const auto named = core::exactNamePerson(
                current.people, corrected.isEmpty() ? current.query : corrected);
            if (named.has_value()) {
                current.named = true;
                askCredits(named->tmdbId);
            }
            evaluate();
            if (current.revealed) {
                rebuildView();
            }
        });
}

void SearchModel::askCredits(qint64 tmdbId) {
    core::HaloClient* const client = data_.client();
    Session& session = *session_;
    if (client == nullptr) {
        return;
    }
    session.creditsPending = true;
    const quint64 generation = generation_;
    session.creditsCall =
        client->getPerson(tmdbId, [this, generation](core::Result<QJsonObject> answer) {
            if (generation != generation_ || !session_) {
                return;
            }
            Session& current = *session_;
            current.creditsPending = false;
            // No answer reads as no films: the add-ons' results stand as they are.
            if (answer.has_value()) {
                QList<core::PersonCredit> credits;
                for (const QJsonValue& value : answer->value(u"credits"_s).toArray()) {
                    const QJsonObject row = value.toObject();
                    core::PersonCredit credit;
                    credit.type = row.value(u"type"_s).toString();
                    credit.imdbId = row.value(u"imdbId"_s).toString();
                    credit.name = row.value(u"name"_s).toString();
                    const QString year = row.value(u"year"_s).toString();
                    credit.year = year.isEmpty() ? std::nullopt : std::optional(year);
                    const QString poster = row.value(u"poster"_s).toString();
                    credit.poster = poster.isEmpty() ? std::nullopt : std::optional(poster);
                    credits.append(credit);
                }
                current.credits = core::creditTitles(credits);
            }
            evaluate();
            if (current.revealed) {
                rebuildView();
            }
        });
}

void SearchModel::ask(int slotIndex) {
    core::HaloClient* const client = data_.client();
    Slot& slot = session_->catalogs[slotIndex];
    if (client == nullptr) {
        slot.phase = Phase::Failed;
        return;
    }
    const quint64 generation = generation_;
    slot.call = client->getCatalog(slot.target.addonId, slot.target.type, slot.target.id,
                                   {{u"search"_s, session_->query}},
                                   [this, generation, slotIndex](core::Result<QJsonObject> answer) {
                                       answered(generation, slotIndex, std::move(answer));
                                   });
}

void SearchModel::answered(quint64 generation, int slotIndex, core::Result<QJsonObject> answer) {
    if (generation != generation_ || !session_ || slotIndex >= session_->catalogs.size()) {
        return;
    }
    Slot& slot = session_->catalogs[slotIndex];
    slot.call.reset();
    if (!answer.has_value()) {
        const core::Error& error = answer.error();
        if (error.kind == core::ErrorKind::Cancelled) {
            return;
        }
        // One immediate second try, none after "slow down".
        if (!slot.retried && error.status != 429) {
            slot.retried = true;
            ask(slotIndex);
            return;
        }
        slot.phase = Phase::Failed;
        evaluate();
        return;
    }
    slot.titles.clear();
    for (const QJsonValue& value : core::uniqueMetas(answer->value(u"metas"_s).toArray())) {
        slot.titles.append(value.toObject());
    }
    slot.phase = Phase::Done;
    evaluate();
}

QList<core::SearchAnswer> SearchModel::collect(bool onlyNew) {
    QList<core::SearchAnswer> answers;
    for (Slot& slot : session_->catalogs) {
        if (slot.phase == Phase::Pending) {
            continue;
        }
        const bool fresh = !slot.absorbed;
        slot.absorbed = true;
        if ((onlyNew && !fresh) || slot.phase != Phase::Done || slot.titles.isEmpty()) {
            continue;
        }
        answers.append(core::SearchAnswer{slot.target, slot.titles, slot.addonRank});
    }
    // The named person's films, one more answer after every catalog's.
    Session& session = *session_;
    if (!session.credits.isEmpty() && !session.creditsPending) {
        const bool fresh = !session.creditsAbsorbed;
        session.creditsAbsorbed = true;
        if (!onlyNew || fresh) {
            core::SearchAnswer credits;
            credits.target.key = u"people/credits"_s;
            credits.titles = session.credits;
            credits.addonRank = static_cast<int>(session.catalogs.size());
            answers.append(credits);
        }
    }
    return answers;
}

QList<core::SearchTitle> SearchModel::libraryMatches(const QString& query) const {
    const QStringList words = core::foldedText(query).split(QChar::Space, Qt::SkipEmptyParts);
    if (words.isEmpty()) {
        return {};
    }
    QList<core::LibraryItem> matching;
    for (const core::LibraryItem& item : data_.library.visible()) {
        const QString name = core::foldedText(item.name);
        if (std::ranges::all_of(words,
                                [&name](const QString& word) { return name.contains(word); })) {
            matching.append(item);
        }
    }
    std::ranges::stable_sort(matching, [](const core::LibraryItem& a, const core::LibraryItem& b) {
        return a.addedAt > b.addedAt;
    });
    QList<core::SearchTitle> titles;
    for (const core::LibraryItem& item : matching) {
        QJsonObject title{{u"id"_s, item.id.mid(item.type.size() + 1)},
                          {u"type"_s, item.type},
                          {u"name"_s, item.name}};
        if (item.poster.has_value() && !item.poster->isEmpty()) {
            title.insert(u"poster"_s, *item.poster);
        }
        titles.append(title);
    }
    return titles;
}

void SearchModel::evaluate() {
    if (!session_) {
        revealCheck_.stop();
        return;
    }
    Session& session = *session_;
    askPeople();
    if (!session.addonsListed) {
        if (!data_.addons.loaded()) {
            // The add-on list is waited for; a list that cannot be had at
            // all is told by the page once its refresh fails.
            return;
        }
        session.addonsListed = true;
        const QList<core::AddonEntry> addons = data_.addons.effective();
        QJsonArray described;
        QHash<QString, int> rank;
        for (int index = 0; index < addons.size(); ++index) {
            described.append(QJsonObject{{u"id"_s, addons.at(index).id},
                                         {u"manifest"_s, addons.at(index).manifest}});
            rank.insert(addons.at(index).id, index);
        }
        for (const core::BoardTarget& target : core::searchTargets(described)) {
            Slot slot;
            slot.target = target;
            slot.addonRank = rank.value(target.addonId, static_cast<int>(addons.size()));
            session.catalogs.append(std::move(slot));
        }
        for (int index = 0; index < session.catalogs.size(); ++index) {
            ask(index);
        }
    }
    int pending = 0;
    int answeredWithItems = 0;
    for (const Slot& slot : session.catalogs) {
        pending += slot.phase == Phase::Pending ? 1 : 0;
        answeredWithItems += (slot.phase == Phase::Done && !slot.titles.isEmpty()) ? 1 : 0;
    }
    if (!session.revealed) {
        const core::SearchQueryParts parts = core::parseSearchQuery(session.query);
        const core::RevealDecision decision =
            core::decideReveal(pending, static_cast<int>(session.catalogs.size()),
                               answeredWithItems, session.askedAt.elapsed());
        // Whether the words are a person's name decides which people show, so
        // the answer is waited for like a catalog, up to the deadline.
        const bool waitingForPeople = session.peopleAsked && !session.peopleDone &&
                                      session.askedAt.elapsed() < core::kSearchRevealDeadlineMs;
        const bool waitingForCredits =
            session.creditsPending && session.askedAt.elapsed() < core::kSearchCreditsDeadlineMs;
        if (decision == core::RevealDecision::Reveal && !waitingForPeople && !waitingForCredits) {
            session.board.reveal(
                collect(false), parts,
                session.named ? core::SearchQueryMeaning::Person : core::SearchQueryMeaning::Title);
            session.personAdmitted = session.named;
            session.revealed = true;
            QStringList shownNames;
            if (session.board.topMatch().has_value()) {
                shownNames.append(session.board.topMatch()->value(u"name"_s).toString());
            }
            for (const core::SearchTitle& title : session.board.titles()) {
                shownNames.append(title.value(u"name"_s).toString());
            }
            session.bestTier =
                core::bestTitleTier(shownNames, session.query, QDate::currentDate().year());
            const QList<core::SearchTitle> saved = libraryMatches(session.query);
            session.libraryIdentities = identitiesOf(saved);
            // The top match is shown once: its card says "In library", so the row leaves it out.
            const std::optional<core::SearchTitle>& top = session.board.topMatch();
            QList<core::SearchTitle> kept;
            for (const core::SearchTitle& title : saved) {
                if (!top.has_value() || core::metaKey(title) != core::metaKey(*top)) {
                    kept.append(title);
                }
            }
            session.library = kept;
            shown_.reset();
            if (pending == 0) {
                revealCheck_.stop();
            }
            rebuildView();
        }
        return;
    }
    bool changed = false;
    // Known to be a person only after the reveal: their work the reveal left
    // out is offered again, and lands after the last card.
    if (session.named && !session.personAdmitted) {
        session.personAdmitted = true;
        if (session.board.admitPersonWork()) {
            for (const core::SearchAnswer& answer : collect(false)) {
                changed = !session.board.absorb(answer).isEmpty() || changed;
            }
        }
    }
    for (const core::SearchAnswer& answer : collect(true)) {
        changed = !session.board.absorb(answer).isEmpty() || changed;
    }
    if (pending == 0) {
        revealCheck_.stop();
        changed = true;
    }
    if (changed) {
        rebuildView();
    }
}

QList<core::SearchTitle> SearchModel::ofKind(const QList<core::SearchTitle>& titles) const {
    const QString kind = kindOf(filter_);
    if (kind.isEmpty()) {
        return titles;
    }
    QList<core::SearchTitle> kept;
    for (const core::SearchTitle& title : titles) {
        if (title.value(u"type"_s).toString() == kind) {
            kept.append(title);
        }
    }
    return kept;
}

void SearchModel::rebuildView() {
    statusText_.clear();
    statusSpinner_ = false;
    statusFailed_ = false;
    noAddons_ = false;
    addonsUnreachable_ = false;
    nothingFound_ = false;
    filteredEmpty_ = false;
    cachedResults_.clear();
    cachedLibrary_.clear();
    cachedTop_.clear();
    cachedPeople_.clear();
    suggestions_.clear();
    if (!session_) {
        emit viewChanged();
        return;
    }
    const Session& session = *session_;
    const Session* const shown = session.revealed ? &session : shown_.get();
    QList<core::SearchTitle> libraryShown;
    QList<core::SearchTitle> results;
    if (shown != nullptr) {
        libraryShown = ofKind(shown->library);
        for (const core::SearchTitle& title : ofKind(shown->board.titles())) {
            const QStringList identities = core::titleIdentities(title);
            const bool saved = std::ranges::any_of(identities, [shown](const QString& id) {
                return shown->libraryIdentities.contains(id);
            });
            if (!saved) {
                results.append(title);
            }
        }
        // People are not films or series, so a kind chip leaves them out.
        if (filter_ == All && shown->peopleDone) {
            for (const core::PersonSummary& person :
                 core::choosePeopleRow(shown->people, shown->query, shown->bestTier)) {
                cachedPeople_.append(QVariantMap{{u"tmdbId"_s, person.tmdbId},
                                                 {u"name"_s, person.name},
                                                 {u"photo"_s, person.photo.value_or(QString())},
                                                 {u"line"_s, core::personRowLine(person)},
                                                 {u"knownFor"_s, core::knownForLabel(person.knownFor)}});
            }
        }
        cachedLibrary_ = toList(libraryShown);
        cachedResults_ = toList(results);
        if (shown->board.topMatch().has_value()) {
            cachedTop_ = toMap(*shown->board.topMatch());
        }
    }
    int pending = 0;
    int answeredWithItems = 0;
    QStringList failedNames;
    for (const Slot& slot : session.catalogs) {
        pending += slot.phase == Phase::Pending ? 1 : 0;
        answeredWithItems += (slot.phase == Phase::Done && !slot.titles.isEmpty()) ? 1 : 0;
        if (slot.phase == Phase::Failed) {
            failedNames.append(slot.target.addonName);
        }
    }
    const int total = static_cast<int>(session.catalogs.size());
    noAddons_ = session.addonsListed && total == 0;
    if (!session.revealed) {
        statusText_ = tr("Searching…");
        statusSpinner_ = true;
    } else {
        const bool settledEmpty = pending == 0 && libraryShown.isEmpty() && results.isEmpty();
        const bool noTop = !session.board.topMatch().has_value();
        filteredEmpty_ = settledEmpty && noTop && filter_ != All && answeredWithItems > 0;
        nothingFound_ = settledEmpty && noTop && filter_ == All && total > 0 &&
                        failedNames.size() < total && cachedPeople_.isEmpty();
        const bool everyOneFailed = pending == 0 && total > 0 && failedNames.size() >= total;
        addonsUnreachable_ = everyOneFailed && settledEmpty && noTop;
        if (addonsUnreachable_) {
            // The page shows its own message with a retry button.
        } else if (pending > 0) {
            statusText_ = core::searchStillAskingNote(pending);
            statusSpinner_ = true;
        } else {
            const QString note = core::searchFailureNote(failedNames, total);
            statusText_ = note;
            statusFailed_ = !note.isEmpty();
        }
        // Past searches holding what is typed, then the names found for it.
        QStringList found;
        if (session.board.topMatch().has_value()) {
            found.append(session.board.topMatch()->value(u"name"_s).toString());
        }
        for (const core::SearchTitle& title : session.board.titles()) {
            if (found.size() >= core::kSearchSuggestionLimit * 2) {
                break;
            }
            found.append(title.value(u"name"_s).toString());
        }
        QStringList history;
        for (const auto& [term, at] : readRecent()) {
            history.append(term);
        }
        suggestions_ = core::searchSuggestions(history, text_, found);
    }
    emit viewChanged();
}

void SearchModel::askMagnet(const QString& infoHash, const QString& name) {
    core::HaloClient* const client = data_.client();
    magnetHash_ = infoHash;
    magnetName_ = name;
    magnetRequest_.reset();
    magnetPoll_.stop();
    const quint64 generation = ++magnetGeneration_;
    if (client == nullptr) {
        magnetPhase_ = core::MagnetPhase::Failed;
        renderMagnet();
        return;
    }
    magnetPhase_ = core::MagnetPhase::Checking;
    renderMagnet();
    magnetCall_ =
        client->addMagnet(infoHash, name, [this, generation](core::Result<QJsonObject> answer) {
            answerMagnet(std::move(answer), generation);
        });
}

void SearchModel::answerMagnet(core::Result<QJsonObject> answer, quint64 generation) {
    if (generation != magnetGeneration_) {
        return;
    }
    if (!answer.has_value()) {
        magnetPhase_ = core::MagnetPhase::Failed;
        magnetPoll_.stop();
        renderMagnet();
        return;
    }
    const core::Result<core::MagnetRequest> read =
        core::readMagnet(*answer, data_.session().serverUrl());
    if (!read.has_value()) {
        magnetPhase_ = core::MagnetPhase::Failed;
        magnetPoll_.stop();
        renderMagnet();
        return;
    }
    magnetRequest_ = *read;
    magnetPhase_ = core::MagnetPhase::Answered;
    // A torrent still being fetched is asked about again until it is ready.
    if (read->state == core::MagnetState::Downloading) {
        magnetPoll_.start();
    } else {
        magnetPoll_.stop();
    }
    renderMagnet();
}

void SearchModel::pollMagnet() {
    core::HaloClient* const client = data_.client();
    if (client == nullptr || !magnetRequest_.has_value()) {
        magnetPoll_.stop();
        return;
    }
    const quint64 generation = magnetGeneration_;
    magnetCall_ =
        client->getMagnet(magnetRequest_->id, [this, generation](core::Result<QJsonObject> answer) {
            answerMagnet(std::move(answer), generation);
        });
}

void SearchModel::renderMagnet() {
    core::MagnetCardInput input;
    input.phase = magnetPhase_;
    input.linkName = magnetName_;
    input.request = magnetRequest_;
    input.cachedOnly = data_.capabilities.capabilities().magnetsCachedOnly;
    input.formatSize = [](std::optional<qint64> bytes) {
        if (!bytes.has_value()) {
            return QString();
        }
        const double gib = static_cast<double>(*bytes) / (1024.0 * 1024.0 * 1024.0);
        return QString::number(gib, 'f', gib >= 10 ? 1 : 2) + u" GB"_s;
    };
    const core::MagnetCard card = core::buildMagnetCard(input);
    magnetCard_ = card;
    const QString details = QStringList{card.mono, card.plain, card.tail}.join(u"  \u00B7  "_s);
    pasted_ = {{u"kind"_s, u"magnet"_s},
               {u"tone"_s, core::magnetToneName(card.tone)},
               {u"title"_s, card.title},
               {u"message"_s, card.secondary.isEmpty() ? details : card.secondary},
               {u"details"_s, card.secondary.isEmpty() ? QString() : details},
               {u"progress"_s, card.progress.value_or(-1.0)},
               {u"action"_s, core::magnetActionName(card.action)},
               {u"actionLabel"_s, card.actionLabel},
               {u"poster"_s,
                card.identity.has_value() ? card.identity->poster.value_or(QString()) : QString()}};
    emit pastedChanged();
}

void SearchModel::forgetMagnet() {
    // Its answer, if one is still coming, is dropped by the generation.
    ++magnetGeneration_;
    magnetPoll_.stop();
    if (magnetCall_) {
        magnetCall_->cancel();
        magnetCall_.reset();
    }
    magnetHash_.clear();
    magnetName_.clear();
    magnetRequest_.reset();
    magnetCard_.reset();
    magnetPhase_ = core::MagnetPhase::Unavailable;
}

void SearchModel::classifyPasted(const QString& trimmed) {
    const core::SearchInput input = core::classifySearchInput(trimmed);
    // Whatever replaced a magnet in the box, it stops being asked about: its
    // polls would otherwise put its card back over the new text.
    if (input.kind != core::SearchInput::Kind::Magnet) {
        forgetMagnet();
    }
    QVariantMap card;
    switch (input.kind) {
    case core::SearchInput::Kind::Text:
        break;
    case core::SearchInput::Kind::Unsupported:
        card = {{u"kind"_s, u"unsupported"_s},
                {u"tone"_s, u"warn"_s},
                {u"title"_s, tr("This link can't be opened")},
                {u"message"_s, input.reason}};
        break;
    case core::SearchInput::Kind::ImdbTitle:
        card = {{u"kind"_s, u"imdbTitle"_s},
                {u"tone"_s, u"accent"_s},
                {u"title"_s, input.imdbId},
                {u"message"_s, tr("Press Enter to open this title.")},
                {u"imdbId"_s, input.imdbId}};
        break;
    case core::SearchInput::Kind::WebLink:
        card = {{u"kind"_s, u"webLink"_s},
                {u"tone"_s, u"accent"_s},
                {u"title"_s, input.displayName},
                {u"message"_s, tr("Plays straight from this address. Not added to your history.")},
                {u"url"_s, input.url},
                {u"host"_s, input.host}};
        break;
    case core::SearchInput::Kind::Magnet:
        if (!data_.capabilities.capabilities().magnets) {
            magnetHash_.clear();
            magnetPhase_ = core::MagnetPhase::Unavailable;
            magnetRequest_.reset();
            magnetPoll_.stop();
            renderMagnet();
            card = pasted_;
            break;
        }
        // The same magnet is not asked about again as the box changes around it.
        if (input.infoHash != magnetHash_) {
            askMagnet(input.infoHash, input.displayName);
        }
        card = pasted_;
        break;
    case core::SearchInput::Kind::ImdbPerson:
    case core::SearchInput::Kind::TvdbNumeric:
    case core::SearchInput::Kind::TvdbSlug:
        card = {{u"kind"_s, u"unsupported"_s},
                {u"tone"_s, u"mute"_s},
                {u"title"_s, tr("This link can't be looked up")},
                {u"message"_s,
                 input.kind == core::SearchInput::Kind::TvdbSlug
                     ? tr("This TVDB link has no number in it. Paste the IMDb link instead.")
                     : tr("This build can't look up this kind of link yet.")}};
        break;
    }
    if (card != pasted_) {
        pasted_ = card;
        emit pastedChanged();
    }
}

}  // namespace halo::app

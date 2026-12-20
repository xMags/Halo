#include "models/PersonModel.h"

#include "browse/DetailFacts.h"
#include "people/PeopleReaders.h"

#include <QJsonObject>

namespace halo::app {

namespace {

using Qt::Literals::StringLiterals::operator""_s;

struct FilterChip {
    core::FilmographyFilter filter;
    QString key;
    QString label;
};

const QList<FilterChip>& chips() {
    static const QList<FilterChip> all{
        {core::FilmographyFilter::All, u"all"_s, QObject::tr("All")},
        {core::FilmographyFilter::Acting, u"acting"_s, QObject::tr("Acting")},
        {core::FilmographyFilter::Directing, u"directing"_s, QObject::tr("Directing")},
        {core::FilmographyFilter::Writing, u"writing"_s, QObject::tr("Writing")}};
    return all;
}

}  // namespace

PersonModel::PersonModel(AppData& data, QObject* parent) : QObject(parent), data_(data) {}

quint64 PersonModel::begin() {
    ++generation_;
    if (call_) {
        call_->cancel();
        call_.reset();
    }
    name_.clear();
    photo_.clear();
    department_.clear();
    biography_.clear();
    credits_.clear();
    partial_ = false;
    filterKey_ = u"all"_s;
    error_.clear();
    loading_ = true;
    return generation_;
}

void PersonModel::fail(const QString& message) {
    loading_ = false;
    error_ = message;
    rebuild();
}

void PersonModel::open(qint64 tmdbId) {
    const quint64 generation = begin();
    rebuild();
    fetch(tmdbId, generation);
}

void PersonModel::openByName(const QString& name, const QString& photo) {
    const quint64 generation = begin();
    const QString wanted = name.trimmed();
    // Shown while the name is looked up, so the page is not blank.
    name_ = wanted;
    photo_ = photo;
    rebuild();
    core::Backend* const client = data_.backend();
    if (client == nullptr) {
        fail(tr("Sign in to see this person."));
        return;
    }
    if (wanted.size() < 2) {
        loading_ = false;
        emit nobodyByName(core::personSearchUrl(wanted));
        return;
    }
    call_ = client->searchPeople(wanted, [this, generation, wanted](core::Result<QJsonObject> answer) {
        if (generation != generation_) {
            return;
        }
        call_.reset();
        if (!answer.has_value()) {
            fail(answer.error().message);
            return;
        }
        const std::optional<core::PersonSummary> person =
            core::exactNamePerson(core::readPeopleSearch(*answer).people, wanted);
        if (!person.has_value()) {
            loading_ = false;
            emit changed();
            emit nobodyByName(core::personSearchUrl(wanted));
            return;
        }
        fetch(person->tmdbId, generation);
    });
}

void PersonModel::fetch(qint64 tmdbId, quint64 generation) {
    core::Backend* const client = data_.backend();
    if (client == nullptr || tmdbId <= 0) {
        fail(tr("Sign in to see this person."));
        return;
    }
    call_ = client->getPerson(tmdbId, [this, generation](core::Result<QJsonObject> answer) {
        if (generation != generation_) {
            return;
        }
        loading_ = false;
        const std::optional<core::PersonDetail> person =
            answer.has_value() ? core::readPerson(*answer) : std::nullopt;
        if (!person.has_value()) {
            error_ = answer.has_value() ? tr("The server does not know this person.")
                                        : answer.error().message;
            rebuild();
            return;
        }
        name_ = person->name;
        photo_ = person->photo.value_or(QString());
        department_ = person->knownFor;
        biography_ = person->biography.value_or(QString());
        partial_ = person->partial;
        credits_ = person->credits;
        rebuild();
    });
}

void PersonModel::setFilter(const QString& key) {
    filterKey_ = key;
    rebuild();
}

void PersonModel::rebuild() {
    filters_.clear();
    const QList<core::FilmographyFilter> available = core::filmographyFilters(credits_);
    core::FilmographyFilter active = core::FilmographyFilter::All;
    for (const FilterChip& chip : chips()) {
        if (!available.contains(chip.filter)) {
            continue;
        }
        filters_.append(QVariantMap{{u"key"_s, chip.key}, {u"label"_s, chip.label}});
        if (chip.key == filterKey_) {
            active = chip.filter;
        }
    }
    creditRows_.clear();
    for (const core::PersonCredit& credit : core::filmography(credits_, active)) {
        creditRows_.append(QVariantMap{{u"type"_s, credit.type},
                                       {u"id"_s, credit.imdbId},
                                       {u"name"_s, credit.name},
                                       {u"poster"_s, credit.poster.value_or(QString())},
                                       {u"line"_s, core::creditLine(credit)}});
    }
    emit changed();
}

}  // namespace halo::app

#include "models/PersonModel.h"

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

void PersonModel::open(qint64 tmdbId) {
    core::HaloClient* const client = data_.client();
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
    rebuild();
    if (client == nullptr || tmdbId <= 0) {
        loading_ = false;
        error_ = tr("Sign in to see this person.");
        emit changed();
        return;
    }
    const quint64 generation = generation_;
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

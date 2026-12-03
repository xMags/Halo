#include "models/PersonModel.h"

#include <QJsonArray>
#include <QJsonObject>

namespace halo::app {

namespace {

using Qt::Literals::StringLiterals::operator""_s;

const QString kTmdbImages = u"https://image.tmdb.org/t/p/"_s;

/// Images only from TMDB's own host; anything else is left out.
QString imageOf(const QJsonValue& value) {
    const QString url = value.toString();
    return url.startsWith(kTmdbImages) ? url : QString();
}

std::optional<QString> optionalText(const QJsonValue& value) {
    const QString text = value.toString();
    return text.isEmpty() ? std::nullopt : std::optional(text);
}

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
        const QJsonObject person =
            answer.has_value() ? answer->value(u"person"_s).toObject() : QJsonObject();
        if (!answer.has_value() || person.value(u"name"_s).toString().isEmpty()) {
            error_ = answer.has_value() ? tr("The server does not know this person.")
                                        : answer.error().message;
            rebuild();
            return;
        }
        name_ = person.value(u"name"_s).toString();
        photo_ = imageOf(person.value(u"photo"_s));
        department_ = person.value(u"knownFor"_s).toString();
        biography_ = person.value(u"biography"_s).toString();
        partial_ = answer->value(u"partial"_s).toBool();
        QSet<QString> seen;
        for (const QJsonValue& value : answer->value(u"credits"_s).toArray()) {
            const QJsonObject row = value.toObject();
            core::PersonCredit credit;
            credit.type = row.value(u"type"_s).toString();
            credit.imdbId = row.value(u"imdbId"_s).toString();
            credit.name = row.value(u"name"_s).toString();
            if ((credit.type != u"movie"_s && credit.type != u"series"_s) ||
                credit.imdbId.isEmpty() || credit.name.isEmpty() ||
                seen.contains(credit.type + u':' + credit.imdbId)) {
                continue;
            }
            seen.insert(credit.type + u':' + credit.imdbId);
            credit.year = optionalText(row.value(u"year"_s));
            const QString poster = imageOf(row.value(u"poster"_s));
            credit.poster = poster.isEmpty() ? std::nullopt : std::optional(poster);
            for (const QJsonValue& role : row.value(u"roles"_s).toArray()) {
                credit.roles.append(role.toString());
            }
            credit.popularity = row.value(u"popularity"_s).toDouble();
            credits_.append(credit);
        }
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

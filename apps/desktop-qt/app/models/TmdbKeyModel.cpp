#include "models/TmdbKeyModel.h"

#include <QPointer>
#include <QUrl>

namespace halo::app {

namespace {

using Qt::Literals::StringLiterals::operator""_s;

}  // namespace

TmdbKeyModel::TmdbKeyModel(core::device::TmdbKeyStore& store, core::UrlOpener& opener,
                           QObject* parent)
    : QObject(parent), store_(store), opener_(opener) {
    connect(&store_, &core::device::TmdbKeyStore::changed, this, &TmdbKeyModel::changed);
}

QString TmdbKeyModel::status() const {
    switch (store_.status()) {
    case core::device::TmdbKeyStore::Status::Loading:
        return u"loading"_s;
    case core::device::TmdbKeyStore::Status::None:
        return u"none"_s;
    case core::device::TmdbKeyStore::Status::Working:
        return u"working"_s;
    case core::device::TmdbKeyStore::Status::Refused:
        return u"refused"_s;
    }
    return u"none"_s;
}

QString TmdbKeyModel::message() const {
    if (!message_.isEmpty()) {
        return message_;
    }
    if (store_.status() == core::device::TmdbKeyStore::Status::Refused) {
        return tr("TMDB no longer accepts the saved key. Paste a new one to turn people search back on.");
    }
    return {};
}

bool TmdbKeyModel::messageIsError() const {
    return message_.isEmpty() ? store_.status() == core::device::TmdbKeyStore::Status::Refused
                              : messageIsError_;
}

void TmdbKeyModel::save(const QString& pasted) {
    if (busy_ || pasted.trimmed().isEmpty()) {
        return;
    }
    busy_ = true;
    message_.clear();
    emit changed();
    QPointer<TmdbKeyModel> self(this);
    store_.save(pasted, [self](core::device::TmdbKeyStore::SaveResult result) {
        if (self == nullptr) {
            return;
        }
        self->busy_ = false;
        self->messageIsError_ = result != core::device::TmdbKeyStore::SaveResult::Saved;
        switch (result) {
        case core::device::TmdbKeyStore::SaveResult::Saved:
            self->message_ = tr("Key works. People search and IMDb and TVDB links are on.");
            break;
        case core::device::TmdbKeyStore::SaveResult::NotAKey:
            self->message_ = tr("That isn’t a TMDB API key or read access token. Copy one from your TMDB account’s API page.");
            break;
        case core::device::TmdbKeyStore::SaveResult::Refused:
            self->message_ = tr("TMDB refused this key. Check it and try again.");
            break;
        case core::device::TmdbKeyStore::SaveResult::Unreachable:
            self->message_ = tr("Couldn’t reach TMDB to check the key. Try again when you’re online.");
            break;
        case core::device::TmdbKeyStore::SaveResult::NotStored:
            self->message_ = tr("TMDB accepted the key, but Halo couldn’t save it on this PC.");
            break;
        }
        emit self->changed();
    });
}

void TmdbKeyModel::remove() {
    message_.clear();
    emit changed();
    QPointer<TmdbKeyModel> self(this);
    store_.remove([self](core::Result<std::monostate> removed) {
        if (self == nullptr || removed) {
            return;
        }
        self->message_ = tr("Halo couldn’t remove the key from this PC.");
        self->messageIsError_ = true;
        emit self->changed();
    });
}

void TmdbKeyModel::openKeyPage() {
    static_cast<void>(opener_.open(QUrl(u"https://www.themoviedb.org/settings/api"_s)));
}

void TmdbKeyModel::clearMessage() {
    if (message_.isEmpty()) {
        return;
    }
    message_.clear();
    emit changed();
}

}  // namespace halo::app

#include "auth/AccountPicture.h"

#include <QBuffer>
#include <QCryptographicHash>
#include <QDir>
#include <QFileInfo>
#include <QImageReader>
#include <QSaveFile>

#include <utility>

namespace halo::app {

namespace {

using Qt::Literals::StringLiterals::operator""_s;

/// Formats a kept picture may have, as `QImageReader` names them.
const QStringList& keptFormats() {
    static const QStringList formats{u"png"_s, u"jpeg"_s, u"jpg"_s, u"webp"_s, u"gif"_s, u"bmp"_s};
    return formats;
}

}  // namespace

AccountPicture::AccountPicture(AppSession& session, QString directory, QObject* parent)
    : QObject(parent), session_(session), directory_(std::move(directory)) {
    connect(&session_, &AppSession::accountChanged, this, &AccountPicture::onAccountChanged);
    onAccountChanged();
}

QString AccountPicture::pictureFormat(const QByteArray& bytes) {
    if (bytes.isEmpty() || bytes.size() > kMaximumBytes) {
        return {};
    }
    QBuffer buffer;
    buffer.setData(bytes);
    if (!buffer.open(QIODevice::ReadOnly)) {
        return {};
    }
    QImageReader reader(&buffer);
    const QString format = QString::fromLatin1(reader.format()).toLower();
    const QSize size = reader.size();
    if (!keptFormats().contains(format) || !size.isValid() || size.isEmpty() ||
        size.width() > kMaximumSide || size.height() > kMaximumSide) {
        return {};
    }
    // Read it whole: a header that parses is not yet a picture that decodes.
    if (reader.read().isNull()) {
        return {};
    }
    return format == u"jpeg"_s ? u"jpg"_s : format;
}

QString AccountPicture::baseNameFor(const QString& accountId, const QString& version) const {
    // Both come from the server: hashed, so neither can name a path.
    const QByteArray key = (accountId + u'\n' + version).toUtf8();
    return QString::fromLatin1(
        QCryptographicHash::hash(key, QCryptographicHash::Sha256).toHex().left(32));
}

QString AccountPicture::findKept(const QString& baseName) const {
    for (const QString& format : keptFormats()) {
        const QString path = directory_ + u'/' + baseName + u'.' + format;
        if (QFileInfo::exists(path)) {
            return path;
        }
    }
    return {};
}

void AccountPicture::onAccountChanged() {
    ++generation_;
    const std::optional<core::Me>& me = session_.me();
    if (!me.has_value() || !me->avatarVersion.has_value() || me->avatarVersion->isEmpty()) {
        wanted_.clear();
        show({});
        return;
    }
    const QString baseName = baseNameFor(me->id, *me->avatarVersion);
    if (baseName == wanted_) {
        return;
    }
    wanted_ = baseName;
    if (const QString kept = findKept(baseName); !kept.isEmpty()) {
        show(kept);
        return;
    }
    // The last picture stays up until the new one is in.
    core::HaloClient* const client = session_.manager().client();
    if (client == nullptr) {
        return;
    }
    const quint64 generation = generation_;
    static_cast<void>(client->getAvatar(
        [this, generation, baseName](core::Result<std::optional<QByteArray>> answer) {
            if (generation != generation_) {
                return;
            }
            if (!answer) {
                // Asked again when the account is next read.
                wanted_.clear();
                return;
            }
            if (!answer->has_value()) {
                show({});
                return;
            }
            keep(**answer, baseName);
        }));
}

void AccountPicture::keep(const QByteArray& bytes, const QString& baseName) {
    const QString format = pictureFormat(bytes);
    if (format.isEmpty()) {
        show({});
        return;
    }
    if (!QDir().mkpath(directory_)) {
        return;
    }
    const QString path = directory_ + u'/' + baseName + u'.' + format;
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size() || !file.commit()) {
        return;
    }
    show(path);
    forgetOthers(path);
}

void AccountPicture::show(const QString& path) {
    const QUrl next = path.isEmpty() ? QUrl() : QUrl::fromLocalFile(path);
    if (next == url_) {
        return;
    }
    url_ = next;
    emit changed();
}

void AccountPicture::forgetOthers(const QString& path) const {
    const QDir dir(directory_);
    const QString keptName = QFileInfo(path).fileName();
    for (const QString& name : dir.entryList(QDir::Files)) {
        if (name != keptName) {
            QFile::remove(dir.filePath(name));
        }
    }
}

}  // namespace halo::app

#include "models/PlayerChapters.h"

#include <QVariantMap>

#include <algorithm>

namespace halo::app {

namespace {

using Qt::Literals::StringLiterals::operator""_s;

/// The most chapters read from one file: a file that claims thousands is
/// broken, and the seek bar has no room for them.
constexpr int kMaxChapters = 500;

}  // namespace

PlayerChapters::PlayerChapters(mpv::MpvPlayer& player, QObject* parent)
    : QObject(parent), player_(player) {
    connect(&player_, &mpv::MpvPlayer::chaptersChanged, this, &PlayerChapters::reload);
    // Chapters past the end are dropped once the length is known.
    connect(&player_, &mpv::MpvPlayer::durationChanged, this, &PlayerChapters::reload);
    connect(&player_, &mpv::MpvPlayer::fileEnded, this, &PlayerChapters::reload);
}

void PlayerChapters::reload() {
    QList<core::Chapter> read;
    const int count = std::min(player_.propertyString("chapter-list/count").toInt(), kMaxChapters);
    for (int index = 0; index < count; ++index) {
        const QByteArray base = "chapter-list/" + QByteArray::number(index) + "/";
        bool ok = false;
        const double start = player_.propertyString(base + "time").toDouble(&ok);
        if (!ok) {
            continue;
        }
        read.append({start, player_.propertyString(base + "title")});
    }
    QList<core::Chapter> usable = core::usableChapters(std::move(read), player_.duration());
    if (usable == list_) {
        return;
    }
    list_ = std::move(usable);
    chapters_.clear();
    for (const core::Chapter& chapter : list_) {
        chapters_.append(QVariantMap{{u"start"_s, chapter.start}, {u"title"_s, chapter.title}});
    }
    emit changed();
}

int PlayerChapters::indexAt(double seconds) const {
    return static_cast<int>(core::chapterAt(list_, seconds));
}

QString PlayerChapters::titleAt(double seconds) const {
    const int index = indexAt(seconds);
    return index < 0 ? QString() : list_.at(index).title;
}

}  // namespace halo::app

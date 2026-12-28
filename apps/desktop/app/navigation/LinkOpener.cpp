#include "navigation/LinkOpener.h"

#include "auth/AppSession.h"
#include "models/AppData.h"
#include "models/SheetSubject.h"
#include "models/SourcesModel.h"
#include "navigation/Navigator.h"

#include <QLoggingCategory>

#include <utility>

namespace halo::app {

namespace {

Q_LOGGING_CATEGORY(lcLinks, "halo.links")

using Qt::Literals::StringLiterals::operator""_s;

}  // namespace

LinkOpener::LinkOpener(AppSession& session, AppData& data, Navigator& navigator,
                       SourcesModel& sources, Player player, QObject* parent)
    : QObject(parent),
      session_(session),
      data_(data),
      navigator_(navigator),
      sources_(sources),
      player_(std::move(player)) {
    // Queued: the account's data and the pages come up on the same signal.
    connect(&session_, &AppSession::showAppChanged, this, &LinkOpener::follow,
            Qt::QueuedConnection);
    connect(&sources_, &SourcesModel::changed, this, &LinkOpener::playWhenListed);
    connect(&navigator_, &Navigator::sheetChanged, this, [this] {
        if (!navigator_.sheetOpen()) {
            listing_.reset();
        }
    });
}

void LinkOpener::open(const QString& text) {
    std::optional<core::HaloLink> link = core::readHaloLink(text);
    if (!link) {
        qCWarning(lcLinks) << "Ignored a link Halo does not know";
        return;
    }
    waiting_ = std::move(link);
    follow();
}

void LinkOpener::follow() {
    if (!waiting_ || !session_.showApp()) {
        return;
    }
    const core::HaloLink link = *std::exchange(waiting_, std::nullopt);
    ++generation_;
    showTitle(link);
    if (link.action == core::HaloLink::Action::Play) {
        showSources(link);
    }
}

void LinkOpener::showTitle(const core::HaloLink& link) {
    player_.stop();
    if (navigator_.screen().value(u"name"_s) == u"player"_s) {
        navigator_.pop();
    }
    navigator_.closeSheet();
    if (!shows(link)) {
        navigator_.push({{u"name"_s, u"detail"_s}, {u"type"_s, link.type}, {u"id"_s, link.metaId}});
    }
}

void LinkOpener::showSources(const core::HaloLink& link) {
    const auto answered = [this, link,
                           generation = generation_](const core::Result<QJsonObject>& meta) {
        // Without its facts the title page says what went wrong. A viewer who
        // moved on meanwhile is left where they are.
        if (!meta || generation != generation_ || !shows(link)) {
            return;
        }
        const QVariantMap subject = completeSheetSubject(
            {{u"type"_s, link.type},
             {u"videoId"_s, link.videoId},
             {u"itemId"_s, core::LibraryRepository::itemId(link.type, link.metaId)},
             {u"metaId"_s, link.metaId}},
            *meta);
        // The sheet asks for the sources as it opens.
        navigator_.openSheet(subject);
        listing_ = link;
        playWhenListed();
    };
    data_.metas.get(link.type, link.metaId, answered);
}

void LinkOpener::playWhenListed() {
    if (!listing_ || sources_.loading() ||
        sources_.subject().value(u"videoId"_s) != listing_->videoId) {
        return;
    }
    const core::HaloLink link = *std::exchange(listing_, std::nullopt);
    for (const QVariant& entry : sources_.entries()) {
        const QVariantMap source = entry.toMap();
        if (!core::servesFile(source.value(u"url"_s).toString(), link.fileId)) {
            continue;
        }
        player_.start(sources_.subject(), source);
        navigator_.closeSheet();
        navigator_.push({{u"name"_s, u"player"_s}});
        return;
    }
}

bool LinkOpener::shows(const core::HaloLink& link) const {
    const QVariantMap screen = navigator_.screen();
    return screen.value(u"name"_s) == u"detail"_s && screen.value(u"type"_s) == link.type &&
           screen.value(u"id"_s) == link.metaId;
}

}  // namespace halo::app

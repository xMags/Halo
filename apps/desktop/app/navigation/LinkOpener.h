#pragma once

#include "links/HaloLink.h"

#include <QObject>
#include <QVariantMap>

#include <functional>
#include <optional>

namespace halo::app {

class AppData;
class AppSession;
class Navigator;
class SourcesModel;

/// Follows the `halo:` links other apps start Halo with. A link that arrives
/// before anyone is signed in waits until the app is there. It opens the
/// title page; a link to play also opens the video's sources, and plays the
/// file it names as soon as that is listed. When it is not, or the viewer
/// closes the sources first, nothing plays by itself. GUI thread only.
class LinkOpener : public QObject {
    Q_OBJECT

public:
    /// The player, as far as a link needs it.
    struct Player {
        /// Plays `source` (an entry of `SourcesModel::entries`) for `subject`.
        std::function<void(const QVariantMap& subject, const QVariantMap& source)> start;
        /// Stops what is playing, if anything is.
        std::function<void()> stop;
    };

    /// Everything given outlives this object.
    LinkOpener(AppSession& session, AppData& data, Navigator& navigator, SourcesModel& sources,
               Player player, QObject* parent = nullptr);

    /// Follows `text`; anything that is not a link of ours is ignored. The
    /// latest link replaces one still under way.
    void open(const QString& text);

private:
    void follow();
    void showTitle(const core::HaloLink& link);
    /// Reads the title's facts, then opens the sources of the link's video.
    void showSources(const core::HaloLink& link);
    void playWhenListed();
    [[nodiscard]] bool shows(const core::HaloLink& link) const;

    AppSession& session_;
    AppData& data_;
    Navigator& navigator_;
    SourcesModel& sources_;
    Player player_;
    /// Arrived, and not followed yet.
    std::optional<core::HaloLink> waiting_;
    /// Followed as far as the sources, which are still coming in.
    std::optional<core::HaloLink> listing_;
    /// Tells an answer for an earlier link from one for the latest.
    quint64 generation_ = 0;
};

}  // namespace halo::app

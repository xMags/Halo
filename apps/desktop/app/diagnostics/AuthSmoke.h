#pragma once

#include <QElapsedTimer>
#include <QObject>
#include <QString>
#include <QTimer>
#include <QVariantMap>

namespace halo::mpv {
class MpvPlayer;
}

namespace halo::app {
class AppSession;
class SignInController;
class HomeModel;
class DetailModel;
class SourcesModel;
class AppData;
class CatalogPager;
class PlaybackSession;
class DownloadsModel;
class LibraryModel;
class HistoryModel;
class SearchModel;
class SettingsModel;
class PlayerTracks;
class AppVolume;
class ScrubPreview;
class Navigator;
}  // namespace halo::app

class QQuickItem;
class QQuickWindow;

namespace halo::diagnostics {

/// A scripted check of signing in, run inside the real app against a server
/// (the fixture server, `admin` / `fixture-pass`), one phase per launch so
/// that "still signed in after a restart" is a real restart:
///
///   signin    signs in through the sign-in controller and waits for the app
///   restore   expects the saved session to bring the app up by itself
///   signout   signs out and expects to be signed out
///   browse    signed in already: Home has its rows, a title page loads, its
///             sources list is not empty
///   play      signed in already: plays the best source of a film, checks that
///             it advances, and that the stopped position reached the server
///   download  saves the best source of a film, waits for it, plays the saved
///             file and deletes it again
///   next      plays an episode to its end and expects the next one to start
///   marks     marks an episode watched and unwatched on its title page
///   volume    plays, sets the volume to 40 and reads it back from the Windows
///             mixer session (Windows only), then restores it
///   paging    opens a Home row as a grid and pages it to the end
///   playerror plays a file that cannot be opened and checks the player says why
///   playstatus asks about a small video link and checks it is held back as a status clip
///   notready  plays a film whose source is a status clip (the fixture's media
///             under 8 MiB), clicks Try again and Choose another source with
///             the pointer, and checks a menu left open is gone next time
///   limits    on a server with one play and one screen: another screen takes
///             over, Watch here instead goes on from the same place, and the
///             episode's end says the next one cannot play
///   scrub     plays, asks the hover preview for a frame and checks a picture
///             arrives from the second mpv instance
///   addons    removes an add-on installed for everyone and installs it again
///   settings  turns a synced setting off, reads it back from the server,
///             and puts it back
///   search    searches for a known title, finds it, then pastes a link
///   library   saves a film to the library, finds it, removes it, then
///             plays it to leave history, finds that and forgets it
///   none      expects no saved session after the start-up look for one
///
/// Prints one `SMOKE` line and exits 0 when the phase held, 1 when it did
/// not. The session is kept in the system credential store under the app's
/// own service name, so `signout` also leaves the machine as it found it.
class AuthSmoke : public QObject {
    Q_OBJECT

public:
    /// The `browse` phase also needs the pages' models.
    struct Pages {
        app::HomeModel* home = nullptr;
        app::DetailModel* detail = nullptr;
        app::SourcesModel* sources = nullptr;
        app::CatalogPager* pager = nullptr;
        app::PlaybackSession* playback = nullptr;
        app::AppData* data = nullptr;
        app::DownloadsModel* downloads = nullptr;
        app::LibraryModel* library = nullptr;
        app::HistoryModel* history = nullptr;
        app::SearchModel* search = nullptr;
        app::SettingsModel* settings = nullptr;
        app::PlayerTracks* tracks = nullptr;
        app::AppVolume* volume = nullptr;
        app::ScrubPreview* scrub = nullptr;
        mpv::MpvPlayer* player = nullptr;
        app::Navigator* navigator = nullptr;
        /// The window the pages are in, for pointer clicks.
        QQuickWindow* window = nullptr;
    };

    AuthSmoke(QString phase, app::AppSession& session, app::SignInController& signIn, Pages pages,
              QObject* parent = nullptr);

signals:
    void finished(int exitCode);

private:
    void poll();
    void pollLimits();
    void finish(bool passed, const QString& detail);
    /// The visible item named `objectName` in the window, if one is.
    [[nodiscard]] QQuickItem* visibleItem(const QString& objectName) const;
    /// Presses and releases the pointer over the middle of `item`, through
    /// the window as the system would, so what lies over it takes the click.
    void click(QQuickItem& item);

    QString phase_;
    app::AppSession& session_;
    app::SignInController& signIn_;
    /// What a phase is still waiting for, said when it times out.
    QString waitingFor_;
    Pages pages_;
    int browseStep_ = 0;
    double playedTo_ = 0.0;
    double savedAt_ = 0.0;
    QString savedNote_;
    int firstPage_ = 0;
    QString jobId_;
    int baseline_ = 0;
    bool prefSet_ = false;
    /// `addons`: the add-on for everyone taken off Home and put back.
    QString globalAddonId_;
    /// `addonchange` without an account: its setup was asked for once.
    bool installRequested_ = false;
    bool hideRequested_ = false;
    bool shadowRequested_ = false;
    QTimer ticker_;
    int elapsed_ = 0;
    bool submitted_ = false;
    /// `notready`: the session's changes since a click, and when it came.
    int playbackChanges_ = 0;
    QElapsedTimer sinceClick_;
    QVariantMap chosen_;
};

}  // namespace halo::diagnostics

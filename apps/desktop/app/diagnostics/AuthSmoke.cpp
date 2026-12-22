#include "diagnostics/AuthSmoke.h"

#include "addons/TurnedOffAddons.h"
#include "auth/AppSession.h"
#include "auth/SignInController.h"
#include "models/AppData.h"
#include "device/DeviceMode.h"
#include "models/AppVolume.h"
#include "models/CatalogPager.h"
#include "models/DetailModel.h"
#include "models/DownloadsModel.h"
#include "models/HistoryModel.h"
#include "models/HomeModel.h"
#include "models/LibraryModel.h"
#include "models/PlaybackSession.h"
#include "models/PlayerTracks.h"
#include "models/ScrubPreview.h"
#include "models/SearchModel.h"
#include "models/SettingsModel.h"
#include "models/SourcesModel.h"
#include "navigation/Navigator.h"
#include "process/AudioSession.h"

#ifdef Q_OS_WIN
#include <windows.h>
#endif

#include <QCoreApplication>
#include <QJsonArray>
#include <QMouseEvent>
#include <QQuickItem>
#include <QQuickWindow>
#include <QTextStream>

#include <algorithm>
#include <optional>

namespace halo::diagnostics {

using app::AppSession;
using app::DownloadsModel;
using app::HistoryModel;
using app::LibraryModel;
using app::SearchModel;
using app::SettingsModel;
using app::SignInController;

namespace {

using Qt::Literals::StringLiterals::operator""_s;

constexpr int kTickMilliseconds = 100;
constexpr int kTimeoutMilliseconds = 15000;

}  // namespace

AuthSmoke::AuthSmoke(QString phase, AppSession& session, SignInController& signIn, Pages pages,
                     QObject* parent)
    : QObject(parent), phase_(std::move(phase)), session_(session), signIn_(signIn), pages_(pages) {
    ticker_.setInterval(kTickMilliseconds);
    connect(&ticker_, &QTimer::timeout, this, &AuthSmoke::poll);
    ticker_.start();
}

void AuthSmoke::finish(bool passed, const QString& detail) {
    ticker_.stop();
    QTextStream(stdout) << "SMOKE " << phase_ << (passed ? " passed" : " FAILED") << " " << detail
                        << Qt::endl;
    emit finished(passed ? 0 : 1);
}

QQuickItem* AuthSmoke::visibleItem(const QString& objectName) const {
    if (pages_.window == nullptr) {
        return nullptr;
    }
    // By what is on screen: an item a Repeater made has no QObject parent in
    // the window, so `findChildren` would miss it.
    QList<QQuickItem*> waiting{pages_.window->contentItem()};
    while (!waiting.isEmpty()) {
        QQuickItem* const item = waiting.takeLast();
        if (!item->isVisible() || !item->isEnabled()) {
            continue;
        }
        if (item->objectName() == objectName) {
            return item;
        }
        waiting.append(item->childItems());
    }
    return nullptr;
}

void AuthSmoke::click(QQuickItem& item) {
    // A check run's window lies off the screen, where no frame lays its
    // layouts out: settle the ones around the item, as a frame would.
    for (QQuickItem* up = &item; up != nullptr; up = up->parentItem()) {
        up->ensurePolished();
    }
    const QPointF point = item.mapToScene(QPointF(item.width() / 2, item.height() / 2));
    const QPointF global = pages_.window->mapToGlobal(point);
    QMouseEvent press(QEvent::MouseButtonPress, point, global, Qt::LeftButton, Qt::LeftButton,
                      Qt::NoModifier);
    QCoreApplication::sendEvent(pages_.window, &press);
    QMouseEvent release(QEvent::MouseButtonRelease, point, global, Qt::LeftButton,
                        Qt::NoButton, Qt::NoModifier);
    QCoreApplication::sendEvent(pages_.window, &release);
}

void AuthSmoke::pollLimits() {
    if (!session_.showApp() || pages_.sources == nullptr || pages_.navigator == nullptr ||
        !pages_.data->capabilities.capabilities().playbackRules) {
        return;
    }
    /// Far enough in that going on from here is told from starting over.
    constexpr double kPlace = 40.0;
    switch (browseStep_) {
    case 0:
        browseStep_ = 1;
        waitingFor_ = u"the sources"_s;
        pages_.sources->load({{u"type"_s, u"series"_s},
                              {u"videoId"_s, u"tt0903747:1:3"_s},
                              {u"itemId"_s, u"series:tt0903747"_s},
                              {u"metaId"_s, u"tt0903747"_s},
                              {u"title"_s, u"Episode 3"_s}});
        return;
    case 1:
        if (pages_.sources->loading() || pages_.sources->entries().isEmpty()) {
            return;
        }
        browseStep_ = 2;
        waitingFor_ = u"playback"_s;
        pages_.playback->start(pages_.sources->subject(),
                               pages_.sources->entries().first().toMap());
        pages_.navigator->push({{u"name"_s, u"player"_s}});
        return;
    case 2:
        if (pages_.player->position() < 0.5) {
            return;
        }
        browseStep_ = 3;
        pages_.player->seekAbsolute(kPlace);
        return;
    case 3: {
        if (pages_.player->position() < kPlace) {
            return;
        }
        browseStep_ = 4;
        waitingFor_ = u"the other screen's card"_s;
        core::HttpRequest other;
        other.method = "POST";
        other.url = QUrl(pages_.data->client()->baseUrl() + u"/dev/other-screen"_s);
        // Pausing reports at once, which is when this screen hears of it.
        static_cast<void>(pages_.data->session().transport()->send(
            std::move(other), [this](const core::Result<core::HttpResponse>&) {
                pages_.player->setPaused(true);
            }));
        return;
    }
    case 4: {
        QQuickItem* const instead = visibleItem(u"alertTakeOver"_s);
        if (pages_.playback->refusal().isEmpty() || instead == nullptr) {
            return;
        }
        if (!sinceClick_.isValid()) {
            sinceClick_.start();
        }
        if (sinceClick_.elapsed() < 500) {
            return;
        }
        browseStep_ = 5;
        waitingFor_ = u"playback to go on here"_s;
        click(*instead);
        return;
    }
    case 5:
        if (!pages_.playback->refusal().isEmpty() || pages_.player->paused() ||
            pages_.player->position() < kPlace + 0.5) {
            return;
        }
        browseStep_ = 6;
        waitingFor_ = u"the card for the next episode"_s;
        pages_.player->seekAbsolute(pages_.player->duration() - 1.0);
        return;
    default:
        if (visibleItem(u"nextEpisodeCard"_s) == nullptr) {
            return;
        }
        pages_.playback->stop();
        finish(true, u"another screen took over, playback went on here from the same place, "
                     "and the next episode said why it cannot play"_s);
    }
}

void AuthSmoke::poll() {
    elapsed_ += kTickMilliseconds;
    if (elapsed_ > kTimeoutMilliseconds) {
        QString detail = u"timed out at step %1"_s.arg(browseStep_);
        if (!waitingFor_.isEmpty()) {
            detail += u" waiting for %1"_s.arg(waitingFor_);
        }
        // Playing phases say where playback had got to, so a slow start
        // reads apart from a step that never came.
        if (pages_.player != nullptr && pages_.tracks != nullptr) {
            detail += u" (at %1 s, %2 subtitles, add-ons %3, error \"%4\")"_s
                          .arg(pages_.player->position(), 0, 'f', 1)
                          .arg(pages_.tracks->subtitles().size())
                          .arg(pages_.tracks->addonState(), pages_.player->playbackError());
            detail += u", of %1 s, eof %2"_s.arg(pages_.player->duration(), 0, 'f', 1)
                          .arg(pages_.player->propertyString("eof-reached"));
            detail += u", %1%2%3"_s.arg(pages_.player->paused() ? u"paused"_s : u"playing"_s,
                                        pages_.player->buffering() ? u", buffering"_s : QString(),
                                        pages_.player->seekPending() ? u", seeking"_s : QString());
            if (pages_.playback != nullptr && !pages_.playback->notReady().isEmpty()) {
                detail += u", held back: %1"_s.arg(
                    pages_.playback->notReady().value(u"title"_s).toString());
            }
        }
        finish(false, detail);
        return;
    }

    if (phase_ == u"signin"_s) {
        if (!submitted_ && signIn_.step() == SignInController::Step::Local) {
            submitted_ = true;
            signIn_.submitLocal(u"admin"_s, u"fixture-pass"_s);
        }
        if (session_.showApp() && !session_.accountName().isEmpty()) {
            finish(true, u"as %1 (%2)"_s.arg(session_.accountName(), session_.accountLabel()));
        }
        return;
    }
    // Halo without an account, from a check profile with nothing in it: it
    // starts, takes the fixture server's catalogs as an add-on of its own,
    // and keeps a library entry on this PC.
    if (phase_ == u"device"_s) {
        core::device::DeviceMode* const device = pages_.data->session().device();
        if (browseStep_ == 0) {
            if (session_.withoutAccount() || session_.showApp()) {
                finish(false, u"the check profile is not signed out"_s);
                return;
            }
            if (signIn_.step() == SignInController::Step::Local ||
                signIn_.step() == SignInController::Step::Unreachable) {
                browseStep_ = 1;
                session_.continueWithoutAccount();
            }
            return;
        }
        if (browseStep_ == 1) {
            if (!session_.showApp() || !session_.withoutAccount() || !pages_.data->addons.loaded()) {
                return;
            }
            QStringList urls;
            for (const core::AddonEntry& addon : pages_.data->addons.addons().user) {
                urls.append(addon.transportUrl.value_or(QString()));
            }
            urls.append(u"%1/dev/addons/catalogs/manifest.json"_s.arg(session_.serverUrl()));
            browseStep_ = 2;
            pages_.data->addons.setOwn(urls, [this](core::Result<std::monostate> done) {
                if (!done) {
                    finish(false, u"the fixture add-on was refused: %1"_s.arg(core::describe(done.error())));
                    return;
                }
                core::LibraryItem item;
                item.id = u"movie:tt9990001"_s;
                item.type = u"movie"_s;
                item.name = u"Device Film"_s;
                item.addedAt = 1'700'000'000'000;
                item.updatedAt = 1'700'000'000'000;
                pages_.data->library.upsert({item}, [this](core::Result<std::monostate> kept) {
                    if (!kept) {
                        finish(false, u"the library entry was refused"_s);
                        return;
                    }
                    browseStep_ = 3;
                });
            });
            return;
        }
        if (browseStep_ == 3 && pages_.home != nullptr && pages_.home->rowCount() > 0 &&
            device != nullptr && device->hasProfile()) {
            finish(true, u"%1 add-ons, %2 home rows, library kept on this PC"_s
                             .arg(pages_.data->addons.addons().user.size())
                             .arg(pages_.home->rowCount()));
        }
        return;
    }
    // After `device`: Halo starts without an account again, signs in, and
    // this PC's library entry ends up in the account, the PC's copy gone.
    if (phase_ == u"devicemove"_s) {
        core::device::DeviceMode* const device = pages_.data->session().device();
        if (browseStep_ == 0) {
            if (session_.showApp() && session_.withoutAccount()) {
                browseStep_ = 1;
                session_.startSignIn();
            }
            return;
        }
        if (browseStep_ == 1) {
            if (signIn_.step() == SignInController::Step::Local && !session_.showApp()) {
                browseStep_ = 2;
                signIn_.submitLocal(u"admin"_s, u"fixture-pass"_s);
            }
            return;
        }
        waitingFor_ = u"app %1, device %2, profile %3, owner \"%4\", library %5"_s
                          .arg(session_.showApp())
                          .arg(session_.withoutAccount())
                          .arg(device != nullptr && device->hasProfile())
                          .arg(pages_.data->session().downloadOwner().left(8))
                          .arg(pages_.data->library.contains(u"movie:tt9990001"_s));
        // An add-on the account refuses stays on the PC, and only it, for a
        // later try. The fixture server accepts its own hosted copies, so
        // against it everything moves; a real server's guard refuses a
        // loopback address.
        const bool recordsCleared =
            device != nullptr &&
            (!device->hasProfile() ||
             device->store().state(core::device::DeviceCollection::Library) ==
                 core::device::DocumentState::Missing);
        if (session_.showApp() && !session_.withoutAccount() && recordsCleared &&
            pages_.data->library.contains(u"movie:tt9990001"_s)) {
            finish(true, u"signed in as %1; the PC's library moved into the account%2"_s.arg(
                             session_.accountName(),
                             device->hasProfile() ? u", an add-on the account refused stays on this PC"_s
                                                  : QString()));
        }
        return;
    }
    if (phase_ == u"browse"_s) {
        if (!session_.showApp() || pages_.home == nullptr) {
            return;
        }
        // Home has rows and no error; then a title; then its sources.
        if (browseStep_ == 0 && pages_.home->rowCount() > 0 && !pages_.home->loading() &&
            !pages_.home->featured().isEmpty()) {
            browseStep_ = 1;
            pages_.detail->open(u"movie"_s, u"tt0133093"_s);
        } else if (browseStep_ == 1 && !pages_.detail->loading()) {
            if (!pages_.detail->error().isEmpty() ||
                pages_.detail->title().value(u"name"_s).toString() != u"The Matrix"_s) {
                finish(false, u"title page: %1"_s.arg(pages_.detail->error()));
                return;
            }
            browseStep_ = 2;
            pages_.sources->load(pages_.detail->sheetSubject());
        } else if (browseStep_ == 2 && !pages_.sources->loading()) {
            if (pages_.sources->entries().isEmpty()) {
                finish(false, u"no sources: %1"_s.arg(pages_.sources->summary()));
                return;
            }
            // "See all" of the first catalog row opens a grid of all its titles.
            QVariantMap screen;
            for (int row = 0; row < pages_.home->rowCount(); ++row) {
                const QModelIndex index = pages_.home->index(row);
                if (pages_.home->data(index, app::HomeModel::KindRole).toString() != u"catalog"_s ||
                    pages_.home->data(index, app::HomeModel::AllRole).toList().isEmpty()) {
                    continue;
                }
                QVariantList items;
                for (const QVariant& item :
                     pages_.home->data(index, app::HomeModel::AllRole).toList()) {
                    items.append(QVariantMap{{u"meta"_s, item}});
                }
                screen = {{u"items"_s, items},
                          {u"more"_s, pages_.home->data(index, app::HomeModel::MoreRole)}};
                break;
            }
            pages_.pager->start(screen);
            if (pages_.pager->items().isEmpty()) {
                finish(false, u"the See all grid is empty"_s);
                return;
            }
            finish(true, u"%1 home rows, \"%2\", %3"_s.arg(pages_.home->rowCount())
                                 .arg(pages_.detail->title().value(u"name"_s).toString(),
                                      pages_.sources->summary()) +
                             u", a grid of %1"_s.arg(pages_.pager->items().size()));
        }
        return;
    }
    if (phase_ == u"limits"_s) {
        pollLimits();
        return;
    }
    if (phase_ == u"notready"_s) {
        if (!session_.showApp() || pages_.sources == nullptr || pages_.navigator == nullptr ||
            pages_.window == nullptr) {
            return;
        }
        const QVariantMap subject{{u"type"_s, u"movie"_s},
                                  {u"videoId"_s, u"tt0133093"_s},
                                  {u"itemId"_s, u"movie:tt0133093"_s},
                                  {u"title"_s, u"The Matrix"_s},
                                  {u"runtimeMinutes"_s, 136}};
        // Chosen from the sheet, as the sources sheet does it.
        const auto play = [this] {
            pages_.playback->start(pages_.sources->subject(), chosen_);
            pages_.navigator->closeSheet();
            pages_.navigator->push({{u"name"_s, u"player"_s}});
        };
        if (browseStep_ == 0) {
            browseStep_ = 1;
            waitingFor_ = u"the sources"_s;
            pages_.sources->load(subject);
        } else if (browseStep_ == 1 && !pages_.sources->loading()) {
            const QVariantList entries = pages_.sources->entries();
            if (entries.isEmpty()) {
                finish(false, u"no sources to play"_s);
                return;
            }
            chosen_ = entries.first().toMap();
            browseStep_ = 2;
            waitingFor_ = u"the not-ready card's Try again"_s;
            play();
        } else if (browseStep_ == 2) {
            QQuickItem* const retry = visibleItem(u"alertRetry"_s);
            if (retry == nullptr) {
                return;
            }
            // Clicked as a person would: once the card has been laid out
            // and drawn, not in the instant it appears.
            if (!sinceClick_.isValid()) {
                sinceClick_.start();
                return;
            }
            if (sinceClick_.elapsed() < 500) {
                return;
            }
            browseStep_ = 3;
            waitingFor_ = u"the link to be asked again"_s;
            playbackChanges_ = 0;
            connect(pages_.playback, &app::PlaybackSession::changed, this,
                    [this] { ++playbackChanges_; });
            sinceClick_.start();
            click(*retry);
        } else if (browseStep_ == 3) {
            // A click the player's own pointer area took pauses 220 ms later.
            if (sinceClick_.elapsed() < 600) {
                return;
            }
            if (pages_.player->paused()) {
                finish(false, u"Try again paused the player instead"_s);
                return;
            }
            // Asked again: stopped, then not ready once more.
            waitingFor_ = u"the link to be asked again (%1 changes in %2 ms, at %3 s, "
                          "active %4, screen %5, sheet %6)"_s
                              .arg(playbackChanges_)
                              .arg(sinceClick_.elapsed())
                              .arg(elapsed_ / 1000.0)
                              .arg(pages_.playback->active())
                              .arg(pages_.navigator->screen().value(u"name"_s).toString())
                              .arg(pages_.navigator->sheetOpen());
            if (playbackChanges_ < 2 || pages_.playback->notReady().isEmpty()) {
                return;
            }
            QQuickItem* const another = visibleItem(u"alertChooseAnother"_s);
            // The card again, settled as before.
            if (another == nullptr || sinceClick_.elapsed() < 1200) {
                return;
            }
            browseStep_ = 4;
            waitingFor_ = u"the sources sheet again"_s;
            click(*another);
        } else if (browseStep_ == 4) {
            const QVariantMap sheet = pages_.navigator->sheet();
            if (pages_.playback->active() || !pages_.navigator->sheetOpen()) {
                return;
            }
            if (sheet.value(u"videoId"_s) != subject.value(u"videoId"_s) ||
                pages_.navigator->screen().value(u"name"_s) == u"player"_s) {
                finish(false, u"Choose another source opened the wrong place"_s);
                return;
            }
            // A menu left open goes with the player: the next video opens clear.
            QObject* const controls =
                pages_.window->findChild<QObject*>(u"playerControls"_s);
            if (controls == nullptr) {
                finish(false, u"no player controls"_s);
                return;
            }
            browseStep_ = 5;
            waitingFor_ = u"the player with a menu open"_s;
            play();
        } else if (browseStep_ == 5) {
            QObject* const controls =
                pages_.window->findChild<QObject*>(u"playerControls"_s);
            if (!controls->property("visible").toBool()) {
                return;
            }
            controls->setProperty("menu", u"subtitles"_s);
            browseStep_ = 6;
            pages_.playback->stop();
            pages_.navigator->pop();
        } else if (browseStep_ == 6) {
            QObject* const controls =
                pages_.window->findChild<QObject*>(u"playerControls"_s);
            if (controls->property("visible").toBool()) {
                return;
            }
            browseStep_ = 7;
            waitingFor_ = u"the player again"_s;
            play();
        } else if (browseStep_ == 7) {
            QObject* const controls =
                pages_.window->findChild<QObject*>(u"playerControls"_s);
            if (!controls->property("visible").toBool()) {
                return;
            }
            const QString menu = controls->property("menu").toString();
            pages_.playback->stop();
            pages_.navigator->pop();
            finish(menu.isEmpty(),
                   menu.isEmpty()
                       ? u"Try again asked again without pausing, Choose another source "
                         "reopened the sheet, and a menu left open was gone next time"_s
                       : u"the %1 menu was still open in the next video"_s.arg(menu));
        }
        return;
    }
    if (phase_ == u"play"_s) {
        if (!session_.showApp() || pages_.sources == nullptr) {
            return;
        }
        if (browseStep_ == 0) {
            browseStep_ = 1;
            pages_.sources->load({{u"type"_s, u"movie"_s},
                                  {u"videoId"_s, u"tt0133093"_s},
                                  {u"itemId"_s, u"movie:tt0133093"_s},
                                  {u"title"_s, u"The Matrix"_s},
                                  {u"runtimeMinutes"_s, 136}});
        } else if (browseStep_ == 1 && !pages_.sources->loading()) {
            const QVariantList entries = pages_.sources->entries();
            if (entries.isEmpty()) {
                finish(false, u"no sources to play"_s);
                return;
            }
            browseStep_ = 2;
            pages_.playback->start(pages_.sources->subject(), entries.first().toMap());
        } else if (browseStep_ == 2 && pages_.player->position() > 1.5) {
            // An add-on's subtitle for this video is offered, and choosing it adds it.
            int addon = 0;
            for (const QVariant& entry : pages_.tracks->subtitles()) {
                if (entry.toMap().value(u"id"_s).toInt() >= app::PlayerTracks::kExternalBase) {
                    addon = entry.toMap().value(u"id"_s).toInt();
                    break;
                }
            }
            if (addon == 0) {
                return;
            }
            browseStep_ = 20;
            pages_.tracks->selectSubtitle(addon);
            // A seek well ahead of where it is: the position must jump there.
            pages_.player->seekAbsolute(5.0);
        } else if (browseStep_ == 20 && pages_.player->position() >= 4.9) {
            browseStep_ = 21;
        } else if (browseStep_ == 21) {
            bool shown = false;
            for (const QVariant& entry : pages_.tracks->subtitles()) {
                shown = shown ||
                        (entry.toMap().value(u"selected"_s).toBool() &&
                         entry.toMap().value(u"id"_s).toInt() >= app::PlayerTracks::kExternalBase);
            }
            // Long enough that the resume point is worth keeping.
            if (!shown || pages_.player->position() < 6.0) {
                return;
            }
            // The audio track and the speed can be chosen, and the player is told.
            const QVariantList audio = pages_.tracks->audio();
            if (audio.isEmpty()) {
                finish(false, u"the file has no audio track to choose"_s);
                return;
            }
            const int audioId = audio.first().toMap().value(u"id"_s).toInt();
            pages_.tracks->selectAudio(audioId);
            pages_.player->setSpeed(1.5);
            if (pages_.player->propertyString("aid").toInt() != audioId ||
                std::abs(pages_.player->propertyString("speed").toDouble() - 1.5) > 0.001) {
                finish(false, u"the audio track or the speed did not reach the player"_s);
                return;
            }
            pages_.player->setSpeed(1.0);
            // The subtitles can be shifted, and the player is told.
            pages_.tracks->nudgeSubtitleDelay(0.5);
            pages_.tracks->nudgeSubtitleDelay(0.2);
            if (std::abs(pages_.player->propertyString("sub-delay").toDouble() - 0.7) > 0.001) {
                finish(false, u"the subtitle delay did not reach the player"_s);
                return;
            }
            browseStep_ = 3;
            playedTo_ = pages_.player->position();
            pages_.playback->stop();
        } else if (browseStep_ == 3) {
            // The stopped position was sent; read it back from the server.
            browseStep_ = 4;
            pages_.data->watchStates.refresh(
                [this](core::Result<std::monostate>) { browseStep_ = 5; });
        } else if (browseStep_ == 5) {
            const auto saved = pages_.data->watchStates.forVideo(u"tt0133093"_s);
            if (!saved.has_value() || saved->positionSec < 1.0) {
                finish(false, u"the server did not get the position"_s);
                return;
            }
            savedAt_ = saved->positionSec;
            // Leave and come back: the same video starts where it was left.
            browseStep_ = 6;
            pages_.playback->start(pages_.sources->subject(),
                                   pages_.sources->entries().first().toMap());
        } else if (browseStep_ == 6 && pages_.player->position() > 0.5) {
            if (pages_.player->position() < savedAt_ - 1.0) {
                finish(false, u"reopening started at %1 s, not where it was left (%2 s)"_s
                                  .arg(pages_.player->position())
                                  .arg(savedAt_));
                return;
            }
            browseStep_ = 7;
        } else if (browseStep_ == 7) {
            // The subtitle chosen by hand is back without being asked for again.
            bool addonShown = false;
            for (const QVariant& entry : pages_.tracks->subtitles()) {
                addonShown = addonShown || (entry.toMap().value(u"selected"_s).toBool() &&
                                            entry.toMap().value(u"id"_s).toInt() >=
                                                app::PlayerTracks::kExternalBase);
            }
            if (addonShown) {
                const double at = pages_.player->position();
                pages_.playback->stop();
                finish(true,
                       u"played to %1 s with an add-on subtitle on, the server holds %2 s, "
                       "and reopening it resumed at %3 s with the subtitle back"_s.arg(playedTo_)
                           .arg(savedAt_)
                           .arg(at));
            }
        }
        return;
    }
    if (phase_ == u"marks"_s) {
        if (!session_.showApp() || pages_.detail == nullptr) {
            return;
        }
        const QString episode = u"tt0903747:1:2"_s;
        const auto watched = [this, &episode]() {
            for (const QVariant& entry : pages_.detail->episodes()) {
                if (entry.toMap().value(u"id"_s).toString() == episode) {
                    return entry.toMap().value(u"watched"_s).toBool();
                }
            }
            return false;
        };
        if (browseStep_ == 0) {
            browseStep_ = 1;
            pages_.detail->open(u"series"_s, u"tt0903747"_s);
        } else if (browseStep_ == 1 && !pages_.detail->loading() &&
                   !pages_.detail->episodes().isEmpty()) {
            browseStep_ = 2;
            pages_.detail->markWatched(episode);
        } else if (browseStep_ == 2 && watched()) {
            browseStep_ = 3;
            pages_.detail->markUnwatched(episode);
        } else if (browseStep_ == 3 && !watched()) {
            finish(true, u"an episode was marked watched, then unwatched"_s);
        }
        return;
    }
    if (phase_ == u"next"_s) {
        if (!session_.showApp() || pages_.sources == nullptr || pages_.playback == nullptr) {
            return;
        }
        const QString first = u"tt0903747:1:1"_s;
        const QString second = u"tt0903747:1:2"_s;
        if (browseStep_ == 0) {
            browseStep_ = 1;
            pages_.sources->load({{u"type"_s, u"series"_s},
                                  {u"videoId"_s, first},
                                  {u"itemId"_s, u"series:tt0903747"_s},
                                  {u"metaId"_s, u"tt0903747"_s},
                                  {u"title"_s, u"Pilot"_s},
                                  {u"showName"_s, u"Breaking Bad"_s}});
        } else if (browseStep_ == 1 && !pages_.sources->loading()) {
            const QVariantList entries = pages_.sources->entries();
            if (entries.isEmpty()) {
                finish(false, u"no sources for the first episode"_s);
                return;
            }
            browseStep_ = 2;
            pages_.playback->start(pages_.sources->subject(), entries.first().toMap());
        } else if (browseStep_ == 2 && pages_.player->duration() > 5.0 &&
                   pages_.player->position() > 0.5) {
            // Skip to the last seconds rather than wait out the whole file.
            browseStep_ = 3;
            pages_.player->seekAbsolute(pages_.player->duration() - 1.5);
        } else if (browseStep_ == 3 && pages_.playback->subject().value(u"videoId"_s) == second) {
            // Opened is not started: the episode must play, not sit at its first frame.
            browseStep_ = 4;
        } else if (browseStep_ == 4 && !pages_.player->paused() &&
                   pages_.player->position() > 0.5) {
            finish(true, u"the first episode ended and the second is playing: %1 %2"_s.arg(
                             pages_.playback->subtitle(), pages_.playback->title()));
        }
        return;
    }
    if (phase_ == u"paging"_s) {
        // The first Home row that can page is opened as a "See all" grid and
        // asked for more until the add-on has no more; HALO_SMOKE_TITLES, when
        // set, is how many titles that must come to.
        if (!session_.showApp() || pages_.home == nullptr || pages_.pager == nullptr) {
            return;
        }
        if (browseStep_ == 0) {
            QVariantMap screen;
            for (int row = 0; row < pages_.home->rowCount(); ++row) {
                const QModelIndex index = pages_.home->index(row);
                if (pages_.home->data(index, app::HomeModel::KindRole).toString() != u"catalog"_s ||
                    pages_.home->data(index, app::HomeModel::MoreRole).toMap().isEmpty()) {
                    continue;
                }
                QVariantList items;
                for (const QVariant& item :
                     pages_.home->data(index, app::HomeModel::AllRole).toList()) {
                    items.append(QVariantMap{{u"meta"_s, item}});
                }
                screen = {{u"items"_s, items},
                          {u"more"_s, pages_.home->data(index, app::HomeModel::MoreRole)}};
                break;
            }
            if (screen.isEmpty()) {
                return;  // the rows may not have arrived yet
            }
            browseStep_ = 1;
            firstPage_ = static_cast<int>(screen.value(u"items"_s).toList().size());
            pages_.pager->start(screen);
        } else if (browseStep_ == 1) {
            if (pages_.pager->loadingMore()) {
                return;
            }
            if (pages_.pager->hasMore()) {
                pages_.pager->loadMore();
                return;
            }
            const int total = static_cast<int>(pages_.pager->items().size());
            const int wanted = qEnvironmentVariableIntValue("HALO_SMOKE_TITLES");
            QSet<QString> ids;
            for (const QVariant& item : pages_.pager->items()) {
                ids.insert(item.toMap().value(u"id"_s).toString());
            }
            const bool distinct = ids.size() == total;
            // The fixture server's canned catalogs take `skip` but send the
            // same titles again: a row that pages needs its passthrough add-ons.
            const QString hint = total == firstPage_
                                     ? u" (the row did not page: run the fixture server with --passthrough)"_s
                                     : QString();
            finish(distinct && total > firstPage_ && (wanted == 0 || total == wanted),
                   u"the grid grew from %1 to %2 titles page by page, %3 distinct"_s.arg(firstPage_)
                           .arg(total)
                           .arg(ids.size()) +
                       hint);
        }
        return;
    }
    if (phase_ == u"playerror"_s) {
        if (!session_.showApp() || pages_.playback == nullptr || pages_.player == nullptr) {
            return;
        }
        if (browseStep_ == 0) {
            browseStep_ = 1;
            // Nothing listens on port 9: the file cannot be opened.
            pages_.playback->start({{u"type"_s, u"movie"_s},
                                    {u"videoId"_s, u"tt0133093"_s},
                                    {u"itemId"_s, u"movie:tt0133093"_s},
                                    {u"title"_s, u"The Matrix"_s}},
                                   {{u"url"_s, u"http://127.0.0.1:9/nothing.mp4"_s}});
        } else if (!pages_.player->playbackError().isEmpty()) {
            const QString reason = pages_.player->playbackError();
            pages_.playback->stop();
            finish(true, u"a file that cannot be opened was reported: %1"_s.arg(reason));
        }
        return;
    }
    if (phase_ == u"playheaders"_s) {
        // The stream's own request headers must reach the file's host. A local
        // server named by HALO_SMOKE_URL records what it was sent; this phase
        // only starts the playback and waits for the first bytes.
        const QString url = qEnvironmentVariable("HALO_SMOKE_URL");
        if (url.isEmpty()) {
            finish(false, u"HALO_SMOKE_URL must name the header-recording server's video"_s);
            return;
        }
        if (!session_.showApp() || pages_.playback == nullptr || pages_.player == nullptr) {
            return;
        }
        if (browseStep_ == 0) {
            browseStep_ = 1;
            const QVariantMap headers{{u"X-Halo-Check"_s, u"reached the host"_s},
                                      {u"Range"_s, u"bytes=0-9"_s},
                                      {u"Bad Name"_s, u"x"_s}};
            const QVariantMap hints{{u"proxyHeaders"_s, QVariantMap{{u"request"_s, headers}}}};
            pages_.playback->start(
                {{u"type"_s, u"movie"_s},
                 {u"videoId"_s, u"tt0133093"_s},
                 {u"itemId"_s, u"movie:tt0133093"_s},
                 {u"title"_s, u"The Matrix"_s}},
                {{u"url"_s, url}, {u"stream"_s, QVariantMap{{u"behaviorHints"_s, hints}}}});
        } else if (pages_.player->position() > 0.5) {
            pages_.playback->stop();
            finish(true, u"playing from the header-recording server"_s);
        }
        return;
    }
    if (phase_ == u"playstatus"_s) {
        // HALO_SMOKE_URL names a small video file, which a debrid add-on's link
        // is not allowed to be: it is a status clip, and must not be played.
        const QString url = qEnvironmentVariable("HALO_SMOKE_URL");
        if (url.isEmpty()) {
            finish(false, u"HALO_SMOKE_URL must name a small video file"_s);
            return;
        }
        if (!session_.showApp() || pages_.playback == nullptr) {
            return;
        }
        if (browseStep_ == 0) {
            browseStep_ = 1;
            pages_.playback->start({{u"type"_s, u"movie"_s},
                                    {u"videoId"_s, u"tt0133093"_s},
                                    {u"itemId"_s, u"movie:tt0133093"_s},
                                    {u"title"_s, u"The Matrix"_s}},
                                   {{u"url"_s, url}});
        } else if (!pages_.playback->notReady().isEmpty()) {
            const QString title = pages_.playback->notReady().value(u"title"_s).toString();
            const bool loaded = pages_.player->duration() > 0.0;
            pages_.playback->stop();
            finish(!loaded, u"the link was recognised as a status clip (\"%1\") and %2"_s.arg(
                                title, loaded ? u"was played anyway"_s : u"was not played"_s));
        }
        return;
    }
    if (phase_ == u"scrub"_s) {
        if (!session_.showApp() || pages_.sources == nullptr || pages_.scrub == nullptr) {
            return;
        }
        if (browseStep_ == 0) {
            browseStep_ = 1;
            pages_.sources->load({{u"type"_s, u"movie"_s},
                                  {u"videoId"_s, u"tt0133093"_s},
                                  {u"itemId"_s, u"movie:tt0133093"_s},
                                  {u"title"_s, u"The Matrix"_s}});
        } else if (browseStep_ == 1 && !pages_.sources->loading() &&
                   !pages_.sources->entries().isEmpty()) {
            browseStep_ = 2;
            pages_.playback->start(pages_.sources->subject(),
                                   pages_.sources->entries().first().toMap());
        } else if (browseStep_ == 2 && pages_.player->duration() > 0.0) {
            browseStep_ = 3;
            pages_.scrub->requestAt(pages_.player->duration() / 2.0);
        } else if (browseStep_ == 3 && pages_.scrub->serial() > 0) {
            const QImage picture = pages_.scrub->store()->get();
            pages_.playback->stop();
            if (picture.isNull() || picture.width() < 16) {
                finish(false, u"the preview frame came back empty"_s);
                return;
            }
            finish(true, u"a %1x%2 preview frame arrived for the middle of the video"_s
                             .arg(picture.width())
                             .arg(picture.height()));
        }
        return;
    }
    if (phase_ == u"volume"_s) {
        if (!session_.showApp() || pages_.sources == nullptr || pages_.volume == nullptr) {
            return;
        }
        if (browseStep_ == 0) {
            browseStep_ = 1;
            pages_.sources->load({{u"type"_s, u"movie"_s},
                                  {u"videoId"_s, u"tt0133093"_s},
                                  {u"itemId"_s, u"movie:tt0133093"_s},
                                  {u"title"_s, u"The Matrix"_s}});
        } else if (browseStep_ == 1 && !pages_.sources->loading() &&
                   !pages_.sources->entries().isEmpty()) {
            browseStep_ = 2;
            pages_.playback->start(pages_.sources->subject(),
                                   pages_.sources->entries().first().toMap());
        } else if (browseStep_ == 2 && pages_.volume->usesMixer()) {
            // The session exists once audio flows: remember its level, then set ours.
#ifdef Q_OS_WIN
            // While a video plays the display is held awake: setting the state
            // back to plain `ES_CONTINUOUS` answers with what was held.
            const EXECUTION_STATE held = SetThreadExecutionState(ES_CONTINUOUS);
            if ((held & ES_DISPLAY_REQUIRED) == 0) {
                finish(false, u"the display was not held awake while playing"_s);
                return;
            }
#endif
            const auto before = platform::readAudioSession();
            playedTo_ = before ? before->volume : 1.0;
            browseStep_ = 3;
            pages_.volume->setVolume(40);
            // Setting a level lifts the player's mute; check runs stay silent.
            pages_.player->setMuted(true);
        } else if (browseStep_ == 3) {
            const auto now = platform::readAudioSession();
            if (now.has_value() && std::abs(now->volume - 0.4F) < 0.02F) {
                pages_.volume->setVolume(static_cast<int>(std::lround(playedTo_ * 100.0)));
                pages_.player->setMuted(true);
                pages_.playback->stop();
                finish(
                    true,
                    u"the display was held awake while playing; the volume slider moved the mixer session to 40%, then back"_s);
            }
        }
        return;
    }
    if (phase_ == u"addons"_s) {
        // Takes an add-on for everyone off this viewer's Home and puts it
        // back: only the synced setting changes, never the add-on itself.
        if (!session_.showApp() || pages_.settings == nullptr || !pages_.data->addons.loaded() ||
            !pages_.data->settings.loaded()) {
            return;
        }
        SettingsModel& settings = *pages_.settings;
        core::AddonRepository& addons = pages_.data->addons;
        const auto catalogsInUse = [&addons, this] {
            for (const core::AddonEntry& entry : addons.effective()) {
                if (entry.id == globalAddonId_) {
                    return !entry.manifest.value(u"catalogs"_s).toArray().isEmpty();
                }
            }
            return false;
        };
        const auto saved = [this] {
            return core::hiddenGlobalCatalogs(pages_.data->settings.value()).contains(globalAddonId_);
        };
        const auto turnedOff = [this] {
            return core::addons::disabledAddonIds(pages_.data->settings.value()).contains(globalAddonId_);
        };
        const auto inEffective = [&addons, this] {
            const QList<core::AddonEntry> effective = addons.effective();
            return std::any_of(effective.cbegin(), effective.cend(),
                               [this](const core::AddonEntry& entry) { return entry.id == globalAddonId_; });
        };
        if (browseStep_ == 0) {
            for (const QVariant& value : settings.addons()) {
                const QVariantMap entry = value.toMap();
                if (entry.value(u"global"_s).toBool() && entry.value(u"hasCatalogs"_s).toBool() &&
                    entry.value(u"homeSwitchable"_s).toBool() && !entry.value(u"hidden"_s).toBool()) {
                    globalAddonId_ = entry.value(u"id"_s).toString();
                    break;
                }
            }
            if (globalAddonId_.isEmpty() || !catalogsInUse()) {
                finish(false, u"no add-on for everyone with catalogs on Home"_s);
                return;
            }
            browseStep_ = 1;
            settings.setCatalogsHidden(globalAddonId_, true, true);
        } else if (browseStep_ == 1 && saved() && !catalogsInUse()) {
            browseStep_ = 2;
            settings.setCatalogsHidden(globalAddonId_, false, true);
        } else if (browseStep_ == 2 && !saved() && catalogsInUse()) {
            // Then off altogether for this viewer, and back on.
            browseStep_ = 3;
            settings.setAddonOn(globalAddonId_, false);
        } else if (browseStep_ == 3 && turnedOff() && !inEffective()) {
            browseStep_ = 4;
            settings.setAddonOn(globalAddonId_, true);
        } else if (browseStep_ == 4 && !turnedOff() && catalogsInUse()) {
            finish(true, u"an add-on for everyone left this viewer's Home and came back, then was turned off for them and on again"_s);
        }
        return;
    }
    if (phase_ == u"addonchange"_s) {
        // Changes the fixture's configurable add-on (your own, its catalogs
        // hidden) to a configured address through the settings model, then
        // back: it keeps its place and stays hidden both times.
        if (!session_.showApp() || pages_.settings == nullptr || !pages_.data->addons.loaded()) {
            return;
        }
        SettingsModel& settings = *pages_.settings;
        // The fixture server's plain-HTTP copy of its configurable add-on,
        // which the app asks itself either way. Signed in, the server seeds
        // it as one of the user's own; without an account it is installed
        // here first and removed at the end.
        const bool device = session_.withoutAccount();
        const QString hosted = session_.serverUrl() + u"/dev/addons/cloud"_s;
        const QString original = hosted + u"/manifest.json"_s;
        const QString configured = hosted + u"/key=NEW/manifest.json"_s;
        const QString pasted = u' ' + configured + u' ';
        const auto own = [&settings] {
            QVariantList list;
            for (const QVariant& entry : settings.addons()) {
                if (!entry.toMap().value(u"global"_s).toBool()) {
                    list.append(entry);
                }
            }
            return list;
        };
        const auto placeOf = [&own](const QString& url) {
            const QVariantList list = own();
            for (qsizetype at = 0; at < list.size(); ++at) {
                if (list.at(at).toMap().value(u"url"_s).toString() == url) {
                    return std::optional(at);
                }
            }
            return std::optional<qsizetype>();
        };
        const auto hiddenAt = [&own](qsizetype at) {
            return own().at(at).toMap().value(u"hidden"_s).toBool();
        };
        // Signed in, your own copy of an add-on installed for everyone is
        // kept through every save: it is put in place first, and must still
        // be there after the change and back.
        QString shared;
        for (const QVariant& entry : settings.addons()) {
            const QVariantMap global = entry.toMap();
            if (global.value(u"global"_s).toBool() && !global.value(u"url"_s).toString().isEmpty()) {
                shared = global.value(u"url"_s).toString();
                break;
            }
        }
        if (browseStep_ == 0 && !device) {
            if (shared.isEmpty()) {
                finish(false, u"no add-on for everyone whose address the admin sees"_s);
                return;
            }
            if (!placeOf(shared).has_value()) {
                if (!shadowRequested_) {
                    shadowRequested_ = true;
                    settings.addAddon(shared);
                }
                return;
            }
        }
        if (browseStep_ == 0 && device) {
            const std::optional<qsizetype> at = placeOf(original);
            if (!at.has_value()) {
                if (!installRequested_) {
                    installRequested_ = true;
                    settings.addAddon(original);
                }
                return;
            }
            if (!hiddenAt(*at)) {
                if (!hideRequested_) {
                    hideRequested_ = true;
                    settings.setCatalogsHidden(own().at(*at).toMap().value(u"id"_s).toString(), true,
                                               false);
                }
                return;
            }
        }
        if (browseStep_ == 0) {
            const std::optional<qsizetype> at = placeOf(original);
            if (!at.has_value()) {
                finish(false, u"the fixture's configurable add-on is not installed"_s);
                return;
            }
            const QVariantMap entry = own().at(*at).toMap();
            if (!entry.value(u"configurable"_s).toBool() || !entry.value(u"hidden"_s).toBool()) {
                finish(false, u"the fixture's add-on is not offered as configurable and hidden"_s);
                return;
            }
            for (const QVariant& other : settings.addons()) {
                const QVariantMap global = other.toMap();
                if (global.value(u"global"_s).toBool() &&
                    (global.value(u"configurable"_s).toBool() ||
                     global.value(u"configureNote"_s).toString().isEmpty())) {
                    finish(false, u"an add-on for everyone is offered as configurable"_s);
                    return;
                }
            }
            baseline_ = static_cast<int>(*at);
            browseStep_ = 1;
            // As the add-on's own page hands it over: an install link.
            settings.replaceAddon(original, pasted);
        } else if (browseStep_ == 1) {
            const std::optional<qsizetype> at = placeOf(configured);
            if (!at.has_value() || !hiddenAt(*at)) {
                return;
            }
            if (*at != baseline_ || placeOf(original).has_value()) {
                finish(false, u"the changed add-on moved, or the old address stayed"_s);
                return;
            }
            browseStep_ = 2;
            settings.replaceAddon(configured, original);
        } else if (browseStep_ == 2) {
            const std::optional<qsizetype> at = placeOf(original);
            if (!at.has_value() || !hiddenAt(*at)) {
                return;
            }
            if (*at != baseline_ || placeOf(configured).has_value()) {
                finish(false, u"the add-on did not return to its place"_s);
                return;
            }
            if (!device) {
                if (!placeOf(shared).has_value()) {
                    finish(false, u"a save uninstalled your copy of an add-on for everyone"_s);
                    return;
                }
                browseStep_ = 3;
                settings.removeAddon(shared);
                return;
            }
            browseStep_ = 3;
            settings.removeAddon(original);
        } else if (browseStep_ == 3 && device && !placeOf(original).has_value()) {
            finish(true,
                   u"without an account, an add-on was changed to a configured address and back, keeping its place and its hidden catalogs"_s);
        } else if (browseStep_ == 3 && !device && !placeOf(shared).has_value()) {
            finish(true,
                   u"an add-on was changed to a configured address and back, keeping its place and its hidden catalogs, and your copy of an add-on for everyone stayed installed"_s);
        }
        return;
    }
    if (phase_ == u"settings"_s) {
        if (!session_.showApp() || pages_.settings == nullptr || !pages_.settings->ready()) {
            return;
        }
        SettingsModel& settings = *pages_.settings;
        if (browseStep_ == 0) {
            browseStep_ = 1;
            settings.setAutoplayNextEpisode(false);
        } else if (browseStep_ == 1 && !settings.autoplayNextEpisode()) {
            // Read it back from the server, not from what was patched in.
            browseStep_ = 2;
            pages_.data->settings.load();
        } else if (browseStep_ == 2 && pages_.data->settings.loaded() &&
                   !settings.autoplayNextEpisode()) {
            browseStep_ = 3;
            settings.setAutoplayNextEpisode(true);
        } else if (browseStep_ == 3 && settings.autoplayNextEpisode()) {
            finish(true, u"changed a synced setting, read it back, restored it"_s);
        }
        return;
    }
    if (phase_ == u"search"_s) {
        if (!session_.showApp() || pages_.search == nullptr) {
            return;
        }
        SearchModel& search = *pages_.search;
        const auto found = [&search](const QString& id) {
            if (search.topMatch().value(u"id"_s).toString() == id) {
                return true;
            }
            // The fixture account has saved this title, so it shows in the
            // library row instead of among the results.
            for (const QVariantList& titles : {search.results(), search.library()}) {
                for (const QVariant& title : titles) {
                    if (title.toMap().value(u"id"_s).toString() == id) {
                        return true;
                    }
                }
            }
            return false;
        };
        if (browseStep_ == 0 && pages_.data->addons.loaded()) {
            browseStep_ = 1;
            search.submit(u"matrix"_s);
        } else if (browseStep_ == 1 && found(u"tt0133093"_s) && !search.stale() &&
                   !search.skeleton()) {
            browseStep_ = 2;
            search.setText(
                u"magnet:?xt=urn:btih:c12fe1c06bba254a9dc9f519b335aa7c1367a88a&dn=Film"_s);
        } else if (browseStep_ == 2 && search.pasted().value(u"kind"_s).toString() == u"magnet"_s &&
                   search.idle()) {
            browseStep_ = 3;
            search.setText(u"https://cdn.example.com/films/Some%20Film.mkv"_s);
        } else if (browseStep_ == 3 &&
                   search.pasted().value(u"kind"_s).toString() == u"webLink"_s) {
            search.clear();
            finish(search.idle() && search.pasted().isEmpty(),
                   u"searched, found The Matrix; a magnet and a web link read as cards"_s);
        }
        return;
    }
    if (phase_ == u"library"_s) {
        if (!session_.showApp() || pages_.library == nullptr || pages_.history == nullptr) {
            return;
        }
        // The fixture account already holds a library and a history, so every
        // step is relative to what was there at the start.
        LibraryModel& library = *pages_.library;
        HistoryModel& history = *pages_.history;
        const auto libraryCount = [&library] {
            return library.counts().value(u"all"_s).toInt();
        };
        const auto inHistory = [&history](const QString& videoId) {
            for (const QVariant& group : history.groups()) {
                for (const QVariant& entry : group.toMap().value(u"entries"_s).toList()) {
                    if (entry.toMap().value(u"videoId"_s).toString() == videoId) {
                        return true;
                    }
                }
            }
            return false;
        };
        const QString videoId = u"tt-smoke-library"_s;
        if (browseStep_ == 0 && pages_.data->library.loaded() &&
            pages_.data->watchStates.loaded() && !library.loading()) {
            baseline_ = libraryCount();
            browseStep_ = 1;
            const QJsonObject meta{
                {u"id"_s, videoId}, {u"type"_s, u"movie"_s}, {u"name"_s, u"Smoke Film"_s}};
            pages_.data->library.upsert(
                {core::LibraryRepository::itemFromMeta(meta, QDateTime::currentMSecsSinceEpoch())});
        } else if (browseStep_ == 1 && libraryCount() == baseline_ + 1) {
            browseStep_ = 2;
            pages_.data->library.remove(u"movie:"_s + videoId, QDateTime::currentMSecsSinceEpoch());
        } else if (browseStep_ == 2 && libraryCount() == baseline_) {
            browseStep_ = 3;
            core::WatchState state;
            state.videoId = videoId;
            state.itemId = u"movie:"_s + videoId;
            state.name = u"Smoke Film"_s;
            state.positionSec = 600.0;
            state.durationSec = 8160.0;
            state.updatedAt = QDateTime::currentMSecsSinceEpoch();
            pages_.data->reportWatchStates({state});
        } else if (browseStep_ == 3 && inHistory(videoId)) {
            const QVariantMap first = history.groups().first().toMap();
            if (first.value(u"label"_s).toString() != u"Today"_s) {
                finish(false,
                       u"the newest section is %1"_s.arg(first.value(u"label"_s).toString()));
                return;
            }
            browseStep_ = 4;
            history.remove(videoId);
        } else if (browseStep_ == 4 && !history.busy() && !inHistory(videoId)) {
            finish(
                true,
                u"saved a title, found it, removed it; played it, found it in history, forgot it"_s);
        }
        return;
    }
    if (phase_ == u"download"_s) {
        if (!session_.showApp() || pages_.downloads == nullptr || session_.me() == std::nullopt) {
            return;
        }
        DownloadsModel& downloads = *pages_.downloads;
        // The account's subtitle language, so a subtitle is saved with the video.
        if (!prefSet_) {
            if (!pages_.data->settings.loaded()) {
                return;
            }
            prefSet_ = true;
            pages_.data->settings.update({{u"preferredSubtitleLang"_s, u"eng"_s}},
                                         [](core::Result<std::monostate>) {});
            return;
        }
        if (browseStep_ == 0) {
            browseStep_ = 1;
            pages_.sources->load({{u"type"_s, u"movie"_s},
                                  {u"videoId"_s, u"tt0133093"_s},
                                  {u"itemId"_s, u"movie:tt0133093"_s},
                                  {u"title"_s, u"The Matrix"_s},
                                  {u"runtimeMinutes"_s, 136}});
        } else if (browseStep_ == 1 && !pages_.sources->loading()) {
            const QVariantList entries = pages_.sources->entries();
            if (entries.isEmpty()) {
                finish(false, u"no sources to save"_s);
                return;
            }
            const QString answer =
                downloads.save(pages_.sources->subject(), entries.first().toMap());
            if (!answer.isEmpty() && answer != u"exists"_s) {
                finish(false, u"save said: %1"_s.arg(answer));
                return;
            }
            browseStep_ = 2;
        } else if (browseStep_ == 2 && downloads.rowCount() > 0) {
            const QModelIndex row = downloads.index(0);
            const QString status = downloads.data(row, DownloadsModel::StatusRole).toString();
            if (status == u"failed"_s) {
                finish(false, u"the download failed: %1"_s.arg(
                                  downloads.data(row, DownloadsModel::FailureRole).toString()));
            } else if (status == u"done"_s) {
                jobId_ = downloads.data(row, DownloadsModel::JobIdRole).toString();
                // The subtitle arrives a moment after the video.
                if (downloads.subtitleOf(jobId_).isEmpty()) {
                    return;
                }
                const QString file = downloads.fileOf(jobId_);
                if (file.isEmpty()) {
                    finish(false, u"the finished download has no file"_s);
                    return;
                }
                browseStep_ = 3;
                pages_.playback->start(
                    downloads.subjectOf(jobId_),
                    {{u"url"_s, file}, {u"subtitle"_s, downloads.subtitleOf(jobId_)}});
            }
        } else if (browseStep_ == 3 && pages_.player->position() > 1.0) {
            // The subtitle saved with it is the one on, not a preference's
            // or an add-on's choice made around it.
            const QString on = pages_.player->propertyString("current-tracks/sub/title");
            if (on != u"Downloaded"_s) {
                if (pages_.player->position() > 5.0) {
                    finish(false, u"the saved subtitle is not on (on: \"%1\")"_s.arg(on));
                }
                return;
            }
            pages_.playback->stop();
            const double size =
                downloads.data(downloads.index(0), DownloadsModel::SizeRole).toDouble();
            // HALO_SMOKE_KEEP leaves the download for a picture of the page.
            const bool keep = qEnvironmentVariableIsSet("HALO_SMOKE_KEEP");
            // The language preference was only for this check.
            pages_.data->settings.update({{u"preferredSubtitleLang"_s, QJsonValue::Null}},
                                         [](core::Result<std::monostate>) {});
            savedNote_ =
                u"saved %1 bytes with a subtitle, played it offline with that subtitle on, %2"_s
                    .arg(size)
                    .arg(keep ? u"kept it"_s : u"deleted it"_s);
            if (keep) {
                finish(true, savedNote_);
                return;
            }
            // The engine thread deletes it; the list empties when that is done.
            downloads.remove(jobId_);
            browseStep_ = 4;
        } else if (browseStep_ == 4 && downloads.rowCount() == 0) {
            finish(true, savedNote_);
        }
        return;
    }
    if (phase_ == u"restore"_s) {
        if (session_.showApp() && !session_.accountName().isEmpty()) {
            finish(true, u"as %1 without signing in"_s.arg(session_.accountName()));
        }
        return;
    }
    if (phase_ == u"signout"_s) {
        if (session_.showApp() && !submitted_) {
            submitted_ = true;
            session_.signOut();
        }
        if (submitted_ && !session_.showApp()) {
            finish(true, u"signed out"_s);
        } else if (!submitted_ && !session_.starting()) {
            finish(true, u"nobody was signed in"_s);
        }
        return;
    }
    if (phase_ == u"none"_s) {
        if (session_.showApp()) {
            finish(false, u"a session was restored"_s);
        } else if (!session_.starting() && elapsed_ > 2000) {
            finish(true, u"no saved session"_s);
        }
        return;
    }
    finish(false, u"unknown phase"_s);
}

}  // namespace halo::diagnostics

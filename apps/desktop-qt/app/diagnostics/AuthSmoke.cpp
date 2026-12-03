#include "diagnostics/AuthSmoke.h"

#include "auth/AppSession.h"
#include "auth/SignInController.h"
#include "data/CatalogPager.h"
#include "data/DetailModel.h"
#include "data/HomeModel.h"
#include "data/SourcesModel.h"

#include <QCoreApplication>
#include <QTextStream>

namespace halo::diagnostics {

using app::AppSession;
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
    QCoreApplication::exit(passed ? 0 : 1);
}

void AuthSmoke::poll() {
    elapsed_ += kTickMilliseconds;
    if (elapsed_ > kTimeoutMilliseconds) {
        finish(false, u"timed out"_s);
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

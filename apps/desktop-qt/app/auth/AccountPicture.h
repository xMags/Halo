#pragma once

#include "auth/AppSession.h"

#include <QByteArray>
#include <QFutureWatcher>
#include <QObject>
#include <QString>
#include <QUrl>
#include <QtQml/qqmlregistration.h>

#include <memory>

namespace halo::app {

/// The signed-in account's profile picture, as a file on this PC the pages
/// can draw at their own pixels (`ArtImage`, through `image://art`).
///
/// The server says whether there is a picture and names its version
/// (`Me.avatarVersion`, which changes exactly when the picture does). The
/// picture is fetched once per version and kept on disk under a name made
/// from the account and that version, so a restart, or the same picture
/// again, asks the network for nothing. The bytes come from the server and
/// are untrusted: they are kept only when they are a picture within bounds.
/// Only the current picture is kept, and none once the session is signed
/// out. GUI thread only; a fetched picture is checked on the global thread
/// pool, since checking it means decoding it.
class AccountPicture : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Created by the application")

    /// The picture's file address, or empty while there is none (no account,
    /// no picture, or it is still on its way).
    Q_PROPERTY(QUrl url READ url NOTIFY changed FINAL)

public:
    /// Larger downloads are not kept: no profile picture is this big.
    static constexpr qsizetype kMaximumBytes = 8LL * 1024 * 1024;
    /// Larger pictures are not kept either.
    static constexpr int kMaximumSide = 4096;

    /// `session` outlives this object. `directory` is where the picture is
    /// kept; it is made when first needed.
    AccountPicture(AppSession& session, QString directory, QObject* parent = nullptr);

    [[nodiscard]] QUrl url() const { return url_; }

    /// The file format of a picture in `bytes` (`png`, `jpeg`...) when it is
    /// one within bounds, else empty. Exposed for tests.
    [[nodiscard]] static QString pictureFormat(const QByteArray& bytes);

signals:
    void changed();

private:
    void onAccountChanged();
    /// The file for this account's picture of `version`, whatever its format.
    [[nodiscard]] QString baseNameFor(const QString& accountId, const QString& version) const;
    [[nodiscard]] QString findKept(const QString& baseName) const;
    /// Checks `bytes` on the thread pool, then keeps them if they are a
    /// picture and still the one wanted.
    void check(QByteArray bytes, const QString& baseName);
    void keep(const QByteArray& bytes, const QString& format, const QString& baseName);
    void show(const QString& path);
    /// Deletes every kept picture but `path`.
    void forgetOthers(const QString& path) const;

    AppSession& session_;
    QString directory_;
    QUrl url_;
    /// The picture being shown or fetched, so the same one is not asked twice.
    QString wanted_;
    /// Bumped on every account change, so a late answer is dropped.
    quint64 generation_ = 0;
    /// The picture being checked; replaced (and its answer dropped) by the
    /// next one.
    std::unique_ptr<QFutureWatcher<QString>> checking_;
};

}  // namespace halo::app

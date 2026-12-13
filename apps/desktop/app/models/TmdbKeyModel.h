#pragma once

#include "auth/UrlOpener.h"
#include "device/TmdbKeyStore.h"

#include <QObject>
#include <QString>
#include <QtQml/qqmlregistration.h>

namespace halo::app {

/// The People search row of Settings without an account: whether a TMDB key
/// is saved, saving a pasted one (TMDB is asked first) and removing it. The
/// key itself never reaches the page. GUI thread only.
class TmdbKeyModel final : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Created by the application")

    /// `loading`, `none`, `working` or `refused`.
    Q_PROPERTY(QString status READ status NOTIFY changed FINAL)
    /// A save is being checked with TMDB.
    Q_PROPERTY(bool busy READ busy NOTIFY changed FINAL)
    /// What the last save or removal came to, for the line under the row;
    /// empty for nothing to say.
    Q_PROPERTY(QString message READ message NOTIFY changed FINAL)
    Q_PROPERTY(bool messageIsError READ messageIsError NOTIFY changed FINAL)

public:
    /// Both outlive this object.
    TmdbKeyModel(core::device::TmdbKeyStore& store, core::UrlOpener& opener,
                 QObject* parent = nullptr);

    [[nodiscard]] QString status() const;
    [[nodiscard]] bool busy() const noexcept { return busy_; }
    [[nodiscard]] QString message() const;
    [[nodiscard]] bool messageIsError() const;

    Q_INVOKABLE void save(const QString& pasted);
    Q_INVOKABLE void remove();
    /// Opens TMDB's API page, where a free key is made.
    Q_INVOKABLE void openKeyPage();
    /// Forgets the last message, as when the field is edited.
    Q_INVOKABLE void clearMessage();

signals:
    void changed();

private:
    core::device::TmdbKeyStore& store_;
    core::UrlOpener& opener_;
    bool busy_ = false;
    QString message_;
    bool messageIsError_ = false;
};

}  // namespace halo::app

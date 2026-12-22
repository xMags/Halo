#pragma once

#include "mpv/MpvPlayer.h"
#include "rules/Chapters.h"

#include <QList>
#include <QObject>
#include <QString>
#include <QVariantList>
#include <QtQml/qqmlregistration.h>

namespace halo::app {

/// The chapters of the file that is playing, for the seek bar's marks, the
/// name over its preview and the Chapters menu. Read from mpv whenever its list or the file's
/// length changes, and cleaned by `core::usableChapters`. GUI thread only.
class PlayerChapters : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Created by the application")

    /// Each `{start, title}`, in order of time; empty when the file has fewer
    /// than two usable chapters.
    Q_PROPERTY(QVariantList chapters READ chapters NOTIFY changed FINAL)

public:
    explicit PlayerChapters(mpv::MpvPlayer& player, QObject* parent = nullptr);

    [[nodiscard]] QVariantList chapters() const { return chapters_; }

    /// The place in `chapters` of the one playing at `seconds`; -1 without
    /// chapters or before the first.
    Q_INVOKABLE int indexAt(double seconds) const;

    /// The name of the chapter playing at `seconds`; empty without chapters
    /// or before the first.
    Q_INVOKABLE QString titleAt(double seconds) const;

signals:
    void changed();

private:
    void reload();

    mpv::MpvPlayer& player_;
    QList<core::Chapter> list_;
    QVariantList chapters_;
};

}  // namespace halo::app

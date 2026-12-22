#pragma once

#include <QHash>
#include <QList>
#include <QObject>
#include <QString>
#include <QVariantMap>
#include <QtQml/qqmlregistration.h>

namespace halo::app {

/// Where the app is: a stack of screens under one rail section, and beside
/// it the sources sheet.
///
/// A screen is a map with a `name` (`home`, `search`, `library`, `history`,
/// `downloads`, `settings`, `detail`, `person`, `catalog`, `player`) and
/// that screen's own parameters. The stack's first screen is always a
/// section root, which is what the rail highlights.
///
/// Source selection is not a screen: it is a sheet that slides over whatever
/// opened it and leaves that screen in place. So it lives beside the stack:
/// closing it pops nothing, and playing from it pushes the player onto the
/// screen that opened it. Any move except `replace` dismisses the sheet,
/// because it describes one video and must not be stranded over another
/// screen.
///
/// GUI thread only.
class Navigator : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Created by the application")

    /// The screen on top of the stack.
    Q_PROPERTY(QVariantMap screen READ screen NOTIFY screenChanged FINAL)
    /// The name of the screen beneath it, which going back shows; empty at the root.
    Q_PROPERTY(QString below READ below NOTIFY screenChanged FINAL)
    /// The stack's root: drives the rail's highlight.
    Q_PROPERTY(QString section READ section NOTIFY screenChanged FINAL)
    /// False on a section root, where there is nowhere to go back to.
    Q_PROPERTY(bool canPop READ canPop NOTIFY screenChanged FINAL)
    Q_PROPERTY(int depth READ depth NOTIFY screenChanged FINAL)
    /// Which visit the top screen is: a screen pushed or swapped in is a new
    /// one, a screen Back returns to is the same one it was. A page whose
    /// screen comes back as the same visit keeps what it had loaded.
    Q_PROPERTY(int entry READ entry NOTIFY screenChanged FINAL)
    /// The sources sheet's subject; empty while it is closed.
    Q_PROPERTY(QVariantMap sheet READ sheet NOTIFY sheetChanged FINAL)
    Q_PROPERTY(bool sheetOpen READ sheetOpen NOTIFY sheetChanged FINAL)

public:
    explicit Navigator(QObject* parent = nullptr);

    [[nodiscard]] QVariantMap screen() const { return stack_.constLast(); }
    [[nodiscard]] QString section() const;
    [[nodiscard]] QString below() const {
        return canPop() ? stack_.at(stack_.size() - 2).value(QStringLiteral("name")).toString()
                        : QString();
    }
    [[nodiscard]] bool canPop() const noexcept { return stack_.size() > 1; }
    [[nodiscard]] int depth() const noexcept { return static_cast<int>(stack_.size()); }
    [[nodiscard]] int entry() const noexcept { return entries_.constLast(); }
    [[nodiscard]] QVariantMap sheet() const { return sheet_; }
    [[nodiscard]] bool sheetOpen() const noexcept { return !sheet_.isEmpty(); }

    /// Whether `name` is one of the rail's sections.
    [[nodiscard]] static bool isSection(const QString& name);

    /// Opens `screen` over the current one. A screen without a name is
    /// refused.
    Q_INVOKABLE void push(const QVariantMap& screen);
    /// Back to the screen underneath; nothing on a section root.
    Q_INVOKABLE void pop();
    /// Swaps the current screen without growing the stack (the player's
    /// handoff to the next episode). Keeps the sheet.
    Q_INVOKABLE void replace(const QVariantMap& screen);
    /// Jumps to a rail section, dropping every pushed screen. An unknown
    /// section is refused.
    Q_INVOKABLE void setRoot(const QString& section);
    /// Back to Home, as after signing in or out.
    Q_INVOKABLE void reset();
    /// Keeps `value` under `key` with the top screen's visit (a season
    /// picked, say), for when Back returns to it. Changes no screen.
    Q_INVOKABLE void keep(const QString& key, const QVariant& value);
    /// What the top screen's visit kept under `key`; invalid when nothing.
    [[nodiscard]] Q_INVOKABLE QVariant kept(const QString& key) const;
    Q_INVOKABLE void openSheet(const QVariantMap& subject);
    Q_INVOKABLE void closeSheet();
    /// A poster asked for its menu at (x, y) in the window; whoever draws
    /// the menu answers `titleMenuRequested`.
    Q_INVOKABLE void showTitleMenu(const QVariantMap& meta, qreal x, qreal y, bool keyboard) {
        emit titleMenuRequested(meta, x, y, keyboard);
    }

signals:
    void screenChanged();
    void sheetChanged();
    void titleMenuRequested(const QVariantMap& meta, qreal x, qreal y, bool keyboard);

private:
    void setStack(QList<QVariantMap> stack);
    [[nodiscard]] int nextEntry() noexcept { return ++lastEntry_; }

    QList<QVariantMap> stack_;
    /// The visit of each screen in `stack_`, and what each visit kept.
    QList<int> entries_;
    QHash<int, QVariantMap> kept_;
    int lastEntry_ = 0;
    QVariantMap sheet_;
};

}  // namespace halo::app

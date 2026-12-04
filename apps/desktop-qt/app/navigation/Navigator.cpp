#include "navigation/Navigator.h"

#include <QLatin1StringView>

#include <algorithm>
#include <array>
#include <utility>

namespace halo::app {

namespace {

using Qt::Literals::StringLiterals::operator""_L1;
using Qt::Literals::StringLiterals::operator""_s;

constexpr std::array kSections = {"home"_L1,      "search"_L1, "library"_L1, "history"_L1,
                                  "downloads"_L1, "addons"_L1, "settings"_L1};

QVariantMap rootScreen(const QString& section) {
    return {{u"name"_s, section}};
}

bool hasName(const QVariantMap& screen) {
    return !screen.value(u"name"_s).toString().isEmpty();
}

}  // namespace

Navigator::Navigator(QObject* parent) : QObject(parent), stack_{rootScreen(u"home"_s)} {}

QString Navigator::section() const {
    return stack_.constFirst().value(u"name"_s).toString();
}

bool Navigator::isSection(const QString& name) {
    return std::ranges::find(kSections, name) != kSections.end();
}

void Navigator::push(const QVariantMap& screen) {
    if (!hasName(screen)) {
        return;
    }
    closeSheet();
    QList<QVariantMap> next = stack_;
    next.append(screen);
    setStack(std::move(next));
}

void Navigator::pop() {
    closeSheet();
    if (!canPop()) {
        return;
    }
    QList<QVariantMap> next = stack_;
    next.removeLast();
    setStack(std::move(next));
}

void Navigator::replace(const QVariantMap& screen) {
    if (!hasName(screen)) {
        return;
    }
    QList<QVariantMap> next = stack_;
    next.last() = screen;
    setStack(std::move(next));
}

void Navigator::setRoot(const QString& section) {
    if (!isSection(section)) {
        return;
    }
    closeSheet();
    setStack({rootScreen(section)});
}

void Navigator::reset() {
    setRoot(u"home"_s);
}

void Navigator::openSheet(const QVariantMap& subject) {
    if (subject.isEmpty()) {
        closeSheet();
        return;
    }
    sheet_ = subject;
    emit sheetChanged();
}

void Navigator::closeSheet() {
    if (sheet_.isEmpty()) {
        return;
    }
    sheet_.clear();
    emit sheetChanged();
}

void Navigator::setStack(QList<QVariantMap> stack) {
    stack_ = std::move(stack);
    emit screenChanged();
}

}  // namespace halo::app

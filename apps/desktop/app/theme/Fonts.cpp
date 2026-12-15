#include "theme/Fonts.h"

#include <QFontDatabase>
#include <QLoggingCategory>

namespace halo::app {

namespace {

Q_LOGGING_CATEGORY(lcFonts, "halo.fonts")

/// Registers one bundled face and returns its family, or an empty string.
QString addBundledFont(const QString& resourcePath) {
    const int id = QFontDatabase::addApplicationFont(resourcePath);
    const QStringList families =
        id < 0 ? QStringList() : QFontDatabase::applicationFontFamilies(id);
    if (families.isEmpty()) {
        qCWarning(lcFonts) << "could not load bundled font" << resourcePath;
        return {};
    }
    return families.constFirst();
}

#if defined(Q_OS_WIN)
/// The first of `candidates` that is installed, or an empty string.
QString firstInstalled(std::initializer_list<QLatin1StringView> candidates) {
    const QStringList installed = QFontDatabase::families();
    for (const QLatin1StringView candidate : candidates) {
        if (installed.contains(candidate)) {
            return candidate;
        }
    }
    return {};
}
#endif

}  // namespace

FontFamilies loadFontFamilies() {
    FontFamilies families;

    const QString mono = addBundledFont(QStringLiteral(":/halo/fonts/JetBrainsMono-Regular.ttf"));
    // The real heavier faces, made from the variable font the Tauri app
    // bundles, so a bold kicker is drawn and never synthesized. They join the
    // Regular face's family; their own names are not needed.
    for (const QLatin1StringView weight :
         {QLatin1StringView("Medium"), QLatin1StringView("SemiBold"), QLatin1StringView("Bold"),
          QLatin1StringView("ExtraBold")}) {
        static_cast<void>(
            addBundledFont(QStringLiteral(":/halo/fonts/JetBrainsMono-%1.ttf").arg(weight)));
    }
    families.mono =
        mono.isEmpty() ? QFontDatabase::systemFont(QFontDatabase::FixedFont).family() : mono;

#if defined(Q_OS_WIN)
    using Qt::Literals::StringLiterals::operator""_L1;
    families.sans =
        firstInstalled({"Segoe UI Variable Text"_L1, "Segoe UI Variable"_L1, "Segoe UI"_L1});
    families.display =
        firstInstalled({"Segoe UI Variable Display"_L1, "Segoe UI Variable"_L1, "Segoe UI"_L1});
    families.icons = firstInstalled({"Segoe Fluent Icons"_L1, "Segoe MDL2 Assets"_L1});
#endif

    if (families.sans.isEmpty()) {
        const QString inter = addBundledFont(QStringLiteral(":/halo/fonts/Inter-Regular.otf"));
        // Every weight the interface asks for, as a real face (Inter 4.1's
        // static fonts), so Medium and SemiBold are neither drawn Regular or
        // Bold nor synthesized. They join the Regular face's family; their
        // own names are not needed.
        for (const QLatin1StringView weight :
             {QLatin1StringView("Medium"), QLatin1StringView("SemiBold"),
              QLatin1StringView("Bold"), QLatin1StringView("ExtraBold")}) {
            static_cast<void>(
                addBundledFont(QStringLiteral(":/halo/fonts/Inter-%1.otf").arg(weight)));
        }
        families.sans = inter.isEmpty()
                            ? QFontDatabase::systemFont(QFontDatabase::GeneralFont).family()
                            : inter;
    }
    if (families.display.isEmpty()) {
        families.display = families.sans;
    }
    return families;
}

}  // namespace halo::app

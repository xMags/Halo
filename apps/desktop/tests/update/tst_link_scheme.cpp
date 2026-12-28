#include "update/LinkScheme.h"

#include <QCoreApplication>
#include <QSettings>
#include <QTest>

using halo::platform::registerLinkScheme;
using halo::platform::removeLinkScheme;
using Qt::Literals::StringLiterals::operator""_s;

/// Over a registry folder of its own, never the person's link handlers.
class LinkSchemeTest : public QObject {
    Q_OBJECT

private:
    const QString root_ = uR"(HKEY_CURRENT_USER\Software\Halo tests)"_s;
    const QString handlers_ = root_ + u"\\links-%1"_s.arg(QCoreApplication::applicationPid());

    [[nodiscard]] QString read(const QString& name) const {
        return QSettings(handlers_ + u"\\halo"_s, QSettings::NativeFormat).value(name).toString();
    }

private slots:
    void cleanupTestCase() { QSettings(handlers_, QSettings::NativeFormat).clear(); }

    void linksStartTheAppWithTheLinkAsOneArgument() {
        registerLinkScheme(u"C:/Program Files/Halo/HaloPlayer.exe"_s, handlers_);
        QCOMPARE(read(u"shell/open/command/Default"_s),
                 uR"("C:\Program Files\Halo\HaloPlayer.exe" "--link=%1")"_s);
        const QSettings scheme(handlers_ + u"\\halo"_s, QSettings::NativeFormat);
        QVERIFY(scheme.contains(u"URL Protocol"_s));
    }

    void aCopyElsewhereTakesTheLinksOver() {
        registerLinkScheme(u"C:/One/HaloPlayer.exe"_s, handlers_);
        registerLinkScheme(u"C:/Two/HaloPlayer.exe"_s, handlers_);
        QVERIFY(read(u"shell/open/command/Default"_s).contains(uR"(C:\Two\)"_s));
    }

    void uninstallingLeavesNothing() {
        registerLinkScheme(u"C:/One/HaloPlayer.exe"_s, handlers_);
        removeLinkScheme(handlers_);
        const QSettings registered(handlers_, QSettings::NativeFormat);
        QVERIFY(!registered.childGroups().contains(u"halo"_s));
    }
};

QTEST_GUILESS_MAIN(LinkSchemeTest)
#include "tst_link_scheme.moc"

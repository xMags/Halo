#include "update/OldInstall.h"

#include <QTest>

using halo::platform::oldInstallFrom;
using halo::platform::UninstallEntry;

namespace {

/// The entry the retired app's installer wrote, as read on a PC that has it.
UninstallEntry retiredApp() {
    return {QStringLiteral("Halo"), QStringLiteral("1.1.0"), QStringLiteral("halo-desktop.exe"),
            QStringLiteral(R"("C:\Program Files\Halo\uninstall.exe")")};
}

}  // namespace

// Only the retired Halo app's own uninstall entry is taken for it, and only
// a plain program path is ever started from it.
class OldInstallTest : public QObject {
    Q_OBJECT

private slots:
    void theRetiredAppIsFound() {
        const auto install = oldInstallFrom(retiredApp());
        QVERIFY(install.has_value());
        QCOMPARE(install->version, QStringLiteral("1.1.0"));
        QCOMPARE(install->uninstaller, QStringLiteral("C:/Program Files/Halo/uninstall.exe"));
    }

    void anUnquotedPathIsTakenToo() {
        UninstallEntry entry = retiredApp();
        entry.uninstallString = QStringLiteral(R"(C:\Program Files\Halo\uninstall.exe)");
        QVERIFY(oldInstallFrom(entry).has_value());
    }

    void anotherProgramIsNot() {
        UninstallEntry renamed = retiredApp();
        renamed.displayName = QStringLiteral("Halo Infinite");
        QVERIFY(!oldInstallFrom(renamed).has_value());

        UninstallEntry otherBinary = retiredApp();
        otherBinary.mainBinaryName = QStringLiteral("halo-preview.exe");
        QVERIFY(!oldInstallFrom(otherBinary).has_value());

        UninstallEntry noBinary = retiredApp();
        noBinary.mainBinaryName.clear();
        QVERIFY(!oldInstallFrom(noBinary).has_value());
    }

    void onlyAPlainProgramPathIsStarted() {
        UninstallEntry withArguments = retiredApp();
        withArguments.uninstallString =
            QStringLiteral(R"("C:\Program Files\Halo\uninstall.exe" /S)");
        QVERIFY(!oldInstallFrom(withArguments).has_value());

        UninstallEntry relative = retiredApp();
        relative.uninstallString = QStringLiteral("uninstall.exe");
        QVERIFY(!oldInstallFrom(relative).has_value());

        UninstallEntry notAProgram = retiredApp();
        notAProgram.uninstallString = QStringLiteral(R"(C:\Program Files\Halo\uninstall.bat)");
        QVERIFY(!oldInstallFrom(notAProgram).has_value());

        UninstallEntry empty = retiredApp();
        empty.uninstallString.clear();
        QVERIFY(!oldInstallFrom(empty).has_value());
    }
};

QTEST_GUILESS_MAIN(OldInstallTest)
#include "tst_old_install.moc"

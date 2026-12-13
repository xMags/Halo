#include "error/Error.h"

#include <QTest>

namespace {

halo::core::Result<int> half(int value) {
    if (value % 2 != 0) {
        return std::unexpected(
            halo::core::Error{halo::core::ErrorKind::InvalidResponse, QStringLiteral("odd value")});
    }
    return value / 2;
}

}  // namespace

class ErrorTest : public QObject {
    Q_OBJECT

private slots:
    void resultCarriesValueOrError() {
        QCOMPARE(half(8).value(), 4);

        const halo::core::Result<int> failed = half(7);
        QVERIFY(!failed.has_value());
        QCOMPARE(failed.error().kind, halo::core::ErrorKind::InvalidResponse);
    }

    void describeNamesTheKind() {
        const halo::core::Error error{halo::core::ErrorKind::Network,
                                      QStringLiteral("connection refused")};
        QCOMPARE(halo::core::describe(error), QStringLiteral("network: connection refused"));
    }

    void everyKindHasAName() {
        using halo::core::ErrorKind;
        for (const ErrorKind kind :
             {ErrorKind::Network, ErrorKind::Unauthorized, ErrorKind::ServerStatus,
              ErrorKind::InvalidResponse, ErrorKind::Cancelled, ErrorKind::Storage,
              ErrorKind::Unsupported}) {
            QVERIFY(halo::core::errorKindName(kind) != QStringView(u"unknown"));
        }
    }
};

QTEST_APPLESS_MAIN(ErrorTest)
#include "tst_error.moc"

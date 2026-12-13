#pragma once

#include <QLocalServer>
#include <QObject>
#include <QString>

namespace halo::platform {

/// How a second launch hands over to the running Halo: the running one
/// listens on a local socket, and the second launch connects and goes away.
/// The running one then brings its window forward.
class ActivationServer : public QObject {
    Q_OBJECT

public:
    explicit ActivationServer(QString name, QObject* parent = nullptr);

    /// Starts listening. False when the name cannot be taken.
    [[nodiscard]] bool listen();

    /// Tells the Halo listening on `name` to come forward. False when none
    /// answers within `timeoutMilliseconds`.
    [[nodiscard]] static bool notify(const QString& name, int timeoutMilliseconds = 1500);

signals:
    /// Another launch asked for this one to be shown.
    void activationRequested();

private:
    QString name_;
    QLocalServer server_;
};

}  // namespace halo::platform

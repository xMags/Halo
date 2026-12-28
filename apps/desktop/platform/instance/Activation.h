#pragma once

#include <QLocalServer>
#include <QObject>
#include <QString>

class QLocalSocket;

namespace halo::platform {

/// How a second launch hands over to the running Halo: the running one
/// listens on a local socket, and the second launch connects, says which link
/// it was started with (if any) and goes away. The running one then brings
/// its window forward and follows the link.
class ActivationServer : public QObject {
    Q_OBJECT

public:
    /// The longest message taken from another launch; the rest is dropped.
    static constexpr qint64 kLongestMessage = 4096;

    explicit ActivationServer(QString name, QObject* parent = nullptr);

    /// Starts listening. False when the name cannot be taken.
    [[nodiscard]] bool listen();

    /// Tells the Halo listening on `name` to come forward, and to follow
    /// `link` unless it is empty. False when none answers within
    /// `timeoutMilliseconds`.
    [[nodiscard]] static bool notify(const QString& name, const QString& link = {},
                                     int timeoutMilliseconds = 1500);

signals:
    /// Another launch asked for this one to be shown. `link` is what it was
    /// started with: empty for none, and unchecked text from outside.
    void activationRequested(const QString& link);

private:
    /// Reads what the other launch says until it goes, then announces it.
    void hear(QLocalSocket* socket);

    QString name_;
    QLocalServer server_;
};

}  // namespace halo::platform

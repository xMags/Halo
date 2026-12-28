#include "instance/Activation.h"

#include <QByteArray>
#include <QLocalSocket>

#include <memory>

#ifdef Q_OS_WIN
#include <qt_windows.h>
#endif

namespace halo::platform {

ActivationServer::ActivationServer(QString name, QObject* parent)
    : QObject(parent), name_(std::move(name)) {
    server_.setSocketOptions(QLocalServer::UserAccessOption);
    connect(&server_, &QLocalServer::newConnection, this, [this] {
        while (QLocalSocket* const socket = server_.nextPendingConnection()) {
            hear(socket);
        }
    });
}

bool ActivationServer::listen() {
    // A name left by a process that crashed would refuse the new listener.
    QLocalServer::removeServer(name_);
    return server_.listen(name_);
}

void ActivationServer::hear(QLocalSocket* socket) {
    const auto message = std::make_shared<QByteArray>();
    const auto read = [socket, message] {
        const QByteArray heard = socket->readAll();
        message->append(heard.left(kLongestMessage - message->size()));
    };
    const auto finish = [this, socket, read, message] {
        read();
        socket->deleteLater();
        emit activationRequested(QString::fromUtf8(*message));
    };

    connect(socket, &QLocalSocket::readyRead, this, read);
    if (socket->state() == QLocalSocket::UnconnectedState) {
        finish();
        return;
    }
    connect(socket, &QLocalSocket::disconnected, this, finish);
}

bool ActivationServer::notify(const QString& name, const QString& link, int timeoutMilliseconds) {
#ifdef Q_OS_WIN
    // This launch was just started by the person, so it may take the
    // foreground; handed on, the running app may come forward instead of
    // only flashing its taskbar button. Which process that is is not known
    // here, hence any.
    AllowSetForegroundWindow(ASFW_ANY);
#endif
    QLocalSocket socket;
    socket.connectToServer(name);
    if (!socket.waitForConnected(timeoutMilliseconds)) {
        return false;
    }
    socket.write(link.toUtf8());
    bool sent = true;
    while (sent && socket.bytesToWrite() > 0) {
        sent = socket.waitForBytesWritten(timeoutMilliseconds);
    }
    socket.disconnectFromServer();
    return sent;
}

}  // namespace halo::platform

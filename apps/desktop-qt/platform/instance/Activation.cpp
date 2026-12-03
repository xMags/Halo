#include "instance/Activation.h"

#include <QLocalSocket>

namespace halo::platform {

ActivationServer::ActivationServer(QString name, QObject* parent)
    : QObject(parent), name_(std::move(name)) {
    server_.setSocketOptions(QLocalServer::UserAccessOption);
    connect(&server_, &QLocalServer::newConnection, this, [this] {
        while (QLocalSocket* const socket = server_.nextPendingConnection()) {
            connect(socket, &QLocalSocket::disconnected, socket, &QObject::deleteLater);
            // Nothing is read: the connection itself is the request.
            socket->disconnectFromServer();
            emit activationRequested();
        }
    });
}

bool ActivationServer::listen() {
    // A name left by a process that crashed would refuse the new listener.
    QLocalServer::removeServer(name_);
    return server_.listen(name_);
}

bool ActivationServer::notify(const QString& name, int timeoutMilliseconds) {
    QLocalSocket socket;
    socket.connectToServer(name);
    const bool connected = socket.waitForConnected(timeoutMilliseconds);
    socket.abort();
    return connected;
}

}  // namespace halo::platform

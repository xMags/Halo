#include "discord/IpcTransport.h"

#include <QCoreApplication>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStandardPaths>

namespace halo::core::discord {

namespace {

using Qt::Literals::StringLiterals::operator""_s;

constexpr quint32 kOpHandshake = 0;
constexpr quint32 kOpFrame = 1;
constexpr quint32 kOpPing = 3;
constexpr quint32 kOpPong = 4;

quint32 readLe(const QByteArray& bytes, qsizetype at) {
    quint32 value = 0;
    for (int index = 3; index >= 0; --index) {
        value = (value << 8) | static_cast<quint8>(bytes.at(at + index));
    }
    return value;
}

void appendLe(QByteArray& bytes, quint32 value) {
    for (int index = 0; index < 4; ++index) {
        bytes.append(static_cast<char>((value >> (8 * index)) & 0xFF));
    }
}

}  // namespace

QString IpcTransport::defaultPrefix() {
#ifdef Q_OS_WIN
    return u"discord-ipc-"_s;
#else
    QString folder = qEnvironmentVariable("XDG_RUNTIME_DIR");
    if (folder.isEmpty()) {
        folder = QStandardPaths::writableLocation(QStandardPaths::TempLocation);
    }
    return folder + u"/discord-ipc-"_s;
#endif
}

IpcTransport::IpcTransport(QString prefix, QObject* parent)
    : QObject(parent), prefix_(std::move(prefix)) {
    timeout_.setSingleShot(true);
    timeout_.setInterval(kResponseTimeoutMs);
    connect(&timeout_, &QTimer::timeout, this, &IpcTransport::onTimeout);
}

IpcTransport::~IpcTransport() {
    if (socket_) {
        socket_->disconnect(this);
        socket_->abort();
    }
}

void IpcTransport::dropConnection() {
    timeout_.stop();
    if (socket_) {
        socket_->disconnect(this);
        socket_->abort();
        // It may be inside one of its own signals right now.
        socket_.release()->deleteLater();
    }
    connectedApplication_.clear();
    buffer_.clear();
}

void IpcTransport::send(const QString& applicationId, const QString& payload,
                        std::function<void(bool)> done) {
    // One command at a time: the service waits for the answer before the next.
    job_ = Job{applicationId, payload, std::move(done)};
    fallbackTried_ = false;
    if (socket_ && socket_->state() == QLocalSocket::ConnectedState &&
        connectedApplication_ == applicationId) {
        sendCommand();
        return;
    }
    dropConnection();
    tryPipe(0);
}

void IpcTransport::tryPipe(int index) {
    if (index >= kPipeAttempts) {
        finish(false);
        return;
    }
    pipeIndex_ = index;
    phase_ = Phase::Connecting;
    buffer_.clear();
    if (socket_) {
        socket_->disconnect(this);
        socket_->abort();
        socket_.release()->deleteLater();
    }
    socket_ = std::make_unique<QLocalSocket>();
    connect(socket_.get(), &QLocalSocket::connected, this, &IpcTransport::onConnected);
    connect(socket_.get(), &QLocalSocket::readyRead, this, &IpcTransport::onReadyRead);
    connect(socket_.get(), &QLocalSocket::errorOccurred, this, &IpcTransport::onSocketFailed);
    timeout_.start();
    socket_->connectToServer(prefix_ + QString::number(index));
}

void IpcTransport::onConnected() {
    if (phase_ != Phase::Connecting || !job_.has_value()) {
        return;
    }
    phase_ = Phase::Handshake;
    const QJsonObject handshake{{u"v"_s, 1}, {u"client_id"_s, job_->applicationId}};
    writeFrame(kOpHandshake, QJsonDocument(handshake).toJson(QJsonDocument::Compact));
    timeout_.start();
}

void IpcTransport::writeFrame(quint32 opcode, const QByteArray& payload) {
    if (!socket_) {
        return;
    }
    QByteArray frame;
    appendLe(frame, opcode);
    appendLe(frame, static_cast<quint32>(payload.size()));
    frame.append(payload);
    socket_->write(frame);
}

void IpcTransport::sendCommand() {
    phase_ = Phase::Command;
    writeFrame(kOpFrame, job_->payload.toUtf8());
    timeout_.start();
}

void IpcTransport::onReadyRead() {
    if (!socket_) {
        return;
    }
    buffer_.append(socket_->readAll());
    while (buffer_.size() >= 8 && phase_ != Phase::Idle) {
        const quint32 opcode = readLe(buffer_, 0);
        const quint32 length = readLe(buffer_, 4);
        if (length > kMaximumFrameBytes) {
            onSocketFailed();
            return;
        }
        if (buffer_.size() < 8 + static_cast<qsizetype>(length)) {
            return;
        }
        const QByteArray payload = buffer_.mid(8, static_cast<qsizetype>(length));
        buffer_.remove(0, 8 + static_cast<qsizetype>(length));
        handleFrame(opcode, payload);
    }
}

void IpcTransport::handleFrame(quint32 opcode, const QByteArray& payload) {
    if (opcode == kOpPing) {
        writeFrame(kOpPong, payload);
        return;
    }
    if (opcode != kOpFrame || !job_.has_value()) {
        onSocketFailed();
        return;
    }
    const QJsonDocument response = QJsonDocument::fromJson(payload);
    if (!response.isObject()) {
        onSocketFailed();
        return;
    }
    const bool refused = response.object().value(u"evt"_s).toString() == u"ERROR"_s;
    switch (phase_) {
    case Phase::Handshake:
        if (refused) {
            // This pipe's Discord did not take the handshake: try the next.
            tryPipe(pipeIndex_ + 1);
            return;
        }
        connectedApplication_ = job_->applicationId;
        sendCommand();
        return;
    case Phase::Command:
        if (!refused) {
            finish(true);
            return;
        }
        // Discord refused the command, most often because it could not
        // fetch the poster: retry with the Halo artwork, then with none.
        if (!fallbackTried_) {
            const QString fallback =
                withFallbackArtwork(job_->payload, QCoreApplication::applicationPid());
            if (!fallback.isEmpty()) {
                fallbackTried_ = true;
                phase_ = Phase::Fallback;
                writeFrame(kOpFrame, fallback.toUtf8());
                timeout_.start();
                return;
            }
        }
        finish(false);
        return;
    case Phase::Fallback:
        finish(!refused);
        return;
    case Phase::Idle:
    case Phase::Connecting:
        break;
    }
}

void IpcTransport::onSocketFailed() {
    if (phase_ == Phase::Connecting) {
        // No Discord on this pipe: the next one. The socket may report this
        // from inside `connectToServer`, so the next attempt waits its turn.
        const int failed = pipeIndex_;
        QMetaObject::invokeMethod(
            this,
            [this, failed] {
                if (phase_ == Phase::Connecting && pipeIndex_ == failed) {
                    tryPipe(failed + 1);
                }
            },
            Qt::QueuedConnection);
        return;
    }
    finish(false);
}

void IpcTransport::onTimeout() {
    onSocketFailed();
}

void IpcTransport::finish(bool delivered) {
    timeout_.stop();
    phase_ = Phase::Idle;
    if (!delivered) {
        dropConnection();
    }
    if (!job_.has_value()) {
        return;
    }
    const auto done = std::move(job_->done);
    job_.reset();
    if (done) {
        done(delivered);
    }
}

}  // namespace halo::core::discord

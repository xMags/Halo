#pragma once

#include "discord/PresenceService.h"

#include <QByteArray>
#include <QLocalSocket>
#include <QObject>
#include <QTimer>

#include <memory>
#include <optional>

namespace halo::core::discord {

/// Discord's IPC protocol over its local pipe (a named pipe on Windows, a
/// Unix socket elsewhere): 8-byte little-endian headers (opcode, length),
/// then JSON. Discord listens on `discord-ipc-0` through `-9`, one per
/// running client; the first that answers the handshake is used. Every wait
/// is bounded, so a hung Discord cannot stall the service for good. GUI
/// thread only.
class IpcTransport final : public QObject, public PresenceTransport {
    Q_OBJECT

public:
    static constexpr int kPipeAttempts = 10;
    static constexpr int kResponseTimeoutMs = 2000;
    static constexpr quint32 kMaximumFrameBytes = 1024 * 1024;

    /// The place Discord's pipes live: a name prefix on Windows, a path
    /// prefix under the runtime folder elsewhere.
    [[nodiscard]] static QString defaultPrefix();

    /// `prefix` is followed by 0 to 9; tests give their own.
    explicit IpcTransport(QString prefix = defaultPrefix(), QObject* parent = nullptr);
    ~IpcTransport() override;

    void send(const QString& applicationId, const QString& payload,
              std::function<void(bool)> done) override;

private:
    enum class Phase { Idle, Connecting, Handshake, Command, Fallback };

    struct Job {
        QString applicationId;
        QString payload;
        std::function<void(bool)> done;
    };

    void tryPipe(int index);
    void onConnected();
    void onReadyRead();
    void onSocketFailed();
    void onTimeout();
    void handleFrame(quint32 opcode, const QByteArray& payload);
    void writeFrame(quint32 opcode, const QByteArray& payload);
    void sendCommand();
    void finish(bool delivered);
    void dropConnection();

    QString prefix_;
    std::unique_ptr<QLocalSocket> socket_;
    QTimer timeout_;
    QByteArray buffer_;
    /// The application the open connection was made for.
    QString connectedApplication_;
    std::optional<Job> job_;
    Phase phase_ = Phase::Idle;
    int pipeIndex_ = 0;
    bool fallbackTried_ = false;
};

}  // namespace halo::core::discord

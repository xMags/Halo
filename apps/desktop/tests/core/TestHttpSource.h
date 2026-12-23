#pragma once

#include <QByteArray>
#include <QHash>
#include <QObject>
#include <QPointer>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTimer>

#include <algorithm>
#include <functional>
#include <vector>

namespace halo::testing {

/// A small HTTP server on loopback for the download tests: it serves one
/// file with byte ranges, can refuse ranges, change its validator, answer
/// with a status or a redirect, send slowly, or drop the connection.
class TestHttpSource final : public QObject {
public:
    struct Seen {
        QByteArray path;
        QByteArray range;
        QByteArray ifRange;
        QHash<QByteArray, QByteArray> headers;
    };

    QByteArray body;
    QByteArray etag = "\"v1\"";
    bool supportRanges = true;
    /// Send `Content-Length`; without it a whole-file answer ends at the close.
    bool statesLength = true;
    /// Answer every request with its headers and then never send the body,
    /// keeping the connection open, as a source that hangs would.
    bool silentBodies = false;
    /// Serve a range even when `If-Range` names another validator, as a
    /// source that ignores the header would.
    bool ignoreIfRange = false;
    /// Bytes sent per tick and the pause between ticks; 0 sends everything at once.
    int chunk = 0;
    int tickMs = 5;
    /// Statuses to answer the next requests with, before serving the file.
    std::vector<int> statuses;
    /// A path that redirects to `redirectTo`.
    QByteArray redirectPath;
    QByteArray redirectTo;
    /// Cut the connection after this many body bytes (once), 0 for never.
    qint64 dropAfter = 0;
    /// Cut every response after this many body bytes, 0 for never.
    qint64 dropEvery = 0;
    std::vector<Seen> seen;
    /// Sent as `Retry-After` with each of `statuses` when set.
    QByteArray retryAfter;
    /// How many requests are answered normally before `statuses` applies.
    int passFirst = 0;
    /// Accept requests and never answer the first `silentRequests` of them.
    int silentRequests = 0;
    /// Serve the request of this number, counted from 1, only after `heldMs`;
    /// 0 for none.
    int heldRequest = 0;
    int heldMs = 0;
    /// Stop sending after this many body bytes of a response but keep the
    /// connection open (once); 0 for never.
    qint64 stallAfter = 0;
    /// Ranged answers that start past the first byte come from a different
    /// object under the same validator (every byte inverted), as a CDN
    /// serving two versions of a file would.
    bool inconsistentRanges = false;
    /// Most connections open at the same time, and how many are open now.
    int peakLive = 0;
    int live = 0;

    explicit TestHttpSource(QObject* parent = nullptr) : QObject(parent) {
        connect(&server_, &QTcpServer::newConnection, this, [this] {
            while (QTcpSocket* const socket = server_.nextPendingConnection()) {
                socket->setParent(this);
                peakLive = std::max(peakLive, ++live);
                connect(socket, &QTcpSocket::readyRead, this, [this, socket] { read(socket); });
                connect(socket, &QTcpSocket::disconnected, this, [this] { --live; });
                connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
            }
        });
    }

    bool listen() { return server_.listen(QHostAddress::LocalHost, 0); }
    [[nodiscard]] quint16 port() const { return server_.serverPort(); }
    [[nodiscard]] QString url(const QString& path = QStringLiteral("/video.mkv")) const {
        return QStringLiteral("http://127.0.0.1:%1%2").arg(port()).arg(path);
    }

private:
    void read(QTcpSocket* socket) {
        const QByteArray request = socket->peek(socket->bytesAvailable());
        if (!request.contains("\r\n\r\n")) {
            return;
        }
        socket->readAll();
        Seen entry;
        const QList<QByteArray> lines = request.split('\n');
        entry.path = lines.value(0).split(' ').value(1);
        for (const QByteArray& line : lines.mid(1)) {
            const qsizetype colon = line.indexOf(':');
            if (colon > 0) {
                entry.headers.insert(line.left(colon).toLower(), line.mid(colon + 1).trimmed());
            }
        }
        entry.range = entry.headers.value("range");
        entry.ifRange = entry.headers.value("if-range");
        seen.push_back(entry);

        if (silentRequests > 0) {
            --silentRequests;
            return;
        }
        if (!statuses.empty() && static_cast<int>(seen.size()) > passFirst) {
            const int status = statuses.front();
            statuses.erase(statuses.begin());
            const QByteArray wait =
                retryAfter.isEmpty() ? QByteArray() : "Retry-After: " + retryAfter + "\r\n";
            socket->write("HTTP/1.1 " + QByteArray::number(status) + " X\r\n" + wait +
                          "Content-Length: 0\r\nConnection: close\r\n\r\n");
            socket->disconnectFromHost();
            return;
        }
        if (!redirectPath.isEmpty() && entry.path == redirectPath) {
            socket->write("HTTP/1.1 302 Found\r\nLocation: " + redirectTo +
                          "\r\nContent-Length: 0\r\nConnection: close\r\n\r\n");
            socket->disconnectFromHost();
            return;
        }
        qint64 from = 0;
        qint64 to = body.size() - 1;
        bool partial = false;
        const bool rangeAllowed = ignoreIfRange || entry.ifRange.isEmpty() || entry.ifRange == etag;
        if (supportRanges && rangeAllowed && entry.range.startsWith("bytes=")) {
            const QList<QByteArray> bounds = entry.range.mid(6).split('-');
            from = bounds.value(0).toLongLong();
            if (!bounds.value(1).isEmpty()) {
                to = std::min<qint64>(bounds.value(1).toLongLong(), body.size() - 1);
            }
            partial = true;
        }
        QByteArray slice = body.mid(from, to - from + 1);
        if (inconsistentRanges && partial && from > 0) {
            for (char& byte : slice) {
                byte = static_cast<char>(~static_cast<unsigned char>(byte));
            }
        }
        QByteArray head = partial ? "HTTP/1.1 206 Partial Content\r\n" : "HTTP/1.1 200 OK\r\n";
        if (partial) {
            head += "Content-Range: bytes " + QByteArray::number(from) + "-" +
                    QByteArray::number(to) + "/" + QByteArray::number(body.size()) + "\r\n";
        }
        if (statesLength || partial) {
            head += "Content-Length: " + QByteArray::number(slice.size()) + "\r\n";
        }
        head += "Accept-Ranges: bytes\r\n";
        if (!etag.isEmpty()) {
            head += "ETag: " + etag + "\r\n";
        }
        head += "Connection: close\r\n\r\n";
        if (static_cast<int>(seen.size()) == heldRequest) {
            QTimer::singleShot(heldMs, socket, [this, socket, head, slice] {
                socket->write(head);
                send(socket, slice);
            });
            return;
        }
        socket->write(head);
        send(socket, slice);
    }

    void send(QTcpSocket* socket, QByteArray slice) {
        if (silentBodies) {
            return;
        }
        if (chunk <= 0 && dropAfter == 0 && dropEvery == 0 && stallAfter == 0) {
            socket->write(slice);
            socket->disconnectFromHost();
            return;
        }
        auto offset = std::make_shared<qint64>(0);
        auto dropped = std::make_shared<bool>(false);
        auto* const timer = new QTimer(socket);  // NOLINT(cppcoreguidelines-owning-memory)
        timer->setInterval(tickMs);
        QPointer<QTcpSocket> guard(socket);
        connect(timer, &QTimer::timeout, socket, [this, timer, guard, slice, offset, dropped] {
            if (guard.isNull()) {
                return;
            }
            const qint64 step = chunk > 0 ? chunk : slice.size();
            guard->write(slice.mid(*offset, step));
            *offset += step;
            if (stallAfter > 0 && *offset >= stallAfter) {
                stallAfter = 0;
                timer->stop();
                return;
            }
            if (dropAfter > 0 && *offset >= dropAfter && !*dropped) {
                *dropped = true;
                dropAfter = 0;
                // A clean close after a short body: the data already sent reaches the client.
                guard->disconnectFromHost();
                timer->stop();
                return;
            }
            if (dropEvery > 0 && *offset >= dropEvery && *offset < slice.size()) {
                guard->disconnectFromHost();
                timer->stop();
                return;
            }
            if (*offset >= slice.size()) {
                timer->stop();
                guard->disconnectFromHost();
            }
        });
        timer->start();
    }

    QTcpServer server_;
};

}  // namespace halo::testing

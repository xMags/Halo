#include "net/CrossHostRequest.h"
#include "net/NetworkTransport.h"

#include <QTcpServer>
#include <QTcpSocket>
#include <QTest>
#include <QTimer>

using namespace halo::core;
using Qt::Literals::StringLiterals::operator""_s;

namespace {

/// A tiny HTTP server on loopback, answering by path, for the real transport.
class TestServer final : public QObject {
public:
    TestServer() {
        QObject::connect(&server_, &QTcpServer::newConnection, this, [this] {
            while (QTcpSocket* const socket = server_.nextPendingConnection()) {
                connect(socket, &QTcpSocket::readyRead, socket, [this, socket] { answer(socket); });
                connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
            }
        });
    }

    bool listen() { return server_.listen(QHostAddress::LocalHost, 0); }
    QString url(const QString& path) const {
        return u"http://127.0.0.1:%1%2"_s.arg(server_.serverPort()).arg(path);
    }
    QByteArray lastRequest;
    /// Where `/elsewhere` redirects to.
    QString elsewhere;

private:
    void answer(QTcpSocket* socket) {
        if (!socket->canReadLine()) {
            return;
        }
        lastRequest = socket->readAll();
        const QString path = QString::fromLatin1(lastRequest.split(' ').value(1));
        if (path == u"/hang"_s) {
            return;
        }
        if (path == u"/trickle"_s) {
            // A byte every 50 ms: the transfer never stalls, and never ends soon.
            socket->write("HTTP/1.1 200 OK\r\nContent-Length: 400\r\nConnection: close\r\n\r\n");
            auto* const timer = new QTimer(socket);  // NOLINT(cppcoreguidelines-owning-memory)
            connect(timer, &QTimer::timeout, socket, [socket] { socket->write("x"); });
            timer->start(50);
            return;
        }
        QByteArray body;
        QByteArray head = "HTTP/1.1 200 OK\r\n";
        if (path == u"/redirect"_s) {
            head = "HTTP/1.1 302 Found\r\nLocation: /ok\r\n";
        } else if (path == u"/elsewhere"_s) {
            head = "HTTP/1.1 307 Temporary Redirect\r\nLocation: " + elsewhere.toUtf8() + "\r\n";
        } else if (path == u"/missing"_s) {
            head = "HTTP/1.1 404 Not Found\r\n";
            body = "nope";
        } else if (path == u"/big"_s) {
            body = QByteArray(2'000'000, 'x');
        } else {
            body = "hello";
            head += "X-Thing: yes\r\n";
        }
        socket->write(head + "Content-Length: " + QByteArray::number(body.size()) +
                      "\r\nConnection: close\r\n\r\n" + body);
        socket->disconnectFromHost();
    }

    QTcpServer server_;
};

HttpRequest get(const QString& url) {
    HttpRequest request;
    request.method = "GET";
    request.url = QUrl(url);
    return request;
}

Result<HttpResponse> send(NetworkTransport& transport, HttpRequest request) {
    std::optional<Result<HttpResponse>> result;
    const auto call = transport.send(std::move(request), [&result](Result<HttpResponse> answer) {
        result.emplace(std::move(answer));
    });
    static_cast<void>(QTest::qWaitFor([&result] { return result.has_value(); }, 5000));
    return std::move(result).value();
}

Result<HttpResponse> sendAcross(HttpRequest request) {
    const auto transport = std::make_shared<NetworkTransport>();
    std::optional<Result<HttpResponse>> result;
    const auto call =
        sendAcrossHosts(transport, std::move(request), [&result](Result<HttpResponse> answer) {
            result.emplace(std::move(answer));
        });
    static_cast<void>(QTest::qWaitFor([&result] { return result.has_value(); }, 5000));
    return std::move(result).value();
}

}  // namespace

class NetworkTransportTest : public QObject {
    Q_OBJECT

private slots:
    void anAnswerCarriesStatusHeadersAndBody() {
        TestServer server;
        QVERIFY(server.listen());
        NetworkTransport transport;
        auto request = get(server.url(u"/ok"_s));
        request.headers.append({QByteArrayLiteral("X-Sent"), QByteArrayLiteral("1")});
        const auto answer = send(transport, request);
        QVERIFY(answer.has_value());
        QCOMPARE(answer->status, 200);
        QCOMPARE(answer->body, QByteArray("hello"));
        QCOMPARE(answer->header("x-thing"), QByteArray("yes"));
        QVERIFY(server.lastRequest.contains("X-Sent: 1"));
    }

    void aFailureStatusIsStillAnAnswer() {
        TestServer server;
        QVERIFY(server.listen());
        NetworkTransport transport;
        const auto answer = send(transport, get(server.url(u"/missing"_s)));
        QVERIFY(answer.has_value());
        QCOMPARE(answer->status, 404);
        QCOMPARE(answer->body, QByteArray("nope"));
    }

    void aRedirectIsFollowedAndItsEndIsReported() {
        TestServer server;
        QVERIFY(server.listen());
        NetworkTransport transport;
        const auto answer = send(transport, get(server.url(u"/redirect"_s)));
        QVERIFY(answer.has_value());
        QCOMPARE(answer->status, 200);
        QCOMPARE(answer->finalUrl.path(), u"/ok"_s);
    }

    void anotherHostIsReachedOnlyWhenAskedForAndWithoutPrivateHeaders() {
        TestServer first;
        TestServer second;
        QVERIFY(first.listen() && second.listen());
        first.elsewhere = second.url(u"/ok"_s);
        auto request = get(first.url(u"/elsewhere"_s));
        request.headers = {{QByteArrayLiteral("Authorization"), QByteArrayLiteral("Bearer secret")},
                           {QByteArrayLiteral("Range"), QByteArrayLiteral("bytes=0-0")}};

        NetworkTransport transport;
        const auto stopped = send(transport, request);
        QVERIFY(stopped.has_value());
        QCOMPARE(stopped->status, 307);
        QVERIFY(second.lastRequest.isEmpty());

        const auto answer = sendAcross(request);
        QVERIFY(answer.has_value());
        QCOMPARE(answer->body, QByteArray("hello"));
        QCOMPARE(answer->finalUrl, QUrl(second.url(u"/ok"_s)));
        QVERIFY(first.lastRequest.contains("Bearer secret"));
        QVERIFY(second.lastRequest.contains("bytes=0-0"));
        QVERIFY(!second.lastRequest.contains("secret"));
    }

    void hostsThatRedirectToEachOtherEndTheRequest() {
        TestServer first;
        TestServer second;
        QVERIFY(first.listen() && second.listen());
        first.elsewhere = second.url(u"/elsewhere"_s);
        second.elsewhere = first.url(u"/elsewhere"_s);
        const auto answer = sendAcross(get(first.url(u"/elsewhere"_s)));
        QVERIFY(answer.has_value());
        QCOMPARE(answer->status, 307);
    }

    void anAnsweredRequestAcrossHostsKeepsNothingAlive() {
        TestServer server;
        QVERIFY(server.listen());
        const auto transport = std::make_shared<NetworkTransport>();
        // As callers do: the callback keeps what holds the request.
        auto owner = std::make_shared<std::shared_ptr<HttpCall>>();
        const std::weak_ptr<std::shared_ptr<HttpCall>> watched = owner;
        bool answered = false;
        *owner = sendAcrossHosts(
            transport, get(server.url(u"/ok"_s)),
            [owner, &answered](const Result<HttpResponse>&) { answered = true; });
        owner.reset();
        QTRY_VERIFY(answered);
        QTRY_VERIFY(watched.expired());
    }

    void aTransportThatGoesAwayTakesItsRequestAcrossHostsWithIt() {
        TestServer server;
        QVERIFY(server.listen());
        auto transport = std::make_shared<NetworkTransport>();
        bool answered = false;
        const auto call =
            sendAcrossHosts(transport, get(server.url(u"/ok"_s)),
                            [&answered](const Result<HttpResponse>&) { answered = true; });
        const std::weak_ptr<NetworkTransport> watched = transport;
        transport.reset();
        QVERIFY(watched.expired());
        QTest::qWait(300);
        QVERIFY(!answered);
    }

    void aBodyOverTheLimitFailsTheRequest() {
        TestServer server;
        QVERIFY(server.listen());
        NetworkTransport transport;
        auto request = get(server.url(u"/big"_s));
        request.maxBodyBytes = 1000;
        const auto answer = send(transport, request);
        QVERIFY(!answer.has_value());
        QCOMPARE(answer.error().kind, ErrorKind::InvalidResponse);
    }

    void headersOnlyEndsTheTransferAtTheHeaders() {
        TestServer server;
        QVERIFY(server.listen());
        NetworkTransport transport;
        auto request = get(server.url(u"/big"_s));
        request.headersOnly = true;
        const auto answer = send(transport, request);
        QVERIFY(answer.has_value());
        QCOMPARE(answer->status, 200);
        QVERIFY(answer->body.isEmpty());
    }

    void noServerIsANetworkFailure() {
        NetworkTransport transport;
        const auto answer = send(transport, get(u"http://127.0.0.1:1/x"_s));
        QVERIFY(!answer.has_value());
        QCOMPARE(answer.error().kind, ErrorKind::Network);
    }

    void aSlowServerTimesOut() {
        TestServer server;
        QVERIFY(server.listen());
        NetworkTransport transport;
        auto request = get(server.url(u"/hang"_s));
        request.timeoutMilliseconds = 300;
        const auto answer = send(transport, request);
        QVERIFY(!answer.has_value());
        QCOMPARE(answer.error().kind, ErrorKind::Network);
    }

    void aServerThatTricklesBytesStillTimesOut() {
        TestServer server;
        QVERIFY(server.listen());
        NetworkTransport transport;
        auto request = get(server.url(u"/trickle"_s));
        request.timeoutMilliseconds = 500;
        const auto answer = send(transport, request);
        QVERIFY(!answer.has_value());
        QCOMPARE(answer.error().kind, ErrorKind::Network);
    }

    void aCallCanBeCancelled() {
        TestServer server;
        QVERIFY(server.listen());
        NetworkTransport transport;
        std::optional<Result<HttpResponse>> result;
        const auto call = transport.send(get(server.url(u"/hang"_s)), [&result](auto answer) {
            result.emplace(std::move(answer));
        });
        QTest::qWait(50);
        call->cancel();
        QVERIFY(QTest::qWaitFor([&result] { return result.has_value(); }, 3000));
        QCOMPARE(result->error().kind, ErrorKind::Cancelled);
    }
};

QTEST_GUILESS_MAIN(NetworkTransportTest)
#include "tst_network_transport.moc"

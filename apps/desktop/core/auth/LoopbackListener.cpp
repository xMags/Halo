#include "auth/LoopbackListener.h"

#include <QFile>
#include <QHostAddress>
#include <QTcpSocket>
#include <QUrl>
#include <QUrlQuery>

#include <utility>

namespace halo::core {

namespace {

using Qt::Literals::StringLiterals::operator""_s;

constexpr int kSocketLifetimeMilliseconds = 10'000;

constexpr auto kCheckIcon =
    R"(<svg width="28" height="28" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2.4" stroke-linecap="round" stroke-linejoin="round"><path d="M5 12.5l4.5 4.5L19 7.5"/></svg>)";
constexpr auto kCrossIcon =
    R"(<svg width="26" height="26" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2.4" stroke-linecap="round"><path d="M7 7l10 10M17 7L7 17"/></svg>)";

QString pageTemplate() {
    QFile file(u":/halo/core/callback_page.html"_s);
    if (!file.open(QIODevice::ReadOnly)) {
        return {};
    }
    return QString::fromUtf8(file.readAll());
}

QByteArray response(int status, const QByteArray& reason, const QByteArray& type,
                    const QByteArray& body) {
    QByteArray head = "HTTP/1.1 " + QByteArray::number(status) + ' ' + reason + "\r\n";
    if (!type.isEmpty()) {
        head += "content-type: " + type + "\r\ncache-control: no-store\r\n";
    }
    head += "content-length: " + QByteArray::number(body.size()) + "\r\nconnection: close\r\n\r\n";
    return head + body;
}

}  // namespace

LoopbackListener::LoopbackListener(quint16 port, QObject* parent) : QObject(parent), port_(port) {
    timeout_.setSingleShot(true);
    timeout_.setInterval(kTimeoutMilliseconds);
    connect(&timeout_, &QTimer::timeout, this, [this] {
        finish(std::unexpected(SignInFailure{
            SignInFailureKind::Expired, u"sign-in timed out waiting for the browser redirect"_s}));
    });
    connect(&server_, &QTcpServer::newConnection, this, &LoopbackListener::onConnection);
}

LoopbackListener::~LoopbackListener() = default;

SignInResult<void> LoopbackListener::listen() {
    if (!server_.listen(QHostAddress::LocalHost, port_)) {
        return std::unexpected(loopbackWaitFailure(
            u"cannot bind 127.0.0.1:%1: %2 (is another sign-in pending?)"_s.arg(port_).arg(
                server_.errorString())));
    }
    // Remembered: the server forgets its port once it closes, and the token
    // request after the redirect must name the same redirect URI.
    boundPort_ = server_.serverPort();
    return {};
}

QString LoopbackListener::redirectUri() const {
    return u"http://127.0.0.1:%1/callback"_s.arg(boundPort_);
}

void LoopbackListener::wait(Done done) {
    done_ = std::move(done);
    timeout_.start();
}

void LoopbackListener::cancel() {
    finish(std::unexpected(loopbackWaitFailure(u"sign-in cancelled"_s)));
}

QByteArray LoopbackListener::callbackPage(const QString& query) {
    const bool failed = QUrlQuery(query).hasQueryItem(u"error"_s);
    const QString tone = failed ? u"#ff99a4"_s : u"#6ccb5f"_s;
    const QString icon = QString::fromLatin1(failed ? kCrossIcon : kCheckIcon);
    const QString heading = failed ? u"Sign-in"_s : u"You’re signed in"_s;
    const QString accent = failed ? u"didn’t finish."_s : u"to Halo."_s;
    const QString body = failed ? u"Nothing was signed in. Head back to Halo to try again, or keep "
                                  u"using it without an account."_s
                                : u"Halo carries on by itself. You can close this tab and head "
                                  u"back to the app."_s;
    QString page = pageTemplate();
    page.replace(u"{{TONE}}"_s, tone)
        .replace(u"{{ICON}}"_s, icon)
        .replace(u"{{HEADING}}"_s, heading)
        .replace(u"{{ACCENT}}"_s, accent)
        .replace(u"{{BODY}}"_s, body)
        .replace(u"{{STATUS}}"_s, u"RETURN TO HALO"_s);
    return page.toUtf8();
}

void LoopbackListener::onConnection() {
    while (QTcpSocket* const socket = server_.nextPendingConnection()) {
        // The socket outlives this listener: the page is still being written
        // when the sign-in ends and the listener goes. It frees itself once
        // the browser has hung up, or after a few seconds if it never does.
        socket->setParent(nullptr);
        connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
        QTimer::singleShot(kSocketLifetimeMilliseconds, socket, &QTcpSocket::abort);
        // The request line is all that matters; wait for it to arrive.
        connect(socket, &QTcpSocket::readyRead, this, [this, socket] {
            if (!socket->canReadLine()) {
                return;
            }
            const QList<QByteArray> parts = socket->readLine().split(' ');
            const QString target = parts.size() > 1 ? QString::fromLatin1(parts[1]) : u"/"_s;
            const QUrl url(target);
            socket->disconnect(this);

            if (url.path() == u"/cancel"_s) {
                socket->write(response(200, "OK", {}, {}));
                socket->disconnectFromHost();
                cancel();
                return;
            }
            // Browsers also ask for /favicon.ico: only the callback ends the wait.
            if (url.path() != u"/callback"_s) {
                socket->write(response(404, "Not Found", {}, {}));
                socket->disconnectFromHost();
                return;
            }
            socket->write(
                response(200, "OK", "text/html; charset=utf-8", callbackPage(url.query())));
            socket->disconnectFromHost();

            Params params;
            for (const auto& [key, value] : QUrlQuery(url).queryItems(QUrl::FullyDecoded)) {
                params.insert_or_assign(key, value);
            }
            if (const auto declined = callbackFailure(params)) {
                finish(std::unexpected(*declined));
                return;
            }
            finish(std::move(params));
        });
    }
}

void LoopbackListener::finish(SignInResult<Params> result) {
    timeout_.stop();
    server_.close();
    if (const Done done = std::exchange(done_, nullptr)) {
        done(std::move(result));
    }
}

}  // namespace halo::core

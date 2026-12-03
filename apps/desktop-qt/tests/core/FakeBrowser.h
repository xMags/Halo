#pragma once

#include "auth/UrlOpener.h"

#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QTimer>
#include <QUrl>
#include <QUrlQuery>

#include <functional>
#include <vector>

namespace halo::testing {

/// A browser that follows a script: when asked to open a sign-in link it
/// answers like the identity provider's page would, by requesting the
/// redirect URI over real loopback HTTP.
class FakeBrowser final : public halo::core::UrlOpener {
public:
    /// Called with the opened link; returns the query to redirect with, or
    /// nothing to do nothing (the person never finishes).
    using Script = std::function<std::optional<QString>(const QUrl& link)>;

    Script script;
    bool accepts = true;
    std::vector<QUrl> opened;
    /// The tab the redirect was answered with.
    QByteArray lastPage;

    [[nodiscard]] bool open(const QUrl& url) override {
        opened.push_back(url);
        if (!accepts) {
            return false;
        }
        if (!script) {
            return true;
        }
        QTimer::singleShot(0, [this, url] {
            const std::optional<QString> query = script(url);
            if (!query.has_value()) {
                return;
            }
            const QUrlQuery params(url);
            QUrl redirect(
                params.queryItemValue(QStringLiteral("redirect_uri"), QUrl::FullyDecoded));
            redirect.setQuery(*query);
            QNetworkReply* const reply = manager_.get(QNetworkRequest(redirect));
            QObject::connect(reply, &QNetworkReply::finished, reply, [this, reply] {
                lastPage = reply->readAll();
                reply->deleteLater();
            });
        });
        return true;
    }

private:
    QNetworkAccessManager manager_;
};

}  // namespace halo::testing

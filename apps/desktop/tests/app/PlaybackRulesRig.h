#pragma once

#include "FakeBrowser.h"
#include "RouteTransport.h"
#include "models/AppData.h"
#include "sync/LocalPrefs.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSettings>
#include <QTemporaryDir>
#include <QTest>
#include <QTimeZone>

#include <memory>

namespace halo::testing {

using Qt::Literals::StringLiterals::operator""_s;

inline const QString kServer = u"https://halo.test"_s;
inline const QString kPlayLinks = kServer + u"/play/"_s;
inline const QString kLink = kPlayLinks + u"abc/Film.mkv"_s;

[[nodiscard]] inline QString timeZone() {
    return QString::fromLatin1(
        QUrl::toPercentEncoding(QString::fromLatin1(QTimeZone::systemTimeZoneId())));
}

[[nodiscard]] inline QString allowanceUrl(const QString& videoId) {
    return kServer + u"/allowance?tz="_s + timeZone() +
           (videoId.isEmpty() ? QString() : u"&videoId="_s + videoId);
}

[[nodiscard]] inline QString playbackUrl() {
    return kServer + u"/playback?tz="_s + timeZone();
}

[[nodiscard]] inline QString streamsUrl(const QString& videoId,
                                        const QString& type = u"movie"_s) {
    return kServer + u"/streams?type="_s + type + u"&videoId="_s +
           QString::fromLatin1(QUrl::toPercentEncoding(videoId));
}

[[nodiscard]] inline QJsonObject usedUp() {
    return {{u"kind"_s, u"plays"_s},
            {u"title"_s, u"All used"_s},
            {u"text"_s, u"More at midnight"_s},
            {u"label"_s, u"Back at midnight"_s},
            {u"actions"_s, QJsonArray()}};
}

[[nodiscard]] inline QJsonObject elsewhere() {
    return {{u"kind"_s, u"screens"_s},
            {u"title"_s, u"Now playing on Phone"_s},
            {u"text"_s, u"Your place is saved"_s},
            {u"label"_s, u"Playing elsewhere"_s},
            {u"actions"_s,
             QJsonArray{QJsonObject{{u"kind"_s, u"take_over"_s},
                                    {u"label"_s, u"Watch here instead"_s},
                                    {u"screenId"_s, u"s2"_s}},
                        QJsonObject{{u"kind"_s, u"something_new"_s}, {u"label"_s, u"?"_s}}}}};
}

/// A signed-in app over a server with playback rules.
struct Rig {
    QTemporaryDir directory;
    std::shared_ptr<RouteTransport> transport = std::make_shared<RouteTransport>();
    FakeBrowser browser;
    core::SessionManager manager{
        {kServer, transport, std::make_shared<core::MemorySecretStore>(), &browser, {}}};
    QSettings settings{directory.filePath(u"data.ini"_s), QSettings::IniFormat};
    core::LocalPrefs prefs{settings};
    app::AppData data{manager, settings};

    explicit Rig(bool hasRules = true, const QString& playLinks = kPlayLinks) {
        QJsonObject capabilities;
        if (hasRules) {
            capabilities = {{u"playbackRules"_s, true}, {u"playLinks"_s, playLinks}};
        }
        transport->json(kServer + u"/capabilities"_s, capabilities);
        manager.activate(core::SessionManager::Kind::Local);
    }

    bool ready() {
        return QTest::qWaitFor([this] { return data.capabilities.loaded(); }, 3000);
    }

    void allows(const QJsonObject& body) { transport->json(playbackUrl(), body); }

    [[nodiscard]] QList<QJsonObject> reports() const {
        QList<QJsonObject> bodies;
        for (const core::HttpRequest& request : transport->requests) {
            if (request.url.path() == u"/playback"_s) {
                bodies.append(QJsonDocument::fromJson(request.body).object());
            }
        }
        return bodies;
    }
};

}  // namespace halo::testing

#pragma once

#include <QHash>
#include <QNetworkAccessManager>
#include <QObject>
#include <QString>
#include <QTemporaryDir>
#include <QUrl>

#include <functional>
#include <optional>

class QNetworkReply;

namespace halo::core {

/// Add-on subtitles fetched by the app and kept as files the player opens.
///
/// The player never fetches a subtitle itself: mpv sends the playing stream's
/// headers (cookies, debrid tokens) with every request it makes, to whatever
/// host a subtitle add-on names. Here a subtitle is asked for with no headers
/// of the stream's, over http or https only, within a size and time limit,
/// and handed to the player as a local file. The files live in a private
/// temporary folder that goes with this object. GUI thread only.
class SubtitleFiles : public QObject {
    Q_OBJECT

public:
    /// The file's path, or nothing when the subtitle could not be had.
    using Done = std::function<void(std::optional<QString> path)>;

    /// Far beyond any subtitle file; a bound against a host that never stops.
    static constexpr qint64 kMaximumBytes = 5LL * 1024 * 1024;
    static constexpr int kTimeoutMilliseconds = 30'000;

    explicit SubtitleFiles(QObject* parent = nullptr);
    ~SubtitleFiles() override;
    SubtitleFiles(const SubtitleFiles&) = delete;
    SubtitleFiles& operator=(const SubtitleFiles&) = delete;

    /// Fetches `url` into a file of its own. `done` runs once, later, unless
    /// `cancelAll` runs first. Anything but an http or https URL is refused.
    void fetch(const QUrl& url, Done done);
    /// Drops every fetch still running (their `done` never runs) and the
    /// files kept so far, as when another video opens.
    void cancelAll();

private:
    void finish(QNetworkReply* reply);

    QNetworkAccessManager network_;
    QTemporaryDir directory_;
    QHash<QNetworkReply*, Done> pending_;
    quint64 sequence_ = 0;
};

}  // namespace halo::core

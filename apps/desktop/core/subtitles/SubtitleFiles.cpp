#include "subtitles/SubtitleFiles.h"

#include <QDir>
#include <QFileInfo>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QSaveFile>
#include <QTimer>

namespace halo::core {

namespace {

using Qt::Literals::StringLiterals::operator""_s;

/// The suffix the player reads the format by, when the URL names a known one.
QString suffixOf(const QUrl& url) {
    static const QStringList known{u"srt"_s, u"vtt"_s, u"ass"_s, u"ssa"_s, u"sub"_s};
    const QString suffix = QFileInfo(url.path()).suffix().toLower();
    return known.contains(suffix) ? u"."_s + suffix : QString();
}

}  // namespace

SubtitleFiles::SubtitleFiles(QObject* parent)
    : QObject(parent), directory_(QDir::tempPath() + u"/halo-subtitles-XXXXXX"_s) {}

SubtitleFiles::~SubtitleFiles() {
    cancelAll();
}

void SubtitleFiles::fetch(const QUrl& url, Done done) {
    const bool web = url.isValid() && (url.scheme() == u"http"_s || url.scheme() == u"https"_s);
    if (!web || !directory_.isValid()) {
        QTimer::singleShot(0, this, [done = std::move(done)] { done(std::nullopt); });
        return;
    }
    QNetworkRequest request(url);
    request.setTransferTimeout(kTimeoutMilliseconds);
    // Redirects are followed, never from https down to plain http.
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                         QNetworkRequest::NoLessSafeRedirectPolicy);
    QNetworkReply* const reply = network_.get(request);
    pending_.insert(reply, std::move(done));
    connect(reply, &QNetworkReply::downloadProgress, this, [reply](qint64 received, qint64 total) {
        if (received > kMaximumBytes || total > kMaximumBytes) {
            reply->abort();
        }
    });
    connect(reply, &QNetworkReply::finished, this, [this, reply] { finish(reply); });
}

void SubtitleFiles::finish(QNetworkReply* reply) {
    reply->deleteLater();
    const auto found = pending_.find(reply);
    if (found == pending_.end()) {
        return;
    }
    const Done done = std::move(found.value());
    pending_.erase(found);
    if (reply->error() != QNetworkReply::NoError) {
        done(std::nullopt);
        return;
    }
    const QByteArray body = reply->read(kMaximumBytes + 1);
    if (body.isEmpty() || body.size() > kMaximumBytes) {
        done(std::nullopt);
        return;
    }
    const QString path =
        directory_.filePath(u"subtitle-"_s + QString::number(++sequence_) + suffixOf(reply->url()));
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(body) != body.size() || !file.commit()) {
        done(std::nullopt);
        return;
    }
    done(path);
}

void SubtitleFiles::cancelAll() {
    const QList<QNetworkReply*> replies = pending_.keys();
    pending_.clear();
    for (QNetworkReply* const reply : replies) {
        reply->abort();
    }
    if (!directory_.isValid()) {
        return;
    }
    const QDir folder(directory_.path());
    for (const QString& name : folder.entryList(QDir::Files)) {
        QFile::remove(folder.filePath(name));
    }
}

}  // namespace halo::core

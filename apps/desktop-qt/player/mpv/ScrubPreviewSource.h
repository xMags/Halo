#pragma once

#include "mpv/MpvApi.h"
#include "mpv/ScrubFrame.h"

#include <QObject>
#include <QString>
#include <QStringList>

#include <condition_variable>
#include <memory>
#include <mutex>
#include <optional>
#include <thread>
#include <vector>

namespace halo::mpv {

/// Seek-bar thumbnails: single frames decoded at arbitrary times by a second,
/// hidden libmpv instance, so the playing one is never disturbed.
///
/// `open` only records the source. The worker thread, its mpv instance and its
/// own connection to the origin start on the first `request`, so a session in
/// which nobody scrubs costs nothing. `open` for a new file and `close` retire
/// the running worker; it notices within one poll interval and tears its
/// instance down on its own thread. The latest request wins: one arriving
/// while a frame decodes replaces the queued one, and a frame finished for a
/// request that is no longer the latest is dropped, not delivered.
///
/// Public functions are for the GUI thread. `frameReady` and `frameFailed`
/// arrive on the GUI thread; exactly one of them answers each request that was
/// not superseded (a superseded one answers `frameFailed` as well, so a
/// caller can tell it will not come).
class ScrubPreviewSource : public QObject {
    Q_OBJECT

public:
    explicit ScrubPreviewSource(std::shared_ptr<const MpvApi> api, QObject* parent = nullptr);
    ~ScrubPreviewSource() override;

    /// `headers` are `Name: value` lines the source needs with every request.
    void open(const QString& source, const QStringList& headers = {});
    void close();

    /// Queues a decode at `seconds`, replacing any queued one, and returns the
    /// request's id.
    quint64 request(double seconds);

signals:
    void frameReady(quint64 id, const halo::mpv::ScrubFrame& frame);
    void frameFailed(quint64 id);

private:
    struct Pending {
        quint64 id = 0;
        double seconds = 0.0;
    };
    struct State {
        QString source;
        QStringList headers;
        /// Bumped by every open and close; a worker from an older one retires.
        quint64 generation = 0;
        /// The generation whose worker is running, if one is.
        std::optional<quint64> worker;
        /// A generation whose source could not be opened: its requests fail at
        /// once instead of reconnecting on every pointer move.
        std::optional<quint64> failed;
        quint64 latestId = 0;
        std::optional<Pending> pending;
        /// Workers that have finished and wait to be joined.
        std::vector<quint64> exited;
    };
    struct Worker {
        quint64 generation = 0;
        std::thread thread;
    };
    class Instance;

    void runWorker(quint64 generation, QString source, QStringList headers);
    std::optional<Pending> nextRequest(quint64 generation);
    bool retired(quint64 generation);
    bool isLatest(quint64 generation, quint64 id);
    void workerExited(quint64 generation, bool failed);
    void deliver(quint64 id, ScrubFrame frame);
    void failPendingLocked();
    /// Joins the workers that have finished (GUI thread): each video scrubbed
    /// starts one, and a long session would otherwise keep them all.
    void joinExited();

    std::shared_ptr<const MpvApi> api_;
    std::mutex mutex_;
    std::condition_variable wake_;
    State state_;
    /// Workers of retired generations may still be shutting down. Finished
    /// ones are joined as the next starts; the destructor joins the rest.
    std::vector<Worker> workers_;
};

}  // namespace halo::mpv

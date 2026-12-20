#include "mpv/ScrubPreviewSource.h"

#include "mpv/MpvHandle.h"

#include <QElapsedTimer>
#include <QLoggingCategory>
#include <QMetaObject>
#include <QPointer>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <string_view>

namespace halo::mpv {

namespace {

/// Why a preview came back without a picture; off unless asked for
/// (`halo.scrub.debug=true`).
Q_LOGGING_CATEGORY(lcScrub, "halo.scrub", QtWarningMsg)

constexpr std::chrono::milliseconds kPoll{100};
constexpr std::chrono::seconds kOpenTimeout{20};
constexpr std::chrono::seconds kSeekTimeout{8};

/// No output, no audio or subtitles, software decoding (one downscaled
/// keyframe is cheaper than a second GPU context and readback), keep-open so
/// previewing the last seconds does not unload the file, and a small cache so
/// it never competes with playback. The decoder is held to two threads and
/// skips the loop filter: left to itself it takes every core for a 4K
/// keyframe, and playback drops frames while the viewer hovers the seek bar.
/// The loop filter's smoothing is lost in a 320 px thumbnail.
constexpr std::array<MpvHandle::Option, 16> kOptions{{
    {"vo", "null"},
    {"ao", "null"},
    {"audio", "no"},
    {"sid", "no"},
    {"sub-auto", "no"},
    {"idle", "yes"},
    {"terminal", "no"},
    {"force-window", "no"},
    {"pause", "yes"},
    {"ytdl", "no"},
    {"hwdec", "no"},
    {"vd-lavc-threads", "2"},
    {"vd-lavc-skiploopfilter", "all"},
    {"vd-lavc-fast", "yes"},
    {"keep-open", "yes"},
    {"demuxer-max-bytes", "8MiB"},
}};

}  // namespace

/// One preview mpv instance, used only from the worker thread that made it.
class ScrubPreviewSource::Instance {
public:
    static std::unique_ptr<Instance> create(const std::shared_ptr<const MpvApi>& api) {
        QString error;
        auto handle = MpvHandle::create(api, kOptions, error);
        if (!handle) {
            return nullptr;
        }
        // Not fatal: without it every grab is full size and averaged down.
        handle->api().setOptionString(handle->get(), "vf", "scale=320:-2");
        return std::unique_ptr<Instance>(new Instance(std::move(handle)));
    }

    ~Instance() {
        run({"quit"});
        // `quit` is asynchronous; waking the core keeps an open network demuxer
        // from holding the teardown for long.
        handle_->api().wakeup(handle_->get());
    }

    bool run(std::initializer_list<const char*> args) const {
        std::vector<const char*> argv(args);
        argv.push_back(nullptr);
        return handle_->api().command(handle_->get(), argv.data()) >= 0;
    }

    /// Waits for `wanted`; false on an end of file, a shutdown, a timeout or
    /// when `retired()` turns true.
    template <typename Retired>
    bool await(mpv_event_id wanted, std::chrono::milliseconds timeout, Retired retired) const {
        const auto started = std::chrono::steady_clock::now();
        for (;;) {
            if (retired() || std::chrono::steady_clock::now() - started > timeout) {
                return false;
            }
            const mpv_event* event = handle_->api().waitEvent(
                handle_->get(), std::chrono::duration<double>(kPoll).count());
            if (event->event_id == wanted) {
                return true;
            }
            if (event->event_id == MPV_EVENT_END_FILE || event->event_id == MPV_EVENT_SHUTDOWN) {
                return false;
            }
        }
    }

    /// Drops events left from an earlier request; a leftover restart would
    /// end the next wait before its own frame exists. False on shutdown.
    bool drainEvents() const {
        for (;;) {
            const mpv_event* event = handle_->api().waitEvent(handle_->get(), 0.0);
            if (event->event_id == MPV_EVENT_NONE) {
                return true;
            }
            if (event->event_id == MPV_EVENT_SHUTDOWN) {
                return false;
            }
        }
    }

    ScrubFrame grab() const {
        const char* argv[] = {"screenshot-raw", "video", nullptr};
        mpv_node result{};
        if (handle_->api().commandRet(handle_->get(), argv, &result) < 0) {
            return {};
        }
        const ScrubFrame frame = frameFromNode(result);
        handle_->api().freeNodeContents(&result);
        return frame;
    }

private:
    explicit Instance(std::shared_ptr<MpvHandle> handle) : handle_(std::move(handle)) {}

    /// Reads `screenshot-raw`'s map (w, h, stride, format, data).
    static ScrubFrame frameFromNode(const mpv_node& node) {
        if (node.format != MPV_FORMAT_NODE_MAP || node.u.list == nullptr) {
            return {};
        }
        const mpv_node_list& list = *node.u.list;
        int64_t width = 0;
        int64_t height = 0;
        int64_t stride = 0;
        bool formatOk = false;
        const unsigned char* data = nullptr;
        size_t size = 0;
        for (int index = 0; index < list.num; ++index) {
            const std::string_view key = list.keys[index];
            const mpv_node& value = list.values[index];
            if (key == "w" && value.format == MPV_FORMAT_INT64) {
                width = value.u.int64;
            } else if (key == "h" && value.format == MPV_FORMAT_INT64) {
                height = value.u.int64;
            } else if (key == "stride" && value.format == MPV_FORMAT_INT64) {
                stride = value.u.int64;
            } else if (key == "format" && value.format == MPV_FORMAT_STRING &&
                       value.u.string != nullptr) {
                const std::string_view format = value.u.string;
                formatOk = format == "bgr0" || format == "bgra";
            } else if (key == "data" && value.format == MPV_FORMAT_BYTE_ARRAY &&
                       value.u.ba != nullptr && value.u.ba->data != nullptr) {
                data = static_cast<const unsigned char*>(value.u.ba->data);
                size = value.u.ba->size;
            }
        }
        if (!formatOk || data == nullptr || width > kScrubMaxSourceDimension ||
            height > kScrubMaxSourceDimension) {
            return {};
        }
        return convertBgrFrame({data, size}, static_cast<int>(width), static_cast<int>(height),
                               static_cast<qsizetype>(stride));
    }

    std::shared_ptr<MpvHandle> handle_;
};

ScrubPreviewSource::ScrubPreviewSource(std::shared_ptr<const MpvApi> api, QObject* parent)
    : QObject(parent), api_(std::move(api)) {}

ScrubPreviewSource::~ScrubPreviewSource() {
    close();
    for (Worker& worker : workers_) {
        if (worker.thread.joinable()) {
            worker.thread.join();
        }
    }
}

void ScrubPreviewSource::joinExited() {
    std::vector<quint64> exited;
    {
        const std::lock_guard lock(mutex_);
        exited.swap(state_.exited);
    }
    // Each has returned from its last call into this object, so the joins
    // wait for no work.
    for (const quint64 generation : exited) {
        const auto worker = std::ranges::find(workers_, generation, &Worker::generation);
        if (worker == workers_.end()) {
            continue;
        }
        if (worker->thread.joinable()) {
            worker->thread.join();
        }
        workers_.erase(worker);
    }
}

void ScrubPreviewSource::failPendingLocked() {
    if (!state_.pending.has_value()) {
        return;
    }
    const quint64 id = state_.pending->id;
    state_.pending.reset();
    QMetaObject::invokeMethod(this, [this, id] { emit frameFailed(id); }, Qt::QueuedConnection);
}

void ScrubPreviewSource::open(const QString& source, const QStringList& headers) {
    const std::lock_guard lock(mutex_);
    ++state_.generation;
    state_.source = source;
    state_.headers = headers;
    failPendingLocked();
    wake_.notify_all();
}

void ScrubPreviewSource::close() {
    const std::lock_guard lock(mutex_);
    ++state_.generation;
    state_.source.clear();
    state_.headers.clear();
    failPendingLocked();
    wake_.notify_all();
}

quint64 ScrubPreviewSource::request(double seconds) {
    joinExited();
    std::unique_lock lock(mutex_);
    const quint64 id = ++state_.latestId;
    const auto refuse = [this, id] {
        qCDebug(lcScrub) << "request" << id << "refused: no source, or it failed to open";
        QMetaObject::invokeMethod(this, [this, id] { emit frameFailed(id); }, Qt::QueuedConnection);
        return id;
    };
    if (state_.source.isEmpty() || !(seconds >= 0.0) || !std::isfinite(seconds) ||
        state_.failed == state_.generation) {
        return refuse();
    }
    failPendingLocked();
    state_.pending = Pending{id, seconds};
    const quint64 generation = state_.generation;
    if (state_.worker != generation) {
        state_.worker = generation;
        workers_.push_back(
            {generation,
             std::thread([this, generation, source = state_.source, headers = state_.headers] {
                 runWorker(generation, source, headers);
             })});
    }
    wake_.notify_all();
    return id;
}

bool ScrubPreviewSource::retired(quint64 generation) {
    const std::lock_guard lock(mutex_);
    return state_.generation != generation;
}

bool ScrubPreviewSource::isLatest(quint64 generation, quint64 id) {
    const std::lock_guard lock(mutex_);
    return state_.generation == generation && state_.latestId == id;
}

std::optional<ScrubPreviewSource::Pending> ScrubPreviewSource::nextRequest(quint64 generation) {
    std::unique_lock lock(mutex_);
    for (;;) {
        if (state_.generation != generation) {
            return std::nullopt;
        }
        if (state_.pending.has_value()) {
            const Pending pending = *state_.pending;
            state_.pending.reset();
            return pending;
        }
        wake_.wait_for(lock, kPoll);
    }
}

void ScrubPreviewSource::workerExited(quint64 generation, bool failed) {
    const std::lock_guard lock(mutex_);
    state_.exited.push_back(generation);
    if (failed) {
        state_.failed = generation;
    }
    if (state_.worker == generation) {
        state_.worker.reset();
        // A request that raced the exit would otherwise wait forever.
        if (state_.generation == generation) {
            failPendingLocked();
        }
    }
}

void ScrubPreviewSource::deliver(quint64 id, ScrubFrame frame) {
    QMetaObject::invokeMethod(
        this,
        [this, id, frame = std::move(frame)] {
            if (frame.valid()) {
                emit frameReady(id, frame);
            } else {
                emit frameFailed(id);
            }
        },
        Qt::QueuedConnection);
}

void ScrubPreviewSource::runWorker(quint64 generation, QString source, QStringList headers) {
    const auto isRetired = [this, generation] {
        return retired(generation);
    };
    bool opened = false;
    if (const std::unique_ptr<Instance> instance = Instance::create(api_)) {
        // One item at a time: `append` takes a value as it is, commas included.
        for (const QString& line : headers) {
            const QByteArray bytes = line.toUtf8();
            instance->run({"change-list", "http-header-fields", "append", bytes.constData()});
        }
        const QByteArray target = source.toUtf8();
        QElapsedTimer opening;
        opening.start();
        opened = instance->run({"loadfile", target.constData()}) &&
                 instance->await(MPV_EVENT_FILE_LOADED, kOpenTimeout, isRetired);
        qCDebug(lcScrub) << "open" << (opened ? "done" : "failed") << "in" << opening.elapsed()
                         << "ms";
        while (opened) {
            const std::optional<Pending> request = nextRequest(generation);
            if (!request.has_value()) {
                break;
            }
            ScrubFrame frame;
            QElapsedTimer seeking;
            seeking.start();
            const char* outcome = "events lost";
            if (instance->drainEvents()) {
                // Keyframe seeks: a preview needs no frame accuracy, and an exact
                // seek decodes a whole group of pictures for one thumbnail.
                const QByteArray when = QByteArray::number(request->seconds, 'f', 3);
                if (!instance->run({"seek", when.constData(), "absolute+keyframes"})) {
                    outcome = "seek refused";
                } else if (!instance->await(MPV_EVENT_PLAYBACK_RESTART, kSeekTimeout, isRetired)) {
                    outcome = "seek never finished";
                } else if (!isLatest(generation, request->id)) {
                    outcome = "superseded";
                } else {
                    frame = instance->grab();
                    outcome = frame.valid() ? "picture" : "no picture";
                }
            }
            qCDebug(lcScrub) << "request" << request->id << "at" << request->seconds << ":"
                             << outcome << "in" << seeking.elapsed() << "ms";
            deliver(request->id,
                    isLatest(generation, request->id) ? std::move(frame) : ScrubFrame{});
        }
        // The instance quits and is destroyed here, off every other thread.
    }
    // A retired worker's failed open says nothing about the next source.
    workerExited(generation, !opened && !retired(generation));
}

}  // namespace halo::mpv

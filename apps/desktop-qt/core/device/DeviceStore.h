#pragma once

#include "async/Reply.h"
#include "downloads/DataProtector.h"

#include <QHash>
#include <QJsonObject>
#include <QMutex>
#include <QObject>
#include <QString>
#include <QThreadPool>

#include <memory>
#include <optional>
#include <variant>

namespace halo::core::device {

/// The documents Halo keeps on this PC for someone using it without an
/// account, one file each.
enum class DeviceCollection {
    /// Marks the mode in use and names this PC's download partition.
    Profile,
    /// The add-on list; the add-ons' URLs are sealed (see `DeviceStore`).
    Addons,
    Library,
    WatchStates,
    Settings,
};

/// Every collection, in a fixed order.
[[nodiscard]] QList<DeviceCollection> allDeviceCollections();

/// What a collection's file held when it was read.
enum class DocumentState {
    /// Never written (or cleared).
    Missing,
    Present,
    /// There, but it cannot be read back (damaged, or sealed for another
    /// user). It is left untouched rather than overwritten.
    Unreadable,
};

/// Reads and writes the device documents' files. Synchronous; the store
/// runs it on its own thread. The add-on document's URLs can carry a debrid
/// key, so on disk they are sealed with the protector inside the same file
/// (one write keeps them together), and the manifests stay readable: the
/// sealed part stays small, which the Linux protector needs (it keeps the
/// secret itself in the Secret Service).
class DeviceFiles {
public:
    /// `protector` may be null: the add-on list then cannot be kept.
    DeviceFiles(QString directory, const downloads::DataProtector* protector);

    struct Read {
        DocumentState state = DocumentState::Missing;
        QJsonObject document;
    };

    [[nodiscard]] Read read(DeviceCollection collection) const;
    /// Writes atomically: the file is the old document or the new, never a mix.
    [[nodiscard]] Result<std::monostate> write(DeviceCollection collection,
                                               const QJsonObject& document) const;
    [[nodiscard]] Result<std::monostate> remove(DeviceCollection collection) const;

    [[nodiscard]] const QString& directory() const noexcept { return directory_; }

private:
    [[nodiscard]] QString pathOf(DeviceCollection collection) const;

    QString directory_;
    const downloads::DataProtector* protector_;
};

/// The device documents for the app: read once from disk when opened, then
/// answered from memory, and written back in the background in the order
/// they changed (a newer write of the same document replaces one not yet
/// made). Closing waits for every write. GUI thread only, apart from its
/// own writer.
class DeviceStore final : public QObject {
    Q_OBJECT

public:
    /// `protector` outlives the store.
    DeviceStore(QString directory, const downloads::DataProtector* protector,
                QObject* parent = nullptr);
    ~DeviceStore() override;

    DeviceStore(const DeviceStore&) = delete;
    DeviceStore& operator=(const DeviceStore&) = delete;

    /// Reads every document from disk, off the GUI thread. Answers once,
    /// from the event loop; calling it again re-reads.
    void open(Reply<std::monostate> reply);
    [[nodiscard]] bool isOpen() const noexcept { return open_; }

    [[nodiscard]] DocumentState state(DeviceCollection collection) const;
    /// The document, when it is `Present`.
    [[nodiscard]] std::optional<QJsonObject> document(DeviceCollection collection) const;

    /// Keeps `document` now and writes it in the background. A document
    /// that could not be read is never overwritten: the write is refused.
    [[nodiscard]] Result<std::monostate> write(DeviceCollection collection,
                                               const QJsonObject& document);
    /// Forgets the documents and removes their files in the background.
    void clear(const QList<DeviceCollection>& collections);

    /// Waits for every write so far.
    void flush();

signals:
    /// A background write failed; the document stays as it was on disk.
    void writeFailed(halo::core::device::DeviceCollection collection, const QString& message);

private:
    struct Pending;

    void schedule(DeviceCollection collection);

    std::shared_ptr<const DeviceFiles> files_;
    QHash<DeviceCollection, DeviceFiles::Read> documents_;
    bool open_ = false;
    quint64 openRun_ = 0;
    /// The writes not made yet, shared with the writer thread.
    std::shared_ptr<Pending> pending_;
    QThreadPool writer_;
};

}  // namespace halo::core::device

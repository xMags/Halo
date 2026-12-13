#pragma once

#include <QQmlAbstractUrlInterceptor>
#include <QStringList>
#include <QUrl>

#include <functional>

namespace halo::app {

/// Which files on this device a picture may be read from. Add-ons name
/// pictures by address, and a `file:` address there would read a local file
/// or, with a host (`file://host/share/x.png`), make Windows open a network
/// share, which hands the person's Windows sign-in to that host. Only the
/// app's own folders are allowed: the download folders (posters saved beside
/// videos) and the account picture's.
///
/// Thread-safe as long as `Folders` is: image loading asks from its own
/// threads.
class LocalPictures {
public:
    /// The allowed folders, as `downloads::resolveRoots` gives them.
    using Folders = std::function<QStringList()>;

    explicit LocalPictures(Folders folders);

    /// Whether `url` is a `file:` address inside an allowed folder. Folders
    /// are matched by name before the disk is touched, so a share outside
    /// them is never contacted.
    [[nodiscard]] bool allows(const QUrl& url) const;

private:
    Folders folders_;
};

/// Clears every `file:` address a QML item is given (an `Image`'s source,
/// say) that `LocalPictures` does not allow. Other addresses, and the
/// engine's own QML, JavaScript and qmldir files, pass untouched. Install it
/// on the engine before any QML loads; `pictures` must outlive it.
class LocalFileInterceptor final : public QQmlAbstractUrlInterceptor {
public:
    explicit LocalFileInterceptor(const LocalPictures& pictures) : pictures_(pictures) {}

    QUrl intercept(const QUrl& url, DataType type) override;

private:
    const LocalPictures& pictures_;
};

}  // namespace halo::app

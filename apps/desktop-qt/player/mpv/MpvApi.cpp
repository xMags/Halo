#include "mpv/MpvApi.h"

#include <QCoreApplication>
#include <QDir>
#include <QLibrary>
#include <QStringList>
#include <QtGlobal>

#include <mutex>

namespace halo::mpv {

namespace {

struct LoadResult {
    std::shared_ptr<const MpvApi> api;
    QString error;
};

/// Places to look, most specific first: an explicit override, the folder next
/// to the executable, then whatever the system's library search finds.
QStringList candidateLibraries() {
    QStringList candidates;

    const QString override = qEnvironmentVariable("HALO_LIBMPV");
    if (!override.isEmpty()) {
        candidates << override;
    }

    const QDir appDir(QCoreApplication::applicationDirPath());
#if defined(Q_OS_WIN)
    candidates << appDir.filePath(QStringLiteral("libmpv-2.dll"));
    candidates << QStringLiteral("libmpv-2");
#elif defined(Q_OS_MACOS)
    candidates << appDir.filePath(QStringLiteral("libmpv.2.dylib"));
    candidates << appDir.filePath(QStringLiteral("libmpv.dylib"));
    candidates << QStringLiteral("mpv");
#else
    candidates << appDir.filePath(QStringLiteral("libmpv.so.2"));
    candidates << QStringLiteral("libmpv.so.2");
    candidates << QStringLiteral("mpv");
#endif
    return candidates;
}

template <typename Fn>
bool bindSymbol(QLibrary& library, const char* name, Fn& target, QString& missing) {
    const QFunctionPointer symbol = library.resolve(name);
    if (symbol == nullptr) {
        missing = QString::fromLatin1(name);
        return false;
    }
    // QLibrary hands back an untyped function pointer; the declared type of
    // every target comes from mpv's own headers.
    target = reinterpret_cast<Fn>(symbol);
    return true;
}

LoadResult loadLibrary() {
    QStringList attempts;
    for (const QString& candidate : candidateLibraries()) {
        auto library = std::make_unique<QLibrary>(candidate);
        if (!library->load()) {
            attempts << QStringLiteral("%1: %2").arg(candidate, library->errorString());
            continue;
        }

        auto api = std::make_shared<MpvApi>(MpvApi::Key{});
        QString missing;
        const bool bound =
            bindSymbol(*library, "mpv_create", api->create, missing) &&
            bindSymbol(*library, "mpv_initialize", api->initialize, missing) &&
            bindSymbol(*library, "mpv_terminate_destroy", api->terminateDestroy, missing) &&
            bindSymbol(*library, "mpv_set_option_string", api->setOptionString, missing) &&
            bindSymbol(*library, "mpv_set_property_string", api->setPropertyString, missing) &&
            bindSymbol(*library, "mpv_get_property_string", api->getPropertyString, missing) &&
            bindSymbol(*library, "mpv_observe_property", api->observeProperty, missing) &&
            bindSymbol(*library, "mpv_command", api->command, missing) &&
            bindSymbol(*library, "mpv_command_async", api->commandAsync, missing) &&
            bindSymbol(*library, "mpv_command_ret", api->commandRet, missing) &&
            bindSymbol(*library, "mpv_free_node_contents", api->freeNodeContents, missing) &&
            bindSymbol(*library, "mpv_wakeup", api->wakeup, missing) &&
            bindSymbol(*library, "mpv_wait_event", api->waitEvent, missing) &&
            bindSymbol(*library, "mpv_set_wakeup_callback", api->setWakeupCallback, missing) &&
            bindSymbol(*library, "mpv_free", api->free, missing) &&
            bindSymbol(*library, "mpv_error_string", api->errorString, missing) &&
            bindSymbol(*library, "mpv_set_property_async", api->setPropertyAsync, missing) &&
            bindSymbol(*library, "mpv_render_context_create", api->renderContextCreate, missing) &&
            bindSymbol(*library, "mpv_render_context_set_update_callback",
                       api->renderContextSetUpdateCallback, missing) &&
            bindSymbol(*library, "mpv_render_context_update", api->renderContextUpdate, missing) &&
            bindSymbol(*library, "mpv_render_context_render", api->renderContextRender, missing) &&
            bindSymbol(*library, "mpv_render_context_report_swap", api->renderContextReportSwap,
                       missing) &&
            bindSymbol(*library, "mpv_render_context_free", api->renderContextFree, missing);
        if (!bound) {
            attempts << QStringLiteral("%1: missing symbol %2").arg(candidate, missing);
            continue;
        }

        api->library = std::move(library);
        return {std::move(api), {}};
    }

    return {nullptr, QStringLiteral("libmpv could not be loaded. Tried:\n  ") +
                         attempts.join(QStringLiteral("\n  "))};
}

const LoadResult& loadOnce() {
    static std::once_flag once;
    static LoadResult result;
    std::call_once(once, [] { result = loadLibrary(); });
    return result;
}

}  // namespace

MpvApi::MpvApi(Key) {}

MpvApi::~MpvApi() = default;

std::shared_ptr<const MpvApi> MpvApi::shared() {
    return loadOnce().api;
}

QString MpvApi::loadError() {
    return loadOnce().error;
}

}  // namespace halo::mpv

// A process the kill-and-relaunch test starts and then terminates: it begins
// one download and reports its progress on standard output until it is killed.
//
//   halo_download_probe <dataDir> <downloadRoot> <url> <connections>

#include "downloads/DownloadService.h"

#include <QCoreApplication>
#include <QTextStream>

using namespace halo::core::downloads;

namespace {

class MarkerProtector final : public DataProtector {
public:
    std::optional<QByteArray> protect(QByteArrayView plain) const override {
        return QByteArray("SEALED:") + plain.toByteArray();
    }
    std::optional<QByteArray> unprotect(QByteArrayView sealed) const override {
        if (!sealed.startsWith("SEALED:")) {
            return std::nullopt;
        }
        return sealed.sliced(7).toByteArray();
    }
};

}  // namespace

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    const QStringList args = app.arguments();
    if (args.size() != 5) {
        return 2;
    }
    const MarkerProtector protector;
    DownloadEngine::Options options;
    options.dataDir = args.at(1);
    options.downloadRoot = args.at(2);
    options.protector = &protector;
    options.account = QStringLiteral("account-one");
    options.spaceReserve = 1024;
    options.durableMs = 50;
    options.maxConnections = args.at(4).toInt();
    options.minSplitBytes = 200'000;
    options.rampInterval = std::chrono::milliseconds(15);
    DownloadService service(options);

    StartRequest request;
    request.media.videoId = QStringLiteral("tt1");
    request.media.itemId = QStringLiteral("movie:tt1");
    request.media.mediaType = QStringLiteral("movie");
    request.media.title = QStringLiteral("Test Film");
    request.media.filename = QStringLiteral("Test.Film.1080p.mkv");
    request.source.url = args.at(3);
    if (!std::holds_alternative<Started>(service.start(request, QStringLiteral("account-one")))) {
        return 3;
    }
    QTextStream out(stdout);
    QObject::connect(&service, &DownloadService::changed, &app, [&](const QString& jobId) {
        const auto record = service.find(jobId);
        if (record.has_value()) {
            out << "progress " << record->downloadedBytes << '\n';
            out.flush();
        }
    });
    return QCoreApplication::exec();
}

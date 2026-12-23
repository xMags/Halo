#pragma once

#include "art/LogoInk.h"

#include <QByteArray>
#include <QFutureWatcher>
#include <QHash>
#include <QNetworkAccessManager>
#include <QObject>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QtQml/qqmlregistration.h>

#include <map>
#include <memory>
#include <optional>

namespace halo::app {

/// Decides how the title page draws a title's logo (`useHeroLogo.ts`): as
/// drawn on the dark page, where a black one is inked as it loads
/// (`readableOnDark`); on the light page it fetches the logo once,
/// judges how light it is from a 96 px wide copy, and says whether to draw
/// it as is, in the page's ink, or to show the name instead
/// (`core/browse/HeroLogoPolicy`). GUI thread only; the pictures are decoded
/// on the global thread pool.
class HeroLogoJudge : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Created by the application")

    /// `pending` (being judged: draw nothing yet), `original`, `inked` or
    /// `name`.
    Q_PROPERTY(QString treatment READ treatment NOTIFY changed FINAL)

public:
    explicit HeroLogoJudge(QObject* parent = nullptr);

    [[nodiscard]] QString treatment() const { return treatment_; }

    /// Judges `url` for the page's theme; the answer arrives as `treatment`.
    Q_INVOKABLE void judge(const QString& url, bool lightTheme);
    /// Judges logos that will be asked for soon, such as a carousel's, so
    /// their answers are ready when they are; `treatment` is left alone.
    Q_INVOKABLE void prepare(const QStringList& urls, bool lightTheme);

signals:
    void changed();

private:
    /// Fetches and judges `url` once; the answer is remembered, and settles
    /// `treatment` if `url` is still the current logo.
    void fetch(const QString& url);
    /// Decodes and judges a fetched logo on the thread pool; the answer
    /// comes back here, and goes nowhere once this judge is gone.
    void judgeBytes(const QString& url, QByteArray bytes);
    /// Runs on a pool thread: the picture's size is read before anything is
    /// decoded, so a picture too large is never decoded at all.
    [[nodiscard]] static std::optional<LogoMeasure> judgedOf(const QByteArray& bytes);
    void answer(const QString& url, const std::optional<LogoMeasure>& judged);
    void settle(const QString& url, const std::optional<LogoMeasure>& judged);
    void setTreatment(const QString& treatment);
    void remember(const QString& url, const std::optional<LogoMeasure>& judged);

    QNetworkAccessManager network_;
    QString treatment_ = QStringLiteral("name");
    /// The logo the current answer is for; a reply for another is dropped.
    QString current_;
    /// Logos judged recently; nothing for one that could not be judged.
    QHash<QString, std::optional<LogoMeasure>> judged_;
    /// Oldest first, for letting the oldest go.
    QStringList order_;
    /// Logos being fetched, so one asked for twice is fetched once.
    QSet<QString> inFlight_;
    /// Logos being decoded, by address.
    std::map<QString, std::unique_ptr<QFutureWatcher<std::optional<LogoMeasure>>>> decoding_;
};

}  // namespace halo::app

#pragma once

#include "models/AppData.h"
#include "people/PeopleRows.h"

#include <QObject>
#include <QVariantList>
#include <QtQml/qqmlregistration.h>

namespace halo::app {

/// A person's page: who they are and their films and series, newest first,
/// filtered by the role they held. A credit opens its title page.
/// GUI thread only.
class PersonModel : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Created by the application")

    Q_PROPERTY(bool loading READ loading NOTIFY changed FINAL)
    Q_PROPERTY(QString error READ error NOTIFY changed FINAL)
    Q_PROPERTY(QString name READ name NOTIFY changed FINAL)
    Q_PROPERTY(QString photo READ photo NOTIFY changed FINAL)
    Q_PROPERTY(QString department READ department NOTIFY changed FINAL)
    Q_PROPERTY(QString biography READ biography NOTIFY changed FINAL)
    /// The role chips, each `{key, label}`: All, then those that have credits.
    Q_PROPERTY(QVariantList filters READ filters NOTIFY changed FINAL)
    Q_PROPERTY(QString filter READ filter NOTIFY changed FINAL)
    /// The credits the chip keeps: `{type, id, name, poster, line}`.
    Q_PROPERTY(QVariantList credits READ credits NOTIFY changed FINAL)
    /// Some credits could not be matched to a title in time.
    Q_PROPERTY(bool partial READ partial NOTIFY changed FINAL)

public:
    explicit PersonModel(AppData& data, QObject* parent = nullptr);

    [[nodiscard]] bool loading() const noexcept { return loading_; }
    [[nodiscard]] QString error() const { return error_; }
    [[nodiscard]] QString name() const { return name_; }
    [[nodiscard]] QString photo() const { return photo_; }
    [[nodiscard]] QString department() const { return department_; }
    [[nodiscard]] QString biography() const { return biography_; }
    [[nodiscard]] QVariantList filters() const { return filters_; }
    [[nodiscard]] QString filter() const { return filterKey_; }
    [[nodiscard]] QVariantList credits() const { return creditRows_; }
    [[nodiscard]] bool partial() const noexcept { return partial_; }

    Q_INVOKABLE void open(qint64 tmdbId);
    /// For a cast entry without a TMDB id: the person with exactly this name,
    /// the most popular of several. `photo` shows while they are looked up.
    /// Nobody by that name emits `nobodyByName` with IMDb's search for it.
    Q_INVOKABLE void openByName(const QString& name, const QString& photo);
    Q_INVOKABLE void setFilter(const QString& key);

signals:
    void changed();
    void nobodyByName(const QString& searchUrl);

private:
    /// Forgets the shown person and starts a new lookup; the new generation.
    quint64 begin();
    void fetch(qint64 tmdbId, quint64 generation);
    void fail(const QString& message);
    void rebuild();

    AppData& data_;
    quint64 generation_ = 0;
    core::Call call_;
    bool loading_ = false;
    QString error_;
    QString name_;
    QString photo_;
    QString department_;
    QString biography_;
    bool partial_ = false;
    QList<core::PersonCredit> credits_;
    QString filterKey_ = QStringLiteral("all");
    QVariantList filters_;
    QVariantList creditRows_;
};

}  // namespace halo::app

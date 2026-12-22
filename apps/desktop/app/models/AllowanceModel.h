#pragma once

#include "models/AppData.h"

#include <QObject>
#include <QTimer>
#include <QVariantMap>
#include <QtQml/qqmlregistration.h>

#include <optional>

namespace halo::app {

/// What the account may still play through the server's own sources: the
/// counter a page shows, and why its title cannot play. Empty without an
/// account and on a server without such rules, so a page simply shows
/// nothing. Asked again by itself when the counter is due to change.
/// GUI thread only.
class AllowanceModel : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Created by the application")

    /// `text`, `detail`, `segments`, `remaining` and `tone` (`normal`,
    /// `low`, `empty`); empty when there is nothing to count.
    Q_PROPERTY(QVariantMap meter READ meter NOTIFY changed FINAL)

public:
    /// How soon a question that got no answer is asked again.
    static constexpr int kRetryMilliseconds = 60'000;

    explicit AllowanceModel(AppData& data, QObject* parent = nullptr,
                            int retryMilliseconds = kRetryMilliseconds);

    [[nodiscard]] QVariantMap meter() const;
    [[nodiscard]] const std::optional<core::PlaybackNotice>& notice() const noexcept {
        return allowance_.notice;
    }

    /// Follows `videoId` from now on; an empty id follows the counter alone.
    Q_INVOKABLE void load(const QString& videoId = {});
    /// Asks again for the same, as after something played.
    Q_INVOKABLE void refresh();
    void clear();

signals:
    void changed();
    /// The server answered, whether or not anything changed.
    void answered();

private:
    void ask();
    void show(core::Allowance allowance);
    void scheduleRefresh();

    AppData& data_;
    core::Allowance allowance_;
    QString videoId_;
    /// Whether a page wants an answer at all.
    bool followed_ = false;
    quint64 generation_ = 0;
    int retryMilliseconds_;
    QTimer refreshTimer_;
};

}  // namespace halo::app

#pragma once

#include "api/PlaybackRules.h"

#include <QVariantMap>

#include <optional>

namespace halo::app {

/// A notice as QML reads it: `kind`, `title`, `text`, `label` and
/// `takeOvers` (`{label, screenId}`); empty for none.
[[nodiscard]] inline QVariantMap noticeMap(const std::optional<core::PlaybackNotice>& notice) {
    if (!notice.has_value()) {
        return {};
    }
    QVariantList takeOvers;
    for (const core::TakeOver& takeOver : notice->takeOvers) {
        takeOvers.append(QVariantMap{{QStringLiteral("label"), takeOver.label},
                                     {QStringLiteral("screenId"), takeOver.screenId}});
    }
    return {{QStringLiteral("kind"), notice->kind},
            {QStringLiteral("title"), notice->title},
            {QStringLiteral("text"), notice->text},
            {QStringLiteral("label"), notice->label},
            {QStringLiteral("takeOvers"), takeOvers}};
}

}  // namespace halo::app

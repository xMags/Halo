#pragma once

#include <QJsonObject>
#include <QVariantMap>

namespace halo::app {

/// The sources sheet's subject with what the title's meta says about it: the
/// show's name, the episode's own name as the title with its tag ("S1 E2"),
/// the poster and the runtime. What a download keeps, and what the sheet's
/// header shows, come from these. A field the meta has nothing for is left
/// as it was.
[[nodiscard]] QVariantMap completeSheetSubject(QVariantMap subject, const QJsonObject& meta);

/// Whether a subject lacks what `completeSheetSubject` would add: an episode
/// without its tag, or any title without its poster.
[[nodiscard]] bool sheetSubjectIncomplete(const QVariantMap& subject);

}  // namespace halo::app

#include "sync/Capabilities.h"

namespace halo::core {

namespace {
using Qt::Literals::StringLiterals::operator""_s;
}

Capabilities readCapabilities(const QJsonObject& answer) {
    const QJsonObject magnets = answer.value(u"magnets"_s).toObject();
    Capabilities capabilities;
    capabilities.people = answer.value(u"people"_s) == true;
    capabilities.lookup = answer.value(u"lookup"_s) == true;
    capabilities.magnets = magnets.value(u"enabled"_s) == true;
    capabilities.magnetsCachedOnly = magnets.value(u"cachedOnly"_s) != false;
    capabilities.playbackRules = answer.value(u"playbackRules"_s) == true;
    capabilities.playLinks = answer.value(u"playLinks"_s).toString();
    return capabilities;
}

}  // namespace halo::core

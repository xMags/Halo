#include "auth/AccountLabel.h"

namespace halo::core {

namespace {
using Qt::Literals::StringLiterals::operator""_s;
}

QString accountDisplayName(const QString& username) {
    if (username.isEmpty()) {
        return username;
    }
    return username.at(0).toUpper() + username.mid(1);
}

QString accountLabel(const Me* me) {
    if (me != nullptr && me->plan.has_value() && !me->plan->isEmpty()) {
        return me->plan->toUpper();
    }
    return me != nullptr && me->isAdmin ? u"ADMIN · HALO ACCOUNT"_s : u"HALO ACCOUNT"_s;
}

}  // namespace halo::core

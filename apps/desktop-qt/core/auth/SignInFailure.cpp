#include "auth/SignInFailure.h"

#include <QRegularExpression>

namespace halo::core {

namespace {
using Qt::Literals::StringLiterals::operator""_s;
}

SignInFailure loopbackWaitFailure(const QString& message) {
    static const QRegularExpression cancelled(u"cancelled"_s,
                                              QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression timedOut(u"timed out"_s,
                                             QRegularExpression::CaseInsensitiveOption);
    if (cancelled.match(message).hasMatch()) {
        return {SignInFailureKind::Cancelled, message};
    }
    if (timedOut.match(message).hasMatch()) {
        return {SignInFailureKind::Expired, message};
    }
    return {SignInFailureKind::Unreachable, message};
}

std::optional<SignInFailure> callbackFailure(const std::map<QString, QString>& params) {
    const auto error = params.find(u"error"_s);
    if (error == params.end() || error->second != u"access_denied"_s) {
        return std::nullopt;
    }
    const auto description = params.find(u"error_description"_s);
    return SignInFailure{SignInFailureKind::Declined,
                         description != params.end() && !description->second.isEmpty()
                             ? description->second
                             : u"Sign-in was declined"_s};
}

SignInFailure tokenEndpointFailure(const QString& code, const QString& description) {
    if (code == u"invalid_grant"_s) {
        return {SignInFailureKind::Expired, description.isEmpty() ? code : description};
    }
    return {SignInFailureKind::Refused, description.isEmpty() ? code : description};
}

LocalSignInProblem localSignInProblem(int status) noexcept {
    if (status == 401) {
        return LocalSignInProblem::BadCredentials;
    }
    if (status == 429) {
        return LocalSignInProblem::TooManyAttempts;
    }
    return LocalSignInProblem::CannotConnect;
}

}  // namespace halo::core

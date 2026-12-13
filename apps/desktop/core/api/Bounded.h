#pragma once

#include <cmath>
#include <concepts>
#include <limits>
#include <optional>

namespace halo::core {

/// `value` as a `T`, cut toward zero as `static_cast` would, or nothing when
/// it is not a number or does not fit. Numbers from add-ons and servers can
/// be anything ("10000000000000000000 GB", a season of 1e12), and casting a
/// double that does not fit is undefined behaviour: a negative size on
/// screen at best. Round first where rounding is wanted.
template <std::integral T>
[[nodiscard]] std::optional<T> boundedCast(double value) {
    if (!std::isfinite(value)) {
        return std::nullopt;
    }
    const double whole = std::trunc(value);
    // Exactly 2^digits: the first value past the largest `T`. The smallest
    // is its negative for a signed type, and zero for an unsigned one.
    const double past = std::ldexp(1.0, std::numeric_limits<T>::digits);
    const double lowest = std::numeric_limits<T>::is_signed ? -past : 0.0;
    if (whole < lowest || whole >= past) {
        return std::nullopt;
    }
    return static_cast<T>(whole);
}

}  // namespace halo::core

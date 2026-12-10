#pragma once

#include <algorithm>
#include <cmath>

namespace x17::utils {

/// Explicit numerical tolerance: |a - b| <= max(absolute, relative * max(|a|, |b|)).
struct Tolerance {
    double absolute{0.0};
    double relative{0.0};
};

[[nodiscard]] inline bool approxEqual(double a, double b, Tolerance tol) noexcept {
    if (!std::isfinite(a) || !std::isfinite(b)) {
        return false;
    }
    const double scale = std::max(std::abs(a), std::abs(b));
    return std::abs(a - b) <= std::max(tol.absolute, tol.relative * scale);
}

} // namespace x17::utils

#pragma once

#include <cmath>
#include <format>
#include <string>

namespace x17::utils {

/// Formats a value with a fixed number of significant digits ("%g" style).
[[nodiscard]] inline std::string formatSignificant(double value, int significantDigits) {
    if (!std::isfinite(value)) {
        return std::isnan(value) ? std::string{"NaN"} : (value > 0 ? std::string{"+inf"} : std::string{"-inf"});
    }
    return std::format("{:.{}g}", value, significantDigits);
}

} // namespace x17::utils

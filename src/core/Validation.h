#pragma once

#include <algorithm>
#include <string>
#include <string_view>
#include <vector>

namespace x17::core {

/// Outcome levels shared by parameter validation and (later) the PhysicsConsistencyEngine.
enum class ValidationSeverity {
    Valid,
    Warning,
    Invalid,
};

[[nodiscard]] constexpr std::string_view displayName(ValidationSeverity s) noexcept {
    switch (s) {
    case ValidationSeverity::Valid: return "Valid";
    case ValidationSeverity::Warning: return "Warning";
    case ValidationSeverity::Invalid: return "Invalid";
    }
    return "Unknown";
}

struct ValidationMessage {
    ValidationSeverity severity{ValidationSeverity::Valid};
    std::string field;
    std::string explanation;
};

/// Highest severity found in a list of messages (Valid when the list is empty).
[[nodiscard]] inline ValidationSeverity overallSeverity(const std::vector<ValidationMessage>& messages) noexcept {
    ValidationSeverity worst = ValidationSeverity::Valid;
    for (const auto& m : messages) {
        worst = std::max(worst, m.severity);
    }
    return worst;
}

} // namespace x17::core

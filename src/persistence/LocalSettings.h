#pragma once

#include "models/Workspace.h"

#include <expected>
#include <optional>
#include <string>

namespace x17::persistence {

[[nodiscard]] std::expected<std::optional<models::ThemePreference>, std::string>
loadThemePreference();

[[nodiscard]] std::expected<void, std::string> saveThemePreference(
    models::ThemePreference theme);

} // namespace x17::persistence

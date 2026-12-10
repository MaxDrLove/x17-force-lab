#pragma once

#include "controllers/ApplicationController.h"
#include "models/Workspace.h"

#include <functional>
#include <cstdint>
#include <string_view>

namespace x17::views {

/// Services offered by the shell (MainWindow) to the pages. Owned by MainWindow, which outlives its pages.
struct ShellServices {
    controllers::ApplicationController* controller{nullptr};
    std::uintptr_t nativeWindowHandle{};
    std::function<void(models::ThemePreference)> applyTheme;
    std::function<void(std::string_view pageTag)> navigateTo;
};

/// The shell passes a X17ForceLab::ShellContext as the Frame navigation parameter; each page
/// retrieves the services in OnNavigatedTo, so pages never reach for a global singleton.
/// Returns nullptr when the parameter is not a ShellContext.
[[nodiscard]] const ShellServices* shellServicesFrom(const winrt::Windows::Foundation::IInspectable& navigationParameter);

} // namespace x17::views
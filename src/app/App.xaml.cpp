#include "pch.h"

#include "App.xaml.h"
#include "MainWindow.xaml.h"
#include "persistence/LocalSettings.h"

#include <format>
#include <string>

namespace winrt::X17ForceLab::implementation {

namespace {

[[nodiscard]] std::string_view themeName(x17::models::ThemePreference theme) noexcept {
    switch (theme) {
    case x17::models::ThemePreference::System: return "system";
    case x17::models::ThemePreference::Light: return "light";
    case x17::models::ThemePreference::Dark: return "dark";
    }
    return "unknown";
}

} // namespace

App::App() {
    // The interface is authored in English only. Without this override, WinUI's built-in control
    // strings (TitleBar back button, InfoBar icons, ...) follow the Windows display language and
    // would mix languages, including for screen readers.
    try {
        Microsoft::Windows::Globalization::ApplicationLanguages::PrimaryLanguageOverride(L"en-US");
    } catch (const winrt::hresult_error& e) {
        OutputDebugStringW((L"X17 Force Lab: language override failed: " + e.message() + L"\n").c_str());
        m_startupWarnings.push_back("English language override failed: " + winrt::to_string(e.message()));
    }

    UnhandledException([this](const IInspectable&, const Microsoft::UI::Xaml::UnhandledExceptionEventArgs& e) {
        if (m_controller) {
            try {
                m_controller->logger().critical("app", std::format("Unhandled exception (HRESULT 0x{:08X}): {}",
                    static_cast<std::uint32_t>(e.Exception().value), winrt::to_string(e.Message())));
            } catch (...) {
                // The process is already failing; logging is best effort.
            }
        }
#if defined _DEBUG && !defined DISABLE_XAML_GENERATED_BREAK_ON_UNHANDLED_EXCEPTION
        if (IsDebuggerPresent()) {
            [[maybe_unused]] auto errorMessage = e.Message();
            __debugbreak();
        }
#endif
    });
}

void App::OnLaunched([[maybe_unused]] const Microsoft::UI::Xaml::LaunchActivatedEventArgs& args) {
    m_controller = std::make_unique<x17::controllers::ApplicationController>();
    auto& logger = m_controller->logger();
    logger.setSink([](const x17::core::LogEntry& entry) {
        if (IsDebuggerPresent()) {
            OutputDebugStringW((L"X17 Force Lab: " + winrt::to_hstring(x17::core::formatLogEntry(entry)) + L"\n").c_str());
        }
    });
    const auto& build = m_controller->buildInfo();
    logger.info("app", std::format("X17 Force Lab {} started ({}, {}; {}; {})", build.softwareVersion,
                                   build.configuration, build.architecture, build.compiler, build.cppStandard));
    for (const auto& warning : m_startupWarnings) {
        logger.warning("app", warning);
    }
    m_startupWarnings.clear();

    const auto savedTheme = x17::persistence::loadThemePreference();
    if (savedTheme && *savedTheme) {
        m_controller->settings().setTheme(**savedTheme);
        logger.debug("settings", std::format("Saved theme preference loaded ({})", themeName(**savedTheme)));
    } else if (!savedTheme) {
        logger.warning("settings", std::format("Saved theme preference not loaded: {}", savedTheme.error()));
    } else {
        logger.debug("settings", "No saved theme preference; the system theme is used");
    }

    auto window = winrt::make_self<MainWindow>();
    window->Initialize(*m_controller);
    m_window = *window;
    m_window.Activate();
}

} // namespace winrt::X17ForceLab::implementation

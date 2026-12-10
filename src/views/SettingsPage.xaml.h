#pragma once

#include "SettingsPage.g.h"
#include "PageHost.h"

#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

namespace winrt::X17ForceLab::implementation {

struct SettingsPage : SettingsPageT<SettingsPage> {
    SettingsPage() = default;

    void OnNavigatedTo(const Microsoft::UI::Xaml::Navigation::NavigationEventArgs& args);
    void OnNavigatedFrom(const Microsoft::UI::Xaml::Navigation::NavigationEventArgs& args);
    void Attach(const x17::views::ShellServices& services);

    void ThemeSelector_SelectionChanged(const IInspectable& sender, const Microsoft::UI::Xaml::Controls::SelectionChangedEventArgs& args);
    void RunValidationButton_Click(const IInspectable& sender, const Microsoft::UI::Xaml::RoutedEventArgs& args);
    void CancelValidationButton_Click(const IInspectable& sender, const Microsoft::UI::Xaml::RoutedEventArgs& args);
    void ShowConsoleToggle_Toggled(const IInspectable& sender, const Microsoft::UI::Xaml::RoutedEventArgs& args);
    void LogLevelFilter_SelectionChanged(const IInspectable& sender, const Microsoft::UI::Xaml::Controls::SelectionChangedEventArgs& args);
    void CopyLogButton_Click(const IInspectable& sender, const Microsoft::UI::Xaml::RoutedEventArgs& args);
    void ClearLogButton_Click(const IInspectable& sender, const Microsoft::UI::Xaml::RoutedEventArgs& args);
    void RefreshComputeButton_Click(const IInspectable&, const Microsoft::UI::Xaml::RoutedEventArgs&);

private:
    void RefreshValidation();
    void RefreshCompute();
    void RefreshLog(bool force);
    [[nodiscard]] x17::core::LogLevel SelectedLogLevel();

    x17::views::ShellServices m_services;
    bool m_loading{false};
    Microsoft::UI::Dispatching::DispatcherQueueTimer m_validationTimer{nullptr};
    std::shared_ptr<const std::vector<x17::diagnostics::ValidationResult>> m_displayedValidation;
    Microsoft::UI::Dispatching::DispatcherQueueTimer m_logTimer{nullptr};
    // State of the displayed console: last sequence, retained count and level filter.
    std::uint64_t m_displayedLogSequence{};
    std::size_t m_displayedLogSize{};
    std::optional<x17::core::LogLevel> m_displayedLogLevel;
};

} // namespace winrt::X17ForceLab::implementation

namespace winrt::X17ForceLab::factory_implementation {

struct SettingsPage : SettingsPageT<SettingsPage, implementation::SettingsPage> {};

} // namespace winrt::X17ForceLab::factory_implementation

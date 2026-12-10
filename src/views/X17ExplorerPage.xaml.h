#pragma once

#include "X17ExplorerPage.g.h"
#include "PageHost.h"

namespace winrt::X17ForceLab::implementation {

/// Editor of the hypothetical X17 parameters. Validation and storage are delegated to
/// x17::controllers::X17ParametersController; this class only moves values between
/// controls and the controller.
struct X17ExplorerPage : X17ExplorerPageT<X17ExplorerPage> {
    X17ExplorerPage() = default;

    void OnNavigatedTo(const Microsoft::UI::Xaml::Navigation::NavigationEventArgs& args);
    void Attach(const x17::views::ShellServices& services);

    void SpinParityBox_SelectionChanged(const IInspectable& sender, const Microsoft::UI::Xaml::Controls::SelectionChangedEventArgs& args);
    void ParameterBox_ValueChanged(const Microsoft::UI::Xaml::Controls::NumberBox& sender,
                                   const Microsoft::UI::Xaml::Controls::NumberBoxValueChangedEventArgs& args);
    void ApplyButton_Click(const IInspectable& sender, const Microsoft::UI::Xaml::RoutedEventArgs& args);
    void ResetButton_Click(const IInspectable& sender, const Microsoft::UI::Xaml::RoutedEventArgs& args);
    void RecheckButton_Click(const IInspectable& sender, const Microsoft::UI::Xaml::RoutedEventArgs& args);

private:
    void ConfigureNumberBoxes();
    void LoadFromController();
    [[nodiscard]] x17::controllers::X17ParameterInput ReadInput();
    void Refresh();
    void RefreshConsistency();

    x17::views::ShellServices m_services;
    bool m_loading{false};
};

} // namespace winrt::X17ForceLab::implementation

namespace winrt::X17ForceLab::factory_implementation {

struct X17ExplorerPage : X17ExplorerPageT<X17ExplorerPage, implementation::X17ExplorerPage> {};

} // namespace winrt::X17ForceLab::factory_implementation

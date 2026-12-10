#pragma once

#include "ParameterSpacePage.g.h"
#include "PageHost.h"

namespace winrt::X17ForceLab::implementation {

struct ParameterSpacePage : ParameterSpacePageT<ParameterSpacePage> {
    ParameterSpacePage() = default;

    void OnNavigatedTo(const Microsoft::UI::Xaml::Navigation::NavigationEventArgs& args);
    void Attach(const x17::views::ShellServices& services);
    void DimensionBox_SelectionChanged(const IInspectable&, const Microsoft::UI::Xaml::Controls::SelectionChangedEventArgs&);
    void RunScanButton_Click(const IInspectable&, const Microsoft::UI::Xaml::RoutedEventArgs&);

private:
    void UpdateDimensionVisibility();
    x17::views::ShellServices m_services{};
};

} // namespace winrt::X17ForceLab::implementation

namespace winrt::X17ForceLab::factory_implementation {

struct ParameterSpacePage : ParameterSpacePageT<ParameterSpacePage, implementation::ParameterSpacePage> {};

} // namespace winrt::X17ForceLab::factory_implementation

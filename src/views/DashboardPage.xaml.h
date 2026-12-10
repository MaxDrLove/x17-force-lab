#pragma once

#include "DashboardPage.g.h"
#include "PageHost.h"

namespace winrt::X17ForceLab::implementation {

struct DashboardPage : DashboardPageT<DashboardPage> {
    DashboardPage() = default;

    void OnNavigatedTo(const Microsoft::UI::Xaml::Navigation::NavigationEventArgs& args);
    void Attach(const x17::views::ShellServices& services);

    void ConfigureButton_Click(const IInspectable& sender, const Microsoft::UI::Xaml::RoutedEventArgs& args);
    void ResultsButton_Click(const IInspectable& sender, const Microsoft::UI::Xaml::RoutedEventArgs& args);
    void RunBundledAnalysesButton_Click(const IInspectable&, const Microsoft::UI::Xaml::RoutedEventArgs&);
    void PlanDiscoveryButton_Click(const IInspectable&, const Microsoft::UI::Xaml::RoutedEventArgs&);
    void ResearchButton_Click(const IInspectable&, const Microsoft::UI::Xaml::RoutedEventArgs&);
    void DataButton_Click(const IInspectable&, const Microsoft::UI::Xaml::RoutedEventArgs&);

private:
    void Render();

    x17::views::ShellServices m_services;
};

} // namespace winrt::X17ForceLab::implementation

namespace winrt::X17ForceLab::factory_implementation {

struct DashboardPage : DashboardPageT<DashboardPage, implementation::DashboardPage> {};

} // namespace winrt::X17ForceLab::factory_implementation

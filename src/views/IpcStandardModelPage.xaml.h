#pragma once

#include "IpcStandardModelPage.g.h"
#include "PageHost.h"
#include "physics/IPCModel.h"
#include "visualization/Chart.h"

#include <optional>

namespace winrt::X17ForceLab::implementation {

/// Displays the explicitly approximate, controller-backed IPC spectrum.
struct IpcStandardModelPage : IpcStandardModelPageT<IpcStandardModelPage> {
    IpcStandardModelPage() = default;

    void OnNavigatedTo(const Microsoft::UI::Xaml::Navigation::NavigationEventArgs& args);
    void Attach(const x17::views::ShellServices& services);
    void CalculateButton_Click(
        const IInspectable& sender, const Microsoft::UI::Xaml::RoutedEventArgs& args);
    void SpectrumCanvas_SizeChanged(
        const IInspectable& sender, const Microsoft::UI::Xaml::SizeChangedEventArgs& args);

private:
    void BuildSpectrumChart(const x17::physics::IpcResult& result);
    void RenderSpectrum();

    x17::views::ShellServices m_services;
    std::optional<x17::visualization::Chart> m_chart;
    std::optional<x17::visualization::ChartViewport> m_viewport;
};

} // namespace winrt::X17ForceLab::implementation

namespace winrt::X17ForceLab::factory_implementation {

struct IpcStandardModelPage : IpcStandardModelPageT<IpcStandardModelPage, implementation::IpcStandardModelPage> {};

} // namespace winrt::X17ForceLab::factory_implementation

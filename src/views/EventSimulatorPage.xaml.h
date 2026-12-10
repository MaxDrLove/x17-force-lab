#pragma once

#include "EventSimulatorPage.g.h"
#include "ChartRenderer.h"
#include "PageHost.h"
#include "visualization/Chart.h"

#include <memory>
#include <optional>
#include <string_view>

namespace winrt::X17ForceLab::implementation {

/// Runs and presents the Monte Carlo event generator through the simulation controller.
struct EventSimulatorPage : EventSimulatorPageT<EventSimulatorPage> {
    EventSimulatorPage() = default;

    enum class ChartExportFormat {
        Csv,
        Png,
        Svg,
    };

    void OnNavigatedTo(const Microsoft::UI::Xaml::Navigation::NavigationEventArgs& args);
    void Attach(const x17::views::ShellServices& services);
    void RunButton_Click(const IInspectable& sender, const Microsoft::UI::Xaml::RoutedEventArgs& args);
    void CancelButton_Click(const IInspectable& sender, const Microsoft::UI::Xaml::RoutedEventArgs& args);
    void PhysicsSetting_SelectionChanged(
        const IInspectable& sender,
        const Microsoft::UI::Xaml::Controls::SelectionChangedEventArgs& args);
    void DetectorToggle_Toggled(const IInspectable& sender, const Microsoft::UI::Xaml::RoutedEventArgs& args);
    void DeadRegionCheckBox_Changed(const IInspectable& sender, const Microsoft::UI::Xaml::RoutedEventArgs& args);
    void ChartTypeSelector_SelectionChanged(
        const IInspectable& sender,
        const Microsoft::UI::Xaml::Controls::SelectionChangedEventArgs& args);
    void ChartScaleSelector_SelectionChanged(
        const IInspectable& sender,
        const Microsoft::UI::Xaml::Controls::SelectionChangedEventArgs& args);
    void ChartSeriesCheckBox_Checked(
        const IInspectable& sender, const Microsoft::UI::Xaml::RoutedEventArgs& args);
    void ChartSeriesCheckBox_Unchecked(
        const IInspectable& sender, const Microsoft::UI::Xaml::RoutedEventArgs& args);
    void ZoomInButton_Click(const IInspectable& sender, const Microsoft::UI::Xaml::RoutedEventArgs& args);
    void ZoomOutButton_Click(const IInspectable& sender, const Microsoft::UI::Xaml::RoutedEventArgs& args);
    void ResetChartButton_Click(const IInspectable& sender, const Microsoft::UI::Xaml::RoutedEventArgs& args);
    void ExportCsvButton_Click(
        const IInspectable& sender, const Microsoft::UI::Xaml::RoutedEventArgs& args);
    void ExportSvgButton_Click(
        const IInspectable& sender, const Microsoft::UI::Xaml::RoutedEventArgs& args);
    void ExportPngButton_Click(
        const IInspectable& sender, const Microsoft::UI::Xaml::RoutedEventArgs& args);
    void ChartCanvas_SizeChanged(
        const IInspectable& sender, const Microsoft::UI::Xaml::SizeChangedEventArgs& args);
    void ChartCanvas_PointerMoved(
        const IInspectable& sender, const Microsoft::UI::Xaml::Input::PointerRoutedEventArgs& args);
    void ChartCanvas_PointerPressed(
        const IInspectable& sender, const Microsoft::UI::Xaml::Input::PointerRoutedEventArgs& args);
    void ChartCanvas_PointerReleased(
        const IInspectable& sender, const Microsoft::UI::Xaml::Input::PointerRoutedEventArgs& args);
    void ChartCanvas_PointerCanceled(
        const IInspectable& sender, const Microsoft::UI::Xaml::Input::PointerRoutedEventArgs& args);
    void ChartCanvas_PointerWheelChanged(
        const IInspectable& sender, const Microsoft::UI::Xaml::Input::PointerRoutedEventArgs& args);

private:
    void EnsureProgressTimer();
    void RefreshSimulation();
    void ShowError(std::wstring_view title, std::wstring_view message);
    void LoadSettings(const x17::models::SimulationSettings& settings);
    [[nodiscard]] std::optional<x17::models::SimulationSettings> ReadSettings();
    void UpdateSettingsAvailability();
    void ShowResultDetails(const x17::controllers::SimulationSnapshot& snapshot);
    void DisableChart(std::wstring_view message);
    void BuildSelectedChart();
    void RenderChart();
    void SetChartSeriesVisible(bool visible);
    void UpdateChartTooltip(x17::visualization::ScreenPoint pointer);
    winrt::fire_and_forget ExportChartAsync(ChartExportFormat format);

    x17::views::ShellServices m_services;
    Microsoft::UI::Dispatching::DispatcherQueueTimer m_progressTimer{nullptr};
    std::shared_ptr<const x17::simulation::MonteCarloResult> m_displayedResult;
    double m_displayedParentMassMeV{};
    std::optional<x17::visualization::Chart> m_chart;
    std::optional<x17::visualization::ChartViewport> m_chartViewport;
    std::optional<x17::views::RenderedChart> m_rendered;
    std::vector<x17::simulation::DeadRegion> m_additionalDeadRegions;
    x17::visualization::ScreenPoint m_lastPointer;
    bool m_draggingChart{false};
};

} // namespace winrt::X17ForceLab::implementation

namespace winrt::X17ForceLab::factory_implementation {

struct EventSimulatorPage : EventSimulatorPageT<EventSimulatorPage, implementation::EventSimulatorPage> {};

} // namespace winrt::X17ForceLab::factory_implementation

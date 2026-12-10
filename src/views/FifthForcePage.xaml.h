#pragma once

#include "FifthForcePage.g.h"
#include "ChartRenderer.h"
#include "PageHost.h"
#include "controllers/FifthForceController.h"
#include "visualization/Chart.h"

#include <optional>

namespace winrt::X17ForceLab::implementation {

struct FifthForcePage : FifthForcePageT<FifthForcePage> {
    FifthForcePage() = default;

    void OnNavigatedTo(const Microsoft::UI::Xaml::Navigation::NavigationEventArgs& args);
    void Attach(const x17::views::ShellServices& services);
    void CalculatePotentialButton_Click(const IInspectable&, const Microsoft::UI::Xaml::RoutedEventArgs&);
    void PlotCurvesButton_Click(const IInspectable&, const Microsoft::UI::Xaml::RoutedEventArgs&);
    void CurveScale_SelectionChanged(const IInspectable&, const Microsoft::UI::Xaml::Controls::SelectionChangedEventArgs&);
    void ExportCurvesCsvButton_Click(const IInspectable&, const Microsoft::UI::Xaml::RoutedEventArgs&);
    void ExportCurvesSvgButton_Click(const IInspectable&, const Microsoft::UI::Xaml::RoutedEventArgs&);
    void CurvesCanvas_SizeChanged(const IInspectable&, const Microsoft::UI::Xaml::SizeChangedEventArgs&);
    void CurvesCanvas_PointerMoved(const IInspectable&, const Microsoft::UI::Xaml::Input::PointerRoutedEventArgs& args);

private:
    void BuildCurvesChart();
    void RenderCurves();
    void ShowCurvesError(const hstring& message);
    winrt::fire_and_forget ExportCurvesAsync(bool svg);

    x17::views::ShellServices m_services{};
    std::optional<x17::controllers::PotentialCurveSet> m_curves;
    std::optional<x17::visualization::Chart> m_curvesChart;
    std::optional<x17::visualization::ChartViewport> m_curvesViewport;
    std::optional<x17::views::RenderedChart> m_curvesRendered;
};

} // namespace winrt::X17ForceLab::implementation

namespace winrt::X17ForceLab::factory_implementation {

struct FifthForcePage : FifthForcePageT<FifthForcePage, implementation::FifthForcePage> {};

} // namespace winrt::X17ForceLab::factory_implementation

#include "pch.h"

#include "ParameterSpacePage.xaml.h"
#if __has_include("ParameterSpacePage.g.cpp")
#include "ParameterSpacePage.g.cpp"
#endif

#include "PageCommon.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <format>
#include <string>
#include <vector>

namespace winrt::X17ForceLab::implementation {

void ParameterSpacePage::OnNavigatedTo(const Microsoft::UI::Xaml::Navigation::NavigationEventArgs& args) {
    if (const auto* services = x17::views::shellServicesFrom(args.Parameter())) {
        Attach(*services);
    }
}

void ParameterSpacePage::Attach(const x17::views::ShellServices& services) {
    m_services = services;
    const auto& page = m_services.controller->navigation().descriptor(x17::controllers::PageId::ParameterSpace);
    x17::views::applyHeader(page, PageTitle(), PageSubtitle());
    UpdateDimensionVisibility();
}

void ParameterSpacePage::DimensionBox_SelectionChanged(
    const IInspectable&, const Microsoft::UI::Xaml::Controls::SelectionChangedEventArgs&) {
    UpdateDimensionVisibility();
}

void ParameterSpacePage::UpdateDimensionVisibility() {
    const auto yAxisRow = YAxisRow();
    const auto zAxisRow = ZAxisRow();
    if (!yAxisRow || !zAxisRow) {
        return;
    }
    const int dimensions = DimensionBox().SelectedIndex() + 1;
    yAxisRow.Visibility(dimensions >= 2
        ? Microsoft::UI::Xaml::Visibility::Visible
        : Microsoft::UI::Xaml::Visibility::Collapsed);
    zAxisRow.Visibility(dimensions >= 3
        ? Microsoft::UI::Xaml::Visibility::Visible
        : Microsoft::UI::Xaml::Visibility::Collapsed);
}

void ParameterSpacePage::RunScanButton_Click(
    const IInspectable&, const Microsoft::UI::Xaml::RoutedEventArgs&) {
    constexpr std::array axes{
        x17::optimization::ParameterAxis::MassMeV,
        x17::optimization::ParameterAxis::WidthMeV,
        x17::optimization::ParameterAxis::ElectronCoupling,
        x17::optimization::ParameterAxis::ProtonCoupling,
        x17::optimization::ParameterAxis::NeutronCoupling,
        x17::optimization::ParameterAxis::ProtonNeutronCouplingRatio,
        x17::optimization::ParameterAxis::BranchingRatioToElectrons};
    const auto dimensionCount = static_cast<std::size_t>(DimensionBox().SelectedIndex() + 1);
    const std::array<int, 3> selected{
        XAxisBox().SelectedIndex(), YAxisBox().SelectedIndex(), ZAxisBox().SelectedIndex()};
    const std::array<std::array<double, 3>, 3> values{{
        {XMinimumBox().Value(), XMaximumBox().Value(), XSamplesBox().Value()},
        {YMinimumBox().Value(), YMaximumBox().Value(), YSamplesBox().Value()},
        {ZMinimumBox().Value(), ZMaximumBox().Value(), ZSamplesBox().Value()}}};

    std::vector<x17::optimization::ScanAxis> configuration;
    configuration.reserve(dimensionCount);
    for (std::size_t i = 0; i < dimensionCount; ++i) {
        if (selected[i] < 0 || static_cast<std::size_t>(selected[i]) >= axes.size()) {
            ScanErrorInfoBar().Message(L"Select a parameter for each active axis.");
            ScanErrorInfoBar().IsOpen(true);
            ScanSummaryText().Text(L"No scan result produced.");
            ScanResultsText().Text(L"");
            return;
        }
        const double count = values[i][2];
        if (!std::isfinite(count) || std::floor(count) != count ||
            count < 2.0 || count > static_cast<double>(x17::optimization::ParameterSpaceExplorer::MaximumSamplesPerAxis)) {
            ScanErrorInfoBar().Message(L"Each active axis needs an integer sample count from 2 to 10000.");
            ScanErrorInfoBar().IsOpen(true);
            ScanSummaryText().Text(L"No scan result produced.");
            ScanResultsText().Text(L"");
            return;
        }
        configuration.push_back({
            axes[static_cast<std::size_t>(selected[i])],
            values[i][0],
            values[i][1],
            static_cast<std::size_t>(count)});
    }

    const auto result = m_services.controller->parameterSpace().scan(configuration);
    if (!result) {
        ScanErrorInfoBar().Message(to_hstring(x17::optimization::describe(result.error())));
        ScanErrorInfoBar().IsOpen(true);
        ScanSummaryText().Text(L"No scan result produced.");
        ScanResultsText().Text(L"");
        return;
    }

    ScanErrorInfoBar().IsOpen(false);
    const auto count = result->points.size();
    ScanSummaryText().Text(to_hstring(std::format(
        "{}D scan: {} grid points. All {} points are UNKNOWN / NOT EVALUATED because no cited experimental constraints are loaded.",
        dimensionCount, count, count)));
    std::string rows{"Point"};
    for (std::size_t i = 0; i < dimensionCount; ++i) {
        rows += std::format(" | {} [{}]", x17::optimization::parameterAxisName(result->axes[i].parameter),
            x17::optimization::parameterAxisUnit(result->axes[i].parameter));
    }
    rows += " | Classification\n";
    const auto displayCount = std::min<std::size_t>(count, 120);
    for (std::size_t pointIndex = 0; pointIndex < displayCount; ++pointIndex) {
        rows += std::format("{}", pointIndex + 1);
        for (const double value : result->points[pointIndex].values) {
            rows += std::format(" | {:.6g}", value);
        }
        rows += std::format(" | {}\n", x17::optimization::describe(result->points[pointIndex].classification));
    }
    if (displayCount < count) {
        rows += std::format("\nShowing first {} of {} grid points.", displayCount, count);
    }
    ScanResultsText().Text(to_hstring(rows));
}

} // namespace winrt::X17ForceLab::implementation

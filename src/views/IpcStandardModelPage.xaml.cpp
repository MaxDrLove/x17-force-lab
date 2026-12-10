#include "pch.h"

#include "IpcStandardModelPage.xaml.h"
#if __has_include("IpcStandardModelPage.g.cpp")
#include "IpcStandardModelPage.g.cpp"
#endif

#include "ChartRenderer.h"
#include "PageCommon.h"
#include "physics/Constants.h"

#include <algorithm>
#include <format>
#include <string>
#include <vector>

namespace mux = winrt::Microsoft::UI::Xaml;
namespace muxc = winrt::Microsoft::UI::Xaml::Controls;
namespace physics = x17::physics;

namespace winrt::X17ForceLab::implementation {

namespace {

std::string_view multipolarityName(physics::IpcMultipolarity multipolarity) noexcept {
    switch (multipolarity) {
    case physics::IpcMultipolarity::E0: return "E0";
    case physics::IpcMultipolarity::E1: return "E1";
    case physics::IpcMultipolarity::M1: return "M1";
    }
    return "Unknown";
}

} // namespace

void IpcStandardModelPage::OnNavigatedTo(
    const Microsoft::UI::Xaml::Navigation::NavigationEventArgs& args) {
    if (const auto* services = x17::views::shellServicesFrom(args.Parameter())) {
        Attach(*services);
    }
}

void IpcStandardModelPage::Attach(const x17::views::ShellServices& services) {
    m_services = services;
    const auto& page = m_services.controller->navigation().descriptor(
        x17::controllers::PageId::IpcStandardModel);
    x17::views::applyHeader(page, PageTitle(), PageSubtitle());
    ResultSummaryText().Text(L"No approximate spectrum has been calculated.");
}

void IpcStandardModelPage::CalculateButton_Click(
    const IInspectable&, const mux::RoutedEventArgs&) {
    physics::IpcMultipolarity multipolarity;
    switch (MultipolaritySelector().SelectedIndex()) {
    case 0: multipolarity = physics::IpcMultipolarity::E0; break;
    case 1: multipolarity = physics::IpcMultipolarity::E1; break;
    case 2: multipolarity = physics::IpcMultipolarity::M1; break;
    default:
        CalculationErrorInfoBar().Message(L"Select E0, E1 or M1 multipolarity.");
        CalculationErrorInfoBar().IsOpen(true);
        return;
    }

    const auto result = m_services.controller->ipc().calculate(x17::controllers::IpcInput{
        .multipolarity = multipolarity,
        .transitionEnergyMeV = TransitionEnergyBox().Value(),
        .finalNucleusMassMeVc2 = FinalNucleusMassBox().Value(),
        .chargeRadiusFm = ChargeRadiusBox().Value(),
        .reducedTransitionAmplitude = TransitionAmplitudeBox().Value(),
        .detectorAcceptance = DetectorAcceptanceBox().Value(),
        .binCount = 100});
    if (!result) {
        m_chart.reset();
        m_viewport.reset();
        SpectrumTitleText().Text(L"");
        ResultSummaryText().Text(L"No result produced; correct the inputs and try again.");
        CalculationErrorInfoBar().Message(to_hstring(physics::describe(result.error())));
        CalculationErrorInfoBar().IsOpen(true);
        RenderSpectrum();
        return;
    }

    CalculationErrorInfoBar().IsOpen(false);
    ResultSummaryText().Text(to_hstring(std::format(
        "{} | THEORY | Approximate model | Relative yield: {:.6g} a.u. | "
        "Accepted: {:.6g} a.u. ({:.3g} acceptance)",
        multipolarityName(multipolarity), result->producedRelativeYield,
        result->acceptedRelativeYield, result->detectorAcceptance)));
    BuildSpectrumChart(*result);
}

void IpcStandardModelPage::BuildSpectrumChart(const physics::IpcResult& result) {
    std::vector<x17::visualization::Point> points;
    points.reserve(result.spectrum.size());
    double maximumDensity = 0.0;
    for (const auto& bin : result.spectrum) {
        const double density = bin.acceptedDensityPerMeV;
        points.push_back({bin.pairInvariantMass.value(), density});
        maximumDensity = std::max(maximumDensity, density);
    }
    const double upperMass = result.transitionEnergy.value();
    const double upperDensity = maximumDensity > 0.0 ? maximumDensity * 1.1 : 1.0;
    std::vector<x17::visualization::Series> series;
    series.push_back({
        .id = "ipc-spectrum",
        .label = "Approximate IPC",
        .provenance = x17::core::Provenance::TheoreticalInterpretation,
        .points = std::move(points)});
    auto chart = x17::visualization::makeLinePlot(
        "Approximate IPC pair-mass spectrum",
        "Parametric phase-space prototype; not an absolute conversion coefficient.",
        std::move(series),
        {"Pair invariant mass", "MeV/c²",
            x17::physics::constants::electronPairThreshold.value(), upperMass},
        {"Accepted relative differential weight", "a.u./MeV", 0.0, upperDensity});
    if (!chart) {
        m_chart.reset();
        m_viewport.reset();
        SpectrumTitleText().Text(L"");
        CalculationErrorInfoBar().Message(to_hstring(
            x17::visualization::describe(chart.error())));
        CalculationErrorInfoBar().IsOpen(true);
        RenderSpectrum();
        return;
    }

    m_chart = std::move(*chart);
    m_viewport.emplace(*m_chart);
    SpectrumTitleText().Text(to_hstring(std::format(
        "{} transition | Approximate model | THEORY",
        multipolarityName(result.multipolarity))));
    RenderSpectrum();
}

void IpcStandardModelPage::SpectrumCanvas_SizeChanged(
    const IInspectable&, const mux::SizeChangedEventArgs&) {
    RenderSpectrum();
}

void IpcStandardModelPage::RenderSpectrum() {
    if (!m_chart || !m_viewport) {
        SpectrumCanvas().Children().Clear();
        return;
    }
    (void)x17::views::renderChart(SpectrumCanvas(), *m_chart, *m_viewport);
}

} // namespace winrt::X17ForceLab::implementation

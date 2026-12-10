#include "pch.h"

#include "FifthForcePage.xaml.h"
#if __has_include("FifthForcePage.g.cpp")
#include "FifthForcePage.g.cpp"
#endif

#include "PageCommon.h"

#include <array>
#include <cmath>
#include <format>
#include <optional>
#include <string>
#include <string_view>

#include <shobjidl_core.h>
#include <winrt/Microsoft.UI.Input.h>
#include <winrt/Windows.Storage.h>
#include <winrt/Windows.Storage.Pickers.h>

namespace {

constexpr std::array kMediatorKinds{
    x17::physics::MediatorKind::Scalar,
    x17::physics::MediatorKind::Pseudoscalar,
    x17::physics::MediatorKind::Vector,
    x17::physics::MediatorKind::AxialVector};

[[nodiscard]] std::optional<double> optionalValue(double value) {
    return std::isnan(value) ? std::nullopt : std::optional<double>{value};
}

[[nodiscard]] x17::visualization::AxisScale selectedScale(const winrt::Microsoft::UI::Xaml::Controls::ComboBox& box) {
    return box.SelectedIndex() == 0 ? x17::visualization::AxisScale::Linear : x17::visualization::AxisScale::Logarithmic;
}

} // namespace

namespace winrt::X17ForceLab::implementation {

void FifthForcePage::OnNavigatedTo(const Microsoft::UI::Xaml::Navigation::NavigationEventArgs& args) {
    if (const auto* services = x17::views::shellServicesFrom(args.Parameter())) {
        Attach(*services);
    }
}

void FifthForcePage::Attach(const x17::views::ShellServices& services) {
    m_services = services;
    const auto& page = m_services.controller->navigation().descriptor(x17::controllers::PageId::FifthForce);
    x17::views::applyHeader(page, PageTitle(), PageSubtitle());
}

void FifthForcePage::CalculatePotentialButton_Click(
    const IInspectable&, const Microsoft::UI::Xaml::RoutedEventArgs&) {
    const auto& mediatorKinds = kMediatorKinds;
    constexpr std::array mediatorNames{
        std::string_view{"Scalar"},
        std::string_view{"Pseudoscalar"},
        std::string_view{"Vector"},
        std::string_view{"Axial vector"}};
    constexpr std::array species{
        x17::physics::FermionSpecies::Electron,
        x17::physics::FermionSpecies::Proton,
        x17::physics::FermionSpecies::Neutron};
    const int mediatorIndex = MediatorTypeBox().SelectedIndex();
    const int sourceIndex = SourceSpeciesBox().SelectedIndex();
    const int testIndex = TestSpeciesBox().SelectedIndex();
    if (mediatorIndex < 0 || static_cast<std::size_t>(mediatorIndex) >= mediatorKinds.size() ||
        sourceIndex < 0 || static_cast<std::size_t>(sourceIndex) >= species.size() ||
        testIndex < 0 || static_cast<std::size_t>(testIndex) >= species.size()) {
        PotentialErrorInfoBar().Message(L"Select a mediator model, source particle and test particle.");
        PotentialErrorInfoBar().IsOpen(true);
        PotentialSummaryText().Text(L"No potential result produced.");
        PotentialDetailsText().Text(L"");
        return;
    }

    const x17::controllers::FifthForceInput input{
        .mediator = mediatorKinds[static_cast<std::size_t>(mediatorIndex)],
        .source = species[static_cast<std::size_t>(sourceIndex)],
        .testParticle = species[static_cast<std::size_t>(testIndex)],
        .massMeV = MediatorMassBox().Value(),
        .widthMeV = optionalValue(MediatorWidthBox().Value()),
        .electronCoupling = optionalValue(ElectronCouplingBox().Value()),
        .protonCoupling = optionalValue(ProtonCouplingBox().Value()),
        .neutronCoupling = optionalValue(NeutronCouplingBox().Value()),
        .separationFm = SeparationBox().Value()};
    const auto result = m_services.controller->fifthForce().calculate(input);
    if (!result) {
        PotentialErrorInfoBar().Message(to_hstring(
            x17::physics::describe(result.error())));
        PotentialErrorInfoBar().IsOpen(true);
        PotentialSummaryText().Text(L"No potential result produced.");
        PotentialDetailsText().Text(L"");
        return;
    }

    PotentialErrorInfoBar().IsOpen(false);
    PotentialSummaryText().Text(to_hstring(std::format(
        "{} mediator | spin {} | parity {} | interaction range {:.6g} fm",
        mediatorNames[static_cast<std::size_t>(mediatorIndex)], result->spin,
        x17::physics::describe(result->parity),
        result->potential.range.value())));
    PotentialDetailsText().Text(to_hstring(std::format(
        "V_ij({:.6g} fm) = {:+.8g} MeV | COMPUTED from USER INPUT | "
        "Central static Yukawa potential; no spin-dependent, detector or experimental constraints.",
        input.separationFm, result->potential.potential.value())));
}

void FifthForcePage::PlotCurvesButton_Click(const IInspectable&, const Microsoft::UI::Xaml::RoutedEventArgs&) {
    if (m_services.controller == nullptr) {
        return;
    }
    m_curves.reset();
    const int mediatorIndex = MediatorTypeBox().SelectedIndex();
    if (mediatorIndex < 0 || static_cast<std::size_t>(mediatorIndex) >= kMediatorKinds.size()) {
        ShowCurvesError(L"Select a mediator model.");
        return;
    }
    const x17::controllers::PotentialCurveInput input{
        .mediator = kMediatorKinds[static_cast<std::size_t>(mediatorIndex)],
        .massMeV = MediatorMassBox().Value(),
        .widthMeV = optionalValue(MediatorWidthBox().Value()),
        .electronCoupling = optionalValue(ElectronCouplingBox().Value()),
        .protonCoupling = optionalValue(ProtonCouplingBox().Value()),
        .neutronCoupling = optionalValue(NeutronCouplingBox().Value()),
        .minimumSeparationFm = optionalValue(MinimumSeparationBox().Value()),
        .maximumSeparationFm = optionalValue(MaximumSeparationBox().Value())};
    auto curves = m_services.controller->fifthForce().potentialCurves(input);
    if (!curves) {
        ShowCurvesError(to_hstring(x17::controllers::describe(curves.error())));
        return;
    }
    m_curves = std::move(*curves);
    BuildCurvesChart();
    if (m_curvesChart) {
        m_services.controller->logger().info("fifth-force", std::format(
            "Yukawa potential curves computed: {}; {} of 4 pairs drawn; lambda = {:.6g} fm; r from {:.6g} to {:.6g} fm",
            m_curvesChart->title, m_curvesChart->series.size(), m_curves->range.value(),
            m_curves->minimumSeparationFm, m_curves->maximumSeparationFm));
    }
}

void FifthForcePage::CurveScale_SelectionChanged(
    const IInspectable&, const Microsoft::UI::Xaml::Controls::SelectionChangedEventArgs&) {
    // Also raised while the XAML loads, before any curve exists.
    if (m_curves) {
        BuildCurvesChart();
    }
}

void FifthForcePage::BuildCurvesChart() {
    if (!m_curves) {
        return;
    }
    const auto potentialScale = selectedScale(PotentialScaleBox());
    auto chart = x17::controllers::FifthForceController::potentialChart(
        *m_curves, selectedScale(SeparationScaleBox()), potentialScale);
    if (!chart) {
        ShowCurvesError(chart.error() == x17::visualization::ChartError::EmptyData &&
                potentialScale == x17::visualization::AxisScale::Logarithmic
            ? hstring{L"Every available potential is 0, so nothing can be drawn on the logarithmic potential axis. "
                      L"Select the linear potential axis."}
            : to_hstring(x17::visualization::describe(chart.error())));
        return;
    }
    CurvesErrorInfoBar().IsOpen(false);
    m_curvesChart = std::move(chart->chart);
    m_curvesViewport.emplace(*m_curvesChart);
    CurvesSummaryText().Text(to_hstring(std::format(
        "{} | lambda = hbar c/(m c^2) = {:.6g} fm | r from {:.6g} to {:.6g} fm{} | {} of 4 pair potentials drawn | "
        "COMPUTED from USER INPUT",
        m_curvesChart->title, m_curves->range.value(), m_curves->minimumSeparationFm, m_curves->maximumSeparationFm,
        m_curves->rangeDerivedFromLambda ? " (empty bounds use 0.01 lambda and 10 lambda)" : "",
        m_curvesChart->series.size())));
    std::string notes;
    for (const auto& note : chart->notes) {
        notes += notes.empty() ? note : "\n" + note;
    }
    CurvesNotesText().Text(to_hstring(notes));
    CurvesTooltipText().Text(L"Hover over the chart to read V(r).");
    ExportCurvesCsvButton().IsEnabled(true);
    ExportCurvesSvgButton().IsEnabled(true);
    RenderCurves();
}

void FifthForcePage::ShowCurvesError(const hstring& message) {
    CurvesErrorInfoBar().Title(L"Potential curves unavailable");
    CurvesErrorInfoBar().Message(message);
    CurvesErrorInfoBar().IsOpen(true);
    m_curvesChart.reset();
    m_curvesViewport.reset();
    CurvesSummaryText().Text(L"No potential curves produced.");
    CurvesNotesText().Text(L"");
    CurvesTooltipText().Text(L"Plot the curves, then hover over the chart to read V(r).");
    ExportCurvesCsvButton().IsEnabled(false);
    ExportCurvesSvgButton().IsEnabled(false);
    RenderCurves();
}

void FifthForcePage::RenderCurves() {
    m_curvesRendered.reset();
    if (!m_curvesChart || !m_curvesViewport) {
        CurvesCanvas().Children().Clear();
        return;
    }
    m_curvesRendered = x17::views::renderChart(CurvesCanvas(), *m_curvesChart, *m_curvesViewport);
}

void FifthForcePage::CurvesCanvas_SizeChanged(const IInspectable&, const Microsoft::UI::Xaml::SizeChangedEventArgs&) {
    RenderCurves();
}

void FifthForcePage::CurvesCanvas_PointerMoved(
    const IInspectable&, const Microsoft::UI::Xaml::Input::PointerRoutedEventArgs& args) {
    if (!m_curvesChart || !m_curvesViewport || !m_curvesRendered) {
        return;
    }
    const auto point = args.GetCurrentPoint(CurvesCanvas()).Position();
    if (const auto text = x17::views::updateCrosshair(
            *m_curvesRendered, *m_curvesChart, *m_curvesViewport, {point.X, point.Y});
        !text.empty()) {
        CurvesTooltipText().Text(text);
    }
}

void FifthForcePage::ExportCurvesCsvButton_Click(const IInspectable&, const Microsoft::UI::Xaml::RoutedEventArgs&) {
    ExportCurvesAsync(false);
}

void FifthForcePage::ExportCurvesSvgButton_Click(const IInspectable&, const Microsoft::UI::Xaml::RoutedEventArgs&) {
    ExportCurvesAsync(true);
}

winrt::fire_and_forget FifthForcePage::ExportCurvesAsync(bool svg) {
    namespace pickers = winrt::Windows::Storage::Pickers;
    const auto weak = get_weak();
    const auto reportFailure = [weak](const hstring& message) {
        if (const auto self = weak.get()) {
            self->CurvesErrorInfoBar().Title(L"Export failed");
            self->CurvesErrorInfoBar().Message(message);
            self->CurvesErrorInfoBar().IsOpen(true);
            if (self->m_services.controller != nullptr) {
                self->m_services.controller->logger().error("fifth-force", "Potential curve export failed: " + to_string(message));
            }
        }
    };
    try {
        if (!m_curvesChart || !m_curvesViewport || m_services.controller == nullptr) {
            co_return;
        }
        if (m_services.nativeWindowHandle == 0) {
            reportFailure(L"The application window handle is not available.");
            co_return;
        }
        auto exported = svg ? x17::visualization::exportSvg(*m_curvesChart, *m_curvesViewport, 1200.0, 750.0)
                            : x17::visualization::exportCsv(*m_curvesChart);
        if (!exported) {
            reportFailure(to_hstring(x17::visualization::describe(exported.error())));
            co_return;
        }
        const hstring content = to_hstring(*exported);

        pickers::FileSavePicker picker;
        picker.SuggestedStartLocation(pickers::PickerLocationId::DocumentsLibrary);
        picker.FileTypeChoices().Insert(svg ? L"SVG image" : L"CSV data",
            winrt::single_threaded_vector<hstring>({svg ? hstring{L".svg"} : hstring{L".csv"}}));
        picker.SuggestedFileName(svg ? L"x17-yukawa-potentials.svg" : L"x17-yukawa-potentials-data.csv");
        picker.as<::IInitializeWithWindow>()->Initialize(reinterpret_cast<HWND>(m_services.nativeWindowHandle));
        const auto file = co_await picker.PickSaveFileAsync();
        if (!file) {
            co_return;
        }
        co_await winrt::Windows::Storage::FileIO::WriteTextAsync(file, content);
        if (const auto self = weak.get(); self && self->m_services.controller != nullptr) {
            self->m_services.controller->logger().info("fifth-force", std::format(
                "Potential curves exported as {}: {}", svg ? "SVG" : "CSV", to_string(file.Name())));
        }
    } catch (const winrt::hresult_error& error) {
        reportFailure(error.message());
    }
}

} // namespace winrt::X17ForceLab::implementation

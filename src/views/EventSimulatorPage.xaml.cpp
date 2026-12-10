#include "pch.h"

#include "EventSimulatorPage.xaml.h"
#if __has_include("EventSimulatorPage.g.cpp")
#include "EventSimulatorPage.g.cpp"
#endif

#include "PageCommon.h"
#include "simulation/EventObservables.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <format>
#include <limits>
#include <numbers>
#include <optional>
#include <string>
#include <vector>

#include <shobjidl_core.h>
#include <winrt/Microsoft.UI.Input.h>
#include <winrt/Microsoft.UI.Xaml.Media.Imaging.h>
#include <winrt/Windows.Graphics.Imaging.h>
#include <winrt/Windows.Storage.h>
#include <winrt/Windows.Storage.Pickers.h>
#include <winrt/Windows.Storage.Streams.h>

namespace mux = winrt::Microsoft::UI::Xaml;
namespace muxc = winrt::Microsoft::UI::Xaml::Controls;
namespace muxm = winrt::Microsoft::UI::Xaml::Media;
namespace muxs = winrt::Microsoft::UI::Xaml::Shapes;
namespace mud = winrt::Microsoft::UI::Dispatching;
namespace storage = winrt::Windows::Storage;
namespace pickers = winrt::Windows::Storage::Pickers;

namespace winrt::X17ForceLab::implementation {

void EventSimulatorPage::OnNavigatedTo(const Microsoft::UI::Xaml::Navigation::NavigationEventArgs& args) {
    if (const auto* services = x17::views::shellServicesFrom(args.Parameter())) {
        Attach(*services);
    }
}

void EventSimulatorPage::Attach(const x17::views::ShellServices& services) {
    m_services = services;
    const auto& page = m_services.controller->navigation().descriptor(x17::controllers::PageId::EventSimulator);
    x17::views::applyHeader(page, PageTitle(), PageSubtitle());
    const auto mass = m_services.controller->dashboard().snapshot().x17Mass;
    ParentMassText().Text(to_hstring(std::format("Configured parent: {} ({})", mass.text, mass.provenance)));
    LoadSettings(m_services.controller->simulation().settings());
    RefreshSimulation();
}

namespace {

namespace sim = x17::simulation;
namespace viz = x17::visualization;

constexpr double kDegree = std::numbers::pi / 180.0;

std::optional<std::uint64_t> readInteger(const muxc::NumberBox& box) {
    const double value = box.Value();
    if (!std::isfinite(value) || value < 0.0 || std::floor(value) != value ||
        value > static_cast<double>(std::numeric_limits<std::uint64_t>::max())) {
        return std::nullopt;
    }
    return static_cast<std::uint64_t>(value);
}

std::optional<double> readFinite(const muxc::NumberBox& box) {
    const double value = box.Value();
    return std::isfinite(value) ? std::optional<double>{value} : std::nullopt;
}

double axisCenter(double minimum, double maximum, viz::AxisScale scale) {
    if (scale == viz::AxisScale::Logarithmic && minimum > 0.0 && maximum > 0.0) {
        return std::exp((std::log(minimum) + std::log(maximum)) / 2.0);
    }
    return minimum + (maximum - minimum) / 2.0;
}

enum class AxisRule {
    UnitInterval,    // [-1, 1]
    HalfTurnDegrees, // [0, 180]
    AroundParentMass,
    FittedNonNegative,
};

struct Distribution {
    const char* title;
    const char* axisLabel;
    const char* unit;
    sim::EventObservable observable;
    AxisRule rule;
};

constexpr std::array<Distribution, 9> kDistributions{{
    {"Electron polar cosine", "Electron cos(theta)", "", sim::EventObservable::ElectronPolarCosine, AxisRule::UnitInterval},
    {"Reconstructed e+e- invariant mass", "Invariant mass", "MeV/c²", sim::EventObservable::InvariantMass, AxisRule::AroundParentMass},
    {"e+e- opening angle", "Opening angle", "deg", sim::EventObservable::OpeningAngleDeg, AxisRule::HalfTurnDegrees},
    {"Electron energy", "E-", "MeV", sim::EventObservable::ElectronEnergy, AxisRule::FittedNonNegative},
    {"Positron energy", "E+", "MeV", sim::EventObservable::PositronEnergy, AxisRule::FittedNonNegative},
    {"Pair energy sum", "E- + E+", "MeV", sim::EventObservable::EnergySum, AxisRule::FittedNonNegative},
    {"Pair energy asymmetry", "(E- - E+) / (E- + E+)", "", sim::EventObservable::EnergyAsymmetry, AxisRule::UnitInterval},
    {"Pair momentum imbalance", "|p- + p+ - p_X|", "MeV/c", sim::EventObservable::MomentumImbalance, AxisRule::FittedNonNegative},
    {"Rest-frame electron cos(theta*)", "cos(theta*)", "", sim::EventObservable::RestFrameCosTheta, AxisRule::UnitInterval},
}};

constexpr std::size_t kElectronVersusPositronChart = kDistributions.size();
constexpr std::size_t kMassVersusOpeningChart = kDistributions.size() + 1;

/// Axis covering every value of the given sets; a minimum half-width keeps constant
/// distributions (e.g. E- = m/2 at rest) visible.
viz::Axis makeAxis(const Distribution& spec, double parentMassMeV,
                   std::initializer_list<const std::vector<double>*> sets) {
    switch (spec.rule) {
    case AxisRule::UnitInterval: return {spec.axisLabel, spec.unit, -1.0, 1.0};
    case AxisRule::HalfTurnDegrees: return {spec.axisLabel, spec.unit, 0.0, 180.0};
    case AxisRule::AroundParentMass: {
        double deviation = 0.0;
        for (const auto* set : sets) {
            for (const double value : *set) {
                deviation = std::max(deviation, std::abs(value - parentMassMeV));
            }
        }
        const double halfRange = std::max({0.01, parentMassMeV * 0.001, deviation * 1.02});
        return {spec.axisLabel, spec.unit, std::max(1e-12, parentMassMeV - halfRange), parentMassMeV + halfRange};
    }
    case AxisRule::FittedNonNegative: break;
    }
    double low = std::numeric_limits<double>::infinity();
    double high = -std::numeric_limits<double>::infinity();
    for (const auto* set : sets) {
        for (const double value : *set) {
            low = std::min(low, value);
            high = std::max(high, value);
        }
    }
    if (!(low <= high)) {
        low = 0.0;
        high = 1.0;
    }
    const double center = 0.5 * (low + high);
    const double halfRange = std::max({0.52 * (high - low), 0.01, 0.001 * std::abs(center)});
    return {spec.axisLabel, spec.unit, std::max(0.0, center - halfRange), center + halfRange};
}

std::string samplingDescription(const sim::MonteCarloResult& result) {
    if (result.angularSampling == sim::AngularSampling::IsotropicPhaseSpaceApproximation) {
        return "Isotropic phase-space approximation";
    }
    return std::format("Spin model: {} boson, {}",
        x17::physics::displayName(result.spinParity), x17::physics::displayName(result.polarization));
}

std::wstring_view samplingNotice(bool spinModel) {
    return spinModel
        ? L"Spin/polarization model: the rest-frame electron direction follows the tree-level angular distribution of the configured J^P and polarization state (docs/PHYSICS.md). It is a model of a hypothetical boson, not evidence that X17 exists; production dynamics are not simulated."
        : L"This prototype uses an isotropic phase-space approximation. It is not a spin-dependent X17 prediction.";
}

} // namespace

void EventSimulatorPage::LoadSettings(const x17::models::SimulationSettings& settings) {
    AngularModelSelector().SelectedIndex(
        settings.angularSampling == sim::AngularSampling::SpinPolarizationModel ? 1 : 0);
    switch (settings.polarization) {
    case x17::physics::PolarizationState::Unpolarized: PolarizationSelector().SelectedIndex(0); break;
    case x17::physics::PolarizationState::Longitudinal: PolarizationSelector().SelectedIndex(1); break;
    case x17::physics::PolarizationState::Transverse: PolarizationSelector().SelectedIndex(2); break;
    }
    ParentKineticEnergyBox().Value(settings.parentKineticEnergyMeV);
    ParentDirectionSelector().SelectedIndex(
        settings.parentDirection == sim::ParentDirectionMode::IsotropicInLab ? 1 : 0);

    const sim::DetectorParameters detector = settings.detector.value_or(sim::DetectorParameters{});
    AngularResolutionBox().Value(detector.angularResolutionRad * 1000.0);
    EnergyResolutionBox().Value(detector.relativeEnergyResolution * 100.0);
    EfficiencyBox().Value(detector.efficiency);
    AcceptanceMinBox().Value(detector.acceptanceMinPolarRad / kDegree);
    AcceptanceMaxBox().Value(detector.acceptanceMaxPolarRad / kDegree);
    ThresholdBox().Value(detector.kineticEnergyThreshold.value());
    const sim::DeadRegion region = detector.deadRegions.empty() ? sim::DeadRegion{} : detector.deadRegions.front();
    DeadThetaMinBox().Value(region.thetaMinRad / kDegree);
    DeadThetaMaxBox().Value(region.thetaMaxRad / kDegree);
    DeadPhiMinBox().Value(region.phiMinRad / kDegree);
    DeadPhiMaxBox().Value(region.phiMaxRad / kDegree);
    m_additionalDeadRegions.assign(
        detector.deadRegions.size() > 1 ? detector.deadRegions.begin() + 1 : detector.deadRegions.end(),
        detector.deadRegions.end());
    DeadRegionCheckBox().Content(box_value(m_additionalDeadRegions.empty()
        ? hstring{L"Dead region"}
        : to_hstring(std::format("Dead region (+{} more from the project file, kept unchanged)",
              m_additionalDeadRegions.size()))));
    DeadRegionCheckBox().IsChecked(!detector.deadRegions.empty());
    DetectorToggle().IsOn(settings.detector.has_value());
    UpdateSettingsAvailability();
}

std::optional<x17::models::SimulationSettings> EventSimulatorPage::ReadSettings() {
    x17::models::SimulationSettings settings;
    settings.angularSampling = AngularModelSelector().SelectedIndex() == 1
        ? sim::AngularSampling::SpinPolarizationModel
        : sim::AngularSampling::IsotropicPhaseSpaceApproximation;
    switch (PolarizationSelector().SelectedIndex()) {
    case 1: settings.polarization = x17::physics::PolarizationState::Longitudinal; break;
    case 2: settings.polarization = x17::physics::PolarizationState::Transverse; break;
    default: settings.polarization = x17::physics::PolarizationState::Unpolarized; break;
    }
    settings.parentDirection = ParentDirectionSelector().SelectedIndex() == 1
        ? sim::ParentDirectionMode::IsotropicInLab
        : sim::ParentDirectionMode::AsGiven;
    const auto kineticEnergy = readFinite(ParentKineticEnergyBox());
    if (!kineticEnergy) {
        ShowError(L"Invalid parent kinematics", L"Enter a finite, non-negative parent kinetic energy in MeV.");
        return std::nullopt;
    }
    settings.parentKineticEnergyMeV = *kineticEnergy;
    if (!DetectorToggle().IsOn()) {
        return settings;
    }

    const auto angular = readFinite(AngularResolutionBox());
    const auto energy = readFinite(EnergyResolutionBox());
    const auto efficiency = readFinite(EfficiencyBox());
    const auto acceptanceMin = readFinite(AcceptanceMinBox());
    const auto acceptanceMax = readFinite(AcceptanceMaxBox());
    const auto threshold = readFinite(ThresholdBox());
    if (!angular || !energy || !efficiency || !acceptanceMin || !acceptanceMax || !threshold) {
        ShowError(L"Invalid detector settings", L"Every detector field needs a finite number.");
        return std::nullopt;
    }
    sim::DetectorParameters detector;
    detector.angularResolutionRad = *angular / 1000.0;
    detector.relativeEnergyResolution = *energy / 100.0;
    detector.efficiency = *efficiency;
    detector.acceptanceMinPolarRad = *acceptanceMin * kDegree;
    detector.acceptanceMaxPolarRad = *acceptanceMax * kDegree;
    detector.kineticEnergyThreshold = x17::core::Energy{*threshold};
    if (winrt::unbox_value_or<bool>(DeadRegionCheckBox().IsChecked(), false)) {
        const auto thetaMin = readFinite(DeadThetaMinBox());
        const auto thetaMax = readFinite(DeadThetaMaxBox());
        const auto phiMin = readFinite(DeadPhiMinBox());
        const auto phiMax = readFinite(DeadPhiMaxBox());
        if (!thetaMin || !thetaMax || !phiMin || !phiMax) {
            ShowError(L"Invalid detector settings", L"Every dead-region field needs a finite angle in degrees.");
            return std::nullopt;
        }
        detector.deadRegions.push_back(
            {*thetaMin * kDegree, *thetaMax * kDegree, *phiMin * kDegree, *phiMax * kDegree});
        detector.deadRegions.insert(
            detector.deadRegions.end(), m_additionalDeadRegions.begin(), m_additionalDeadRegions.end());
    }
    settings.detector = std::move(detector);
    return settings;
}

void EventSimulatorPage::UpdateSettingsAvailability() {
    if (m_services.controller == nullptr) {
        return;
    }
    const auto spinParity = m_services.controller->simulation().configuredSpinParity();
    const auto physicsSpin = x17::models::toPhysics(spinParity);
    const bool spinZero = x17::physics::spinOf(physicsSpin) == 0;
    const bool spinModel = AngularModelSelector().SelectedIndex() == 1;
    if (spinZero && PolarizationSelector().SelectedIndex() != 0) {
        PolarizationSelector().SelectedIndex(0);
    }
    PolarizationSelector().IsEnabled(spinModel && !spinZero);
    SpinParityText().Text(to_hstring(std::format(
        "Boson hypothesis: {} (J^P = {}), set in X17 Explorer. {}",
        x17::models::displayName(spinParity), x17::models::jpNotation(spinParity),
        !spinModel ? "The isotropic approximation ignores spin and polarization."
        : spinZero ? "Spin 0: the decay is isotropic in the rest frame and has a single spin state."
                   : "Spin 1: the rest-frame electron distribution depends on the polarization state.")));
    SamplingInfoBar().Message(hstring{samplingNotice(spinModel)});

    const bool detector = DetectorToggle().IsOn();
    for (const auto& box : {AngularResolutionBox(), EnergyResolutionBox(), EfficiencyBox(),
                            AcceptanceMinBox(), AcceptanceMaxBox(), ThresholdBox()}) {
        box.IsEnabled(detector);
    }
    DeadRegionCheckBox().IsEnabled(detector);
    const bool deadRegion = detector && winrt::unbox_value_or<bool>(DeadRegionCheckBox().IsChecked(), false);
    for (const auto& box : {DeadThetaMinBox(), DeadThetaMaxBox(), DeadPhiMinBox(), DeadPhiMaxBox()}) {
        box.IsEnabled(deadRegion);
    }
}

void EventSimulatorPage::PhysicsSetting_SelectionChanged(
    const IInspectable&, const muxc::SelectionChangedEventArgs&) {
    UpdateSettingsAvailability();
}

void EventSimulatorPage::DetectorToggle_Toggled(const IInspectable&, const mux::RoutedEventArgs&) {
    UpdateSettingsAvailability();
}

void EventSimulatorPage::DeadRegionCheckBox_Changed(const IInspectable&, const mux::RoutedEventArgs&) {
    UpdateSettingsAvailability();
}

void EventSimulatorPage::ShowError(std::wstring_view title, std::wstring_view message) {
    RunInfoBar().Severity(muxc::InfoBarSeverity::Error);
    RunInfoBar().Title(hstring{title});
    RunInfoBar().Message(hstring{message});
    RunInfoBar().IsOpen(true);
}

void EventSimulatorPage::EnsureProgressTimer() {
    if (m_progressTimer) {
        return;
    }
    const auto dispatcher = mud::DispatcherQueue::GetForCurrentThread();
    if (!dispatcher) {
        ShowError(L"Progress unavailable", L"The UI dispatcher is not available.");
        return;
    }
    m_progressTimer = dispatcher.CreateTimer();
    m_progressTimer.Interval(std::chrono::milliseconds{100});
    const auto weak = get_weak();
    m_progressTimer.Tick([weak](const mud::DispatcherQueueTimer&, const IInspectable&) {
        if (const auto self = weak.get()) {
            self->RefreshSimulation();
        }
    });
}

void EventSimulatorPage::RunButton_Click(const IInspectable&, const mux::RoutedEventArgs&) {
    const auto eventCount = readInteger(EventCountBox());
    const auto randomSeed = readInteger(RandomSeedBox());
    const auto threadCount = readInteger(ThreadCountBox());
    if (!eventCount || *eventCount == 0 || *eventCount > 1'000'000 ||
        !randomSeed || !threadCount || *threadCount == 0 || *threadCount > 64) {
        ShowError(L"Invalid simulation settings", L"Use whole numbers: 1–1,000,000 events, a non-negative seed, and 1–64 worker threads.");
        return;
    }

    const auto settings = ReadSettings();
    if (!settings) {
        return;
    }
    const auto started = m_services.controller->simulation().start(
        static_cast<std::size_t>(*eventCount), *randomSeed, static_cast<std::size_t>(*threadCount), *settings);
    if (!started) {
        ShowError(L"Simulation not started", to_hstring(x17::controllers::describe(started.error())));
        return;
    }
    RunInfoBar().IsOpen(false);
    ResultSummaryText().Text(L"");
    DetectorSummaryText().Text(L"");
    m_displayedResult.reset();
    ChartTypeSelector().IsEnabled(false);
    DisableChart(L"Simulation running. The chart will appear when events are available.");
    EnsureProgressTimer();
    RefreshSimulation();
    if (m_progressTimer) {
        m_progressTimer.Start();
    } else {
        m_services.controller->simulation().cancel();
    }
}

void EventSimulatorPage::CancelButton_Click(const IInspectable&, const mux::RoutedEventArgs&) {
    m_services.controller->simulation().cancel();
    RefreshSimulation();
}

void EventSimulatorPage::RefreshSimulation() {
    if (m_services.controller == nullptr) {
        return;
    }

    const auto snapshot = m_services.controller->simulation().snapshot();
    const bool running = snapshot.status == x17::controllers::SimulationRunStatus::Running;
    RunButton().IsEnabled(!running);
    CancelButton().IsEnabled(running);
    SimulationProgressRing().IsActive(running);
    SimulationProgressBar().Value(snapshot.requestedEvents > 0
        ? 100.0 * static_cast<double>(snapshot.completedEvents) / static_cast<double>(snapshot.requestedEvents)
        : 0.0);

    switch (snapshot.status) {
    case x17::controllers::SimulationRunStatus::Idle:
        RunStatusText().Text(L"Not run");
        ProgressText().Text(L"No simulation has been run.");
        break;
    case x17::controllers::SimulationRunStatus::Running:
        RunStatusText().Text(snapshot.cancellationRequested ? L"Cancelling..." : L"Running");
        if (snapshot.eventsPerSecond > 0.0) {
            ProgressText().Text(to_hstring(std::format(
                "{} of {} events | {:.0f} events/s | {:.1f}s elapsed | about {:.1f}s remaining",
                snapshot.completedEvents, snapshot.requestedEvents, snapshot.eventsPerSecond,
                snapshot.elapsedSeconds, snapshot.estimatedSecondsRemaining)));
        } else {
            ProgressText().Text(to_hstring(std::format(
                "{} of {} events | starting workers...",
                snapshot.completedEvents, snapshot.requestedEvents)));
        }
        break;
    case x17::controllers::SimulationRunStatus::Completed:
        RunStatusText().Text(L"Completed");
        ProgressText().Text(to_hstring(std::format(
            "{} events | {:.0f} events/s | {:.2f}s elapsed",
            snapshot.completedEvents, snapshot.eventsPerSecond, snapshot.elapsedSeconds)));
        break;
    case x17::controllers::SimulationRunStatus::Cancelled:
        RunStatusText().Text(L"Cancelled");
        ProgressText().Text(to_hstring(std::format(
            "Cancelled after {} of {} events | {:.2f}s elapsed",
            snapshot.completedEvents, snapshot.requestedEvents, snapshot.elapsedSeconds)));
        break;
    case x17::controllers::SimulationRunStatus::Failed:
        RunStatusText().Text(L"Failed");
        ProgressText().Text(L"Simulation did not complete.");
        if (snapshot.physicsError) {
            ShowError(L"Simulation failed", to_hstring(x17::physics::describe(*snapshot.physicsError)));
        } else if (snapshot.controllerError) {
            ShowError(L"Simulation failed", to_hstring(x17::controllers::describe(*snapshot.controllerError)));
        }
        break;
    }

    if (!snapshot.result && snapshot.status == x17::controllers::SimulationRunStatus::Idle &&
        m_displayedResult) {
        m_displayedResult.reset();
        ResultSummaryText().Text(L"");
        DetectorSummaryText().Text(L"");
        ChartTypeSelector().IsEnabled(false);
        DisableChart(L"Run a simulation to build a chart.");
    }

    if (snapshot.result) {
        ShowResultDetails(snapshot);
        if (snapshot.result != m_displayedResult) {
            m_displayedResult = snapshot.result;
            m_displayedParentMassMeV = snapshot.parentMassMeV;
            ChartTypeSelector().IsEnabled(!snapshot.result->events.empty());
            BuildSelectedChart();
        }
    }

    if (!running && m_progressTimer) {
        m_progressTimer.Stop();
    }
}

void EventSimulatorPage::ShowResultDetails(const x17::controllers::SimulationSnapshot& snapshot) {
    const auto& result = *snapshot.result;
    std::string summary = std::format("Seed {} | {:.6g} MeV/c² | {} | {}",
        snapshot.randomSeed, snapshot.parentMassMeV, x17::core::label(result.provenance),
        samplingDescription(result));
    if (snapshot.settings.parentKineticEnergyMeV > 0.0) {
        summary += std::format(" | parent T = {:.6g} MeV (USER INPUT), {}",
            snapshot.settings.parentKineticEnergyMeV,
            result.parentDirection == sim::ParentDirectionMode::IsotropicInLab ? "isotropic in lab" : "along lab +z");
    } else {
        summary += " | parent at rest";
    }
    if (result.angularSampling == sim::AngularSampling::SpinPolarizationModel && result.candidateDirections > 0) {
        summary += std::format(" | angular acceptance-rejection: {} accepted of {} candidates ({:.2f}%)",
            result.completedEvents, result.candidateDirections,
            100.0 * static_cast<double>(result.completedEvents) / static_cast<double>(result.candidateDirections));
    }
    ResultSummaryText().Text(to_hstring(summary));

    if (!result.detectorApplied) {
        DetectorSummaryText().Text(L"Detector: none | truth-level kinematics only");
        return;
    }
    const auto count = [&result](sim::DetectorOutcome outcome) {
        return result.detectorOutcomeCounts[static_cast<std::size_t>(outcome)];
    };
    const std::size_t processed = result.events.size();
    DetectorSummaryText().Text(to_hstring(std::format(
        "Detector: {} | reconstructed {} of {} ({:.2f}%) | {} {} | {} {} | {} {} | {} {} | {} {}",
        result.detectorName, result.reconstructedEvents(), processed,
        processed > 0 ? 100.0 * static_cast<double>(result.reconstructedEvents()) / static_cast<double>(processed) : 0.0,
        sim::displayName(sim::DetectorOutcome::OutsideAcceptance), count(sim::DetectorOutcome::OutsideAcceptance),
        sim::displayName(sim::DetectorOutcome::DeadRegion), count(sim::DetectorOutcome::DeadRegion),
        sim::displayName(sim::DetectorOutcome::BelowEnergyThreshold), count(sim::DetectorOutcome::BelowEnergyThreshold),
        sim::displayName(sim::DetectorOutcome::NotDetected), count(sim::DetectorOutcome::NotDetected),
        sim::displayName(sim::DetectorOutcome::UnphysicalSmearedEnergy), count(sim::DetectorOutcome::UnphysicalSmearedEnergy))));
}

void EventSimulatorPage::ChartTypeSelector_SelectionChanged(
    const IInspectable&, const muxc::SelectionChangedEventArgs&) {
    if (m_displayedResult) {
        BuildSelectedChart();
    }
}

void EventSimulatorPage::ChartScaleSelector_SelectionChanged(
    const IInspectable&, const muxc::SelectionChangedEventArgs&) {
    if (m_displayedResult) {
        BuildSelectedChart();
    }
}

void EventSimulatorPage::ChartSeriesCheckBox_Checked(
    const IInspectable&, const mux::RoutedEventArgs&) {
    SetChartSeriesVisible(true);
}

void EventSimulatorPage::ChartSeriesCheckBox_Unchecked(
    const IInspectable&, const mux::RoutedEventArgs&) {
    SetChartSeriesVisible(false);
}

void EventSimulatorPage::DisableChart(std::wstring_view message) {
    m_chart.reset();
    m_chartViewport.reset();
    ChartScaleSelector().IsEnabled(false);
    ChartSeriesCheckBox().IsEnabled(false);
    ZoomInButton().IsEnabled(false);
    ZoomOutButton().IsEnabled(false);
    ResetChartButton().IsEnabled(false);
    ExportCsvButton().IsEnabled(false);
    ExportSvgButton().IsEnabled(false);
    ExportPngButton().IsEnabled(false);
    ChartTitleText().Text(L"");
    ChartTooltipText().Text(hstring{message});
    RenderChart();
}

void EventSimulatorPage::BuildSelectedChart() {
    if (!m_displayedResult || m_displayedResult->events.empty()) {
        DisableChart(L"No completed events are available to chart.");
        return;
    }
    const auto& result = *m_displayedResult;
    const auto selected = static_cast<std::size_t>(std::max(0, ChartTypeSelector().SelectedIndex()));
    const bool detector = result.detectorApplied;
    const bool reconstructed = result.reconstructedEvents() > 0;
    const auto scale = [this](viz::Axis& axis) {
        LogarithmicAxisOption().IsEnabled(axis.minimum > 0.0);
        if (axis.minimum <= 0.0 && ChartScaleSelector().SelectedIndex() == 1) {
            ChartScaleSelector().SelectedIndex(0);
        }
        axis.scale = ChartScaleSelector().SelectedIndex() == 1 ? viz::AxisScale::Logarithmic : viz::AxisScale::Linear;
    };
    const auto values = [&result](sim::EventObservable observable, sim::EventLevel level)
        -> std::optional<std::vector<double>> {
        auto extracted = sim::eventObservableValues(result, observable, level);
        if (!extracted) {
            return std::nullopt;
        }
        return std::move(*extracted);
    };

    std::expected<viz::Chart, viz::ChartError> chart = std::unexpected(viz::ChartError::EmptyData);
    std::wstring note;
    if (selected < kDistributions.size()) {
        const auto& spec = kDistributions[selected];
        const auto truth = values(spec.observable, sim::EventLevel::Truth);
        const auto measured = detector ? values(spec.observable, sim::EventLevel::Detector)
                                       : std::optional<std::vector<double>>{std::vector<double>{}};
        if (!truth || !measured) {
            DisableChart(L"This observable is undefined for at least one event (zero lepton momentum).");
            return;
        }
        auto axis = makeAxis(spec, m_displayedParentMassMeV, {&*truth, &*measured});
        scale(axis);
        const bool restFrame = spec.observable == sim::EventObservable::RestFrameCosTheta;
        std::vector<viz::HistogramInput> inputs{
            {"truth", "Truth level (all generated events)", result.provenance, *truth}};
        if (!measured->empty()) {
            inputs.push_back(restFrame
                ? viz::HistogramInput{"reconstructed-truth", "Generated value of reconstructed events", result.provenance, *measured}
                : viz::HistogramInput{"detector", "Detector level (reconstructed events)", result.provenance, *measured});
        }
        chart = viz::makeHistogramOverlay(
            spec.title, std::format("SIMULATION: {} | {}", spec.title, samplingDescription(result)),
            inputs, 40, std::move(axis), "Events", "count");
        if (!detector) {
            note = L"SIMULATION | Truth-level kinematics; detector response and smearing are not included.";
        } else if (!reconstructed) {
            note = L"SIMULATION | Truth level only: the simplified parametric detector reconstructed no event with these settings.";
        } else if (restFrame) {
            note = L"SIMULATION | Bars: generated cos(theta*) of all events. Outline: generated cos(theta*) of the events the simplified parametric detector reconstructed (acceptance bias; cos(theta*) is not measured).";
        } else {
            note = L"SIMULATION | Bars: truth level, all generated events. Outline: simplified parametric detector level, reconstructed events only. No material, multiple scattering or magnetic field is simulated.";
        }
    } else {
        const bool useDetector = detector && reconstructed;
        const auto level = useDetector ? sim::EventLevel::Detector : sim::EventLevel::Truth;
        const bool energies = selected == kElectronVersusPositronChart;
        const auto& xSpec = kDistributions[energies ? 3 : 1];
        const auto& ySpec = kDistributions[energies ? 4 : 2];
        const auto xValues = values(xSpec.observable, level);
        const auto yValues = values(ySpec.observable, level);
        if (!xValues || !yValues || xValues->size() != yValues->size()) {
            DisableChart(L"This observable is undefined for at least one event (zero lepton momentum).");
            return;
        }
        std::vector<viz::Point> points;
        points.reserve(xValues->size());
        for (std::size_t index = 0; index < xValues->size(); ++index) {
            points.push_back({(*xValues)[index], (*yValues)[index]});
        }
        auto xAxis = makeAxis(xSpec, m_displayedParentMassMeV, {&*xValues});
        auto yAxis = makeAxis(ySpec, m_displayedParentMassMeV, {&*yValues});
        scale(xAxis);
        const std::string levelName{sim::displayName(level)};
        const std::string title = std::format("{} ({})",
            energies ? "Electron vs positron energy" : "Invariant mass vs opening angle", levelName);
        chart = viz::makeHistogram2D(
            title, std::format("SIMULATION: {} | {}", title, samplingDescription(result)),
            points, 40, 40, std::move(xAxis), std::move(yAxis), result.provenance);
        note = useDetector
            ? L"SIMULATION | Events per cell, detector level (reconstructed events of the simplified parametric detector)."
            : detector
                ? L"SIMULATION | Events per cell, truth level: the detector reconstructed no event."
                : L"SIMULATION | Events per cell, truth-level kinematics; no detector response applied.";
    }

    if (!chart) {
        ShowError(L"Chart unavailable", to_hstring(viz::describe(chart.error())));
        DisableChart(L"The selected distribution could not be charted.");
        return;
    }
    m_chart = std::move(*chart);
    m_chartViewport.emplace(*m_chart);
    ChartNoteText().Text(hstring{note});
    ChartScaleSelector().IsEnabled(true);
    ChartSeriesCheckBox().IsEnabled(!m_chart->series.empty());
    ChartSeriesCheckBox().IsChecked(true);
    ChartTitleText().Text(to_hstring(std::format(
        "{} | {}", m_chart->title, x17::core::label(result.provenance))));
    ChartTooltipText().Text(L"Hover for values. Drag to pan; use the mouse wheel to zoom.");
    ZoomInButton().IsEnabled(true);
    ZoomOutButton().IsEnabled(true);
    ResetChartButton().IsEnabled(true);
    ExportCsvButton().IsEnabled(true);
    ExportSvgButton().IsEnabled(true);
    ExportPngButton().IsEnabled(true);
    RenderChart();
}

void EventSimulatorPage::SetChartSeriesVisible(bool visible) {
    if (!m_chart || m_chart->series.empty()) {
        return;
    }
    if (const auto changed = viz::setSeriesVisible(*m_chart, m_chart->series.front().id, visible); !changed) {
        ShowError(L"Chart series unavailable", to_hstring(viz::describe(changed.error())));
        return;
    }
    RenderChart();
}

void EventSimulatorPage::RenderChart() {
    m_rendered.reset();
    if (!m_chart || !m_chartViewport) {
        ChartCanvas().Children().Clear();
        return;
    }
    m_rendered = x17::views::renderChart(ChartCanvas(), *m_chart, *m_chartViewport);
}

void EventSimulatorPage::UpdateChartTooltip(viz::ScreenPoint pointer) {
    if (!m_chart || !m_chartViewport || !m_rendered) {
        return;
    }
    if (const auto text = x17::views::updateCrosshair(*m_rendered, *m_chart, *m_chartViewport, pointer); !text.empty()) {
        ChartTooltipText().Text(text);
    }
}

void EventSimulatorPage::ZoomInButton_Click(const IInspectable&, const mux::RoutedEventArgs&) {
    if (m_chartViewport && m_chart) {
        const auto& bounds = m_chartViewport->bounds();
        (void)m_chartViewport->zoomAt(0.75,
            axisCenter(bounds.xMinimum, bounds.xMaximum, m_chart->xAxis.scale),
            axisCenter(bounds.yMinimum, bounds.yMaximum, m_chart->yAxis.scale));
        RenderChart();
    }
}

void EventSimulatorPage::ZoomOutButton_Click(const IInspectable&, const mux::RoutedEventArgs&) {
    if (m_chartViewport && m_chart) {
        const auto& bounds = m_chartViewport->bounds();
        (void)m_chartViewport->zoomAt(1.0 / 0.75,
            axisCenter(bounds.xMinimum, bounds.xMaximum, m_chart->xAxis.scale),
            axisCenter(bounds.yMinimum, bounds.yMaximum, m_chart->yAxis.scale));
        RenderChart();
    }
}

void EventSimulatorPage::ResetChartButton_Click(const IInspectable&, const mux::RoutedEventArgs&) {
    if (m_chartViewport) {
        m_chartViewport->reset();
        RenderChart();
    }
}

void EventSimulatorPage::ChartCanvas_SizeChanged(
    const IInspectable&, const mux::SizeChangedEventArgs&) {
    RenderChart();
}

void EventSimulatorPage::ChartCanvas_PointerMoved(
    const IInspectable&, const mux::Input::PointerRoutedEventArgs& args) {
    const auto point = args.GetCurrentPoint(ChartCanvas()).Position();
    const x17::visualization::ScreenPoint current{point.X, point.Y};
    if (m_draggingChart && m_chartViewport && m_rendered) {
        const double dx = current.x - m_lastPointer.x;
        const double dy = current.y - m_lastPointer.y;
        const auto& plot = m_rendered->plot;
        if (plot.width > 0.0 && plot.height > 0.0 &&
            m_chartViewport->pan(-dx / plot.width, dy / plot.height)) {
            m_lastPointer = current;
            RenderChart();
        }
    }
    UpdateChartTooltip(current);
}

void EventSimulatorPage::ChartCanvas_PointerPressed(
    const IInspectable&, const mux::Input::PointerRoutedEventArgs& args) {
    if (!m_chartViewport) {
        return;
    }
    const auto point = args.GetCurrentPoint(ChartCanvas()).Position();
    m_lastPointer = {point.X, point.Y};
    m_draggingChart = true;
    (void)ChartCanvas().CapturePointer(args.Pointer());
    args.Handled(true);
}

void EventSimulatorPage::ChartCanvas_PointerReleased(
    const IInspectable&, const mux::Input::PointerRoutedEventArgs& args) {
    m_draggingChart = false;
    (void)ChartCanvas().ReleasePointerCapture(args.Pointer());
    const auto point = args.GetCurrentPoint(ChartCanvas()).Position();
    UpdateChartTooltip({point.X, point.Y});
}

void EventSimulatorPage::ChartCanvas_PointerCanceled(
    const IInspectable&, const mux::Input::PointerRoutedEventArgs& args) {
    m_draggingChart = false;
    (void)ChartCanvas().ReleasePointerCapture(args.Pointer());
}

void EventSimulatorPage::ChartCanvas_PointerWheelChanged(
    const IInspectable&, const mux::Input::PointerRoutedEventArgs& args) {
    if (!m_chartViewport || !m_rendered) {
        return;
    }
    const auto point = args.GetCurrentPoint(ChartCanvas());
    const auto position = point.Position();
    const auto anchor = m_chartViewport->unproject(
        {position.X, position.Y}, m_rendered->plot);
    if (!anchor) {
        return;
    }
    const double factor = point.Properties().MouseWheelDelta() > 0 ? 0.8 : 1.25;
    if (m_chartViewport->zoomAt(factor, anchor->x, anchor->y)) {
        RenderChart();
        UpdateChartTooltip({position.X, position.Y});
        args.Handled(true);
    }
}

void EventSimulatorPage::ExportCsvButton_Click(
    const IInspectable&, const mux::RoutedEventArgs&) {
    ExportChartAsync(ChartExportFormat::Csv);
}

void EventSimulatorPage::ExportSvgButton_Click(
    const IInspectable&, const mux::RoutedEventArgs&) {
    ExportChartAsync(ChartExportFormat::Svg);
}

void EventSimulatorPage::ExportPngButton_Click(
    const IInspectable&, const mux::RoutedEventArgs&) {
    ExportChartAsync(ChartExportFormat::Png);
}

winrt::fire_and_forget EventSimulatorPage::ExportChartAsync(ChartExportFormat format) {
    const auto weak = get_weak();
    try {
        if (!m_chart || !m_chartViewport) {
            ShowError(L"Chart unavailable", L"Run a simulation before exporting a chart.");
            co_return;
        }
        if (m_services.nativeWindowHandle == 0) {
            ShowError(L"Chart export unavailable", L"The application window handle is not available.");
            co_return;
        }
        std::optional<std::string> output;
        if (format != ChartExportFormat::Png) {
            auto exported = format == ChartExportFormat::Svg
                ? x17::visualization::exportSvg(*m_chart, *m_chartViewport, 1200.0, 750.0)
                : x17::visualization::exportCsv(*m_chart);
            if (!exported) {
                ShowError(L"Chart export failed", to_hstring(x17::visualization::describe(exported.error())));
                co_return;
            }
            output = std::move(*exported);
        }

        const bool asSvg = format == ChartExportFormat::Svg;
        const bool asPng = format == ChartExportFormat::Png;
        mux::Media::Imaging::RenderTargetBitmap bitmap{nullptr};
        std::vector<std::uint8_t> pixels;
        if (asPng) {
            if (m_rendered) {
                m_rendered->crosshairVertical.Visibility(mux::Visibility::Collapsed);
                m_rendered->crosshairHorizontal.Visibility(mux::Visibility::Collapsed);
            }
            co_await bitmap.RenderAsync(ChartExportRegion());
            const auto buffer = co_await bitmap.GetPixelsAsync();
            if (bitmap.PixelWidth() == 0 || bitmap.PixelHeight() == 0 || buffer.Length() == 0) {
                ShowError(L"Chart export failed", L"The chart could not be rendered to pixels.");
                co_return;
            }
            pixels.resize(buffer.Length());
            Windows::Storage::Streams::DataReader::FromBuffer(buffer).ReadBytes(pixels);
        }

        pickers::FileSavePicker picker;
        picker.SuggestedStartLocation(pickers::PickerLocationId::DocumentsLibrary);
        const hstring fileType = asSvg ? L"SVG image" : asPng ? L"PNG image" : L"CSV data";
        const hstring extension = asSvg ? L".svg" : asPng ? L".png" : L".csv";
        picker.FileTypeChoices().Insert(fileType,
            winrt::single_threaded_vector<hstring>({extension}));
        picker.SuggestedFileName(asSvg ? L"x17-simulation-chart.svg"
            : asPng ? L"x17-simulation-chart.png" : L"x17-simulation-chart-data.csv");
        picker.as<::IInitializeWithWindow>()->Initialize(
            reinterpret_cast<HWND>(m_services.nativeWindowHandle));
        const auto file = co_await picker.PickSaveFileAsync();
        if (!file) {
            co_return;
        }
        if (asPng) {
            const auto stream = co_await file.OpenAsync(storage::FileAccessMode::ReadWrite);
            const auto encoder = co_await Windows::Graphics::Imaging::BitmapEncoder::CreateAsync(
                Windows::Graphics::Imaging::BitmapEncoder::PngEncoderId(), stream);
            encoder.SetPixelData(
                Windows::Graphics::Imaging::BitmapPixelFormat::Bgra8,
                Windows::Graphics::Imaging::BitmapAlphaMode::Premultiplied,
                bitmap.PixelWidth(), bitmap.PixelHeight(), 96.0, 96.0,
                winrt::array_view<std::uint8_t const>{pixels});
            co_await encoder.FlushAsync();
        } else {
            co_await storage::FileIO::WriteTextAsync(file, to_hstring(*output));
        }
    } catch (const winrt::hresult_error& error) {
        if (const auto self = weak.get()) {
            const hstring message = error.message();
            self->ShowError(L"Chart export failed", message.c_str());
        }
    }
}

} // namespace winrt::X17ForceLab::implementation

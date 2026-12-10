#include "pch.h"

#include "StatisticalAnalysisPage.xaml.h"
#if __has_include("StatisticalAnalysisPage.g.cpp")
#include "StatisticalAnalysisPage.g.cpp"
#endif

#include "PageCommon.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <format>
#include <string_view>
#include <type_traits>
#include <utility>
#include <variant>

#include <shobjidl_core.h>
#include <winrt/Microsoft.UI.Input.h>
#include <winrt/Windows.Storage.h>
#include <winrt/Windows.Storage.Pickers.h>

namespace mux = winrt::Microsoft::UI::Xaml;

namespace {

constexpr std::string_view kLogCategory{"statistics"};

[[nodiscard]] std::string signedInterval(const x17::statistics::AsymmetricUncertainty& uncertainty) {
    return std::format("+{:.3g} −{:.3g}", uncertainty.upper, uncertainty.lower);
}

[[nodiscard]] std::string gaussianEquivalent(double pValue) {
    const double z = x17::statistics::significanceFromPValue(pValue);
    return std::isfinite(z) ? std::format("{:.3g}", z) : std::string{"n/a"};
}

} // namespace

namespace winrt::X17ForceLab::implementation {

void StatisticalAnalysisPage::OnNavigatedTo(
    const Microsoft::UI::Xaml::Navigation::NavigationEventArgs& args) {
    if (const auto* services = x17::views::shellServicesFrom(args.Parameter())) {
        Attach(*services);
    }
}

void StatisticalAnalysisPage::Attach(const x17::views::ShellServices& services) {
    m_services = services;
    const auto& page = m_services.controller->navigation().descriptor(
        x17::controllers::PageId::StatisticalAnalysis);
    x17::views::applyHeader(page, PageTitle(), PageSubtitle());
    ResearchSourcesText().Text(to_hstring(x17::statistics::publishedMassSources() + "\n\n" +
        x17::data::evidenceCatalogueScope() + "\nInspect and export the complete bundle in Data Explorer."));
    if (!m_progressTimer) {
        const auto dispatcher = Microsoft::UI::Dispatching::DispatcherQueue::GetForCurrentThread();
        if (dispatcher) {
            m_progressTimer = dispatcher.CreateTimer();
            m_progressTimer.Interval(std::chrono::milliseconds{100});
            m_progressTimer.Tick([weak = get_weak()](const auto&, const auto&) {
                if (const auto self = weak.get()) {
                    self->RefreshJobs();
                }
            });
        }
    }
    RefreshJobs();
    RefreshReplication();
}

void StatisticalAnalysisPage::OnNavigatedFrom(
    const Microsoft::UI::Xaml::Navigation::NavigationEventArgs&) {
    if (m_progressTimer) {
        m_progressTimer.Stop();
    }
}

void StatisticalAnalysisPage::ReplicationError(const std::string& message) {
    ReplicationErrorInfoBar().Message(to_hstring(message));
    ReplicationErrorInfoBar().IsOpen(true);
    m_services.controller->logger().warning("replication", message);
}

void StatisticalAnalysisPage::RefreshReplication() {
    const auto& state = m_services.controller->statistics().replication();
    const bool frozen = state.has_value();
    const bool complete = frozen && state->result.has_value();
    const bool ready = frozen && state->protocolExported && !complete && !m_replicationExporting;
    ReplicationPlanPathBox().IsEnabled(!frozen && !m_replicationExporting);
    BrowseReplicationPlanButton().IsEnabled(!frozen && !m_replicationExporting);
    ReplicationUnseenCheck().IsEnabled(!frozen);
    FreezeReplicationButton().IsEnabled(!frozen && !m_replicationExporting);
    ExportReplicationPlanButton().IsEnabled(frozen && !m_replicationExporting);
    ReplicationDataPathBox().IsEnabled(ready);
    BrowseReplicationDataButton().IsEnabled(ready);
    RunReplicationButton().IsEnabled(ready);
    ExportReplicationReportButton().IsEnabled(complete && !m_replicationExporting);
    if (!state) return;
    ReplicationReportBox().Text(to_hstring(state->report));
    ReplicationStatusText().Text(to_hstring(std::format(
        "Protocol {} | frozen {} | {}. NOT A CONFIRMATION.",
        state->plan.protocolId, state->frozenAtUtc, complete ? "all planned channels evaluated; result locked"
        : state->error ? "input rejected; no statistical result" : state->protocolExported
        ? "exported; awaiting independent counts" : "export required before importing counts")));
    ReplicationErrorInfoBar().IsOpen(state->error.has_value());
    if (state->error) ReplicationErrorInfoBar().Message(to_hstring(state->error->message));
}

void StatisticalAnalysisPage::FreezeReplicationButton_Click(const IInspectable&, const mux::RoutedEventArgs&) {
    const auto result = m_services.controller->statistics().freezeReplication(
        std::filesystem::path{ReplicationPlanPathBox().Text().c_str()}, ReplicationUnseenCheck().IsChecked().Value());
    if (!result) { ReplicationError(result.error().message); return; }
    ReplicationErrorInfoBar().IsOpen(false);
    m_services.controller->logger().info("replication", "Prediction frozen locally before observation import; external registration is still required.");
    RefreshReplication();
}

void StatisticalAnalysisPage::RunReplicationButton_Click(const IInspectable&, const mux::RoutedEventArgs&) {
    const auto result = m_services.controller->statistics().evaluateReplication(
        std::filesystem::path{ReplicationDataPathBox().Text().c_str()});
    RefreshReplication();
    if (!result) { ReplicationError(result.error().message); return; }
    m_services.controller->logger().info("replication", "Evaluated every frozen channel with multiplicity-corrected excess and deficit tests; no discovery claim.");
}

void StatisticalAnalysisPage::ExportReplicationPlanButton_Click(const IInspectable&, const mux::RoutedEventArgs&) {
    ExportReplicationAsync(false);
}

void StatisticalAnalysisPage::ExportReplicationReportButton_Click(const IInspectable&, const mux::RoutedEventArgs&) {
    ExportReplicationAsync(true);
}

winrt::fire_and_forget StatisticalAnalysisPage::BrowseReplicationButton_Click(
    const IInspectable& sender, const mux::RoutedEventArgs&) {
    const auto weak = get_weak();
    const bool data = sender == BrowseReplicationDataButton();
    try {
        if (!m_services.nativeWindowHandle) { ReplicationError("The application window handle is not available."); co_return; }
        winrt::Windows::Storage::Pickers::FileOpenPicker picker;
        picker.FileTypeFilter().Append(L".json");
        picker.as<::IInitializeWithWindow>()->Initialize(reinterpret_cast<HWND>(m_services.nativeWindowHandle));
        const auto file = co_await picker.PickSingleFileAsync();
        if (file) {
            if (const auto self = weak.get()) {
                (data ? self->ReplicationDataPathBox() : self->ReplicationPlanPathBox()).Text(file.Path());
            }
        }
    } catch (const winrt::hresult_error& error) {
        if (const auto self = weak.get()) self->ReplicationError("File selection failed: " + to_string(error.message()));
    }
}

winrt::fire_and_forget StatisticalAnalysisPage::ExportReplicationAsync(bool result) {
    const auto weak = get_weak();
    const auto& state = m_services.controller->statistics().replication();
    if (m_replicationExporting) { ReplicationError("A replication export is already in progress."); co_return; }
    if (!state || (result && !state->result)) { ReplicationError("No frozen protocol or completed result is available."); co_return; }
    if (!m_services.nativeWindowHandle) { ReplicationError("The application window handle is not available."); co_return; }
    const auto text = to_hstring(result ? state->report : state->protocolJson);
    m_replicationExporting = true;
    RefreshReplication();
    std::string errorMessage;
    try {
        winrt::Windows::Storage::Pickers::FileSavePicker picker;
        picker.FileTypeChoices().Insert(result ? L"Replication report" : L"Frozen protocol",
            winrt::single_threaded_vector<hstring>({result ? L".txt" : L".json"}));
        picker.SuggestedFileName(result ? L"x17-replication-report.txt" : L"x17-frozen-protocol.json");
        picker.as<::IInitializeWithWindow>()->Initialize(reinterpret_cast<HWND>(m_services.nativeWindowHandle));
        const auto file = co_await picker.PickSaveFileAsync();
        if (file) {
            co_await winrt::Windows::Storage::FileIO::WriteTextAsync(file, text);
            if (const auto self = weak.get()) {
                if (!result) {
                    const auto marked = self->m_services.controller->statistics().markReplicationProtocolExported();
                    if (!marked) errorMessage = marked.error().message;
                }
                self->m_services.controller->logger().info("replication", "Exported " + to_string(file.Name()));
            }
        }
    } catch (const winrt::hresult_error& error) {
        errorMessage = "Replication export failed: " + to_string(error.message());
    }
    if (const auto self = weak.get()) {
        self->m_replicationExporting = false;
        self->RefreshReplication();
        if (!errorMessage.empty()) self->ReplicationError(errorMessage);
    }
}

void StatisticalAnalysisPage::ObservedOnOffButton_Click(const IInspectable&, const mux::RoutedEventArgs&) {
    const auto result = x17::controllers::StatisticalController::observedOnOffReport(
        ObservedOnBox().Value(), ObservedOffBox().Value(), ObservedTransferBox().Value(), ObservedMarginBox().Value());
    if (!result) {
        const auto message = x17::statistics::describe(result.error());
        OnOffReportBox().Text(L"");
        OnOffError().Message(to_hstring(message));
        OnOffError().IsOpen(true);
        m_services.controller->logger().warning("statistics", message);
        return;
    }
    OnOffError().IsOpen(false);
    OnOffReportBox().Text(to_hstring(*result));
}

void StatisticalAnalysisPage::EvaluateButton_Click(
    const IInspectable&, const mux::RoutedEventArgs&) {
    const auto result = m_services.controller->statistics().analyzePoisson({
        .observedCount = ObservedCountBox().Value(),
        .backgroundMean = BackgroundMeanBox().Value(),
        .signalMean = SignalMeanBox().Value()});
    if (!result) {
        StatisticsSummaryText().Text(L"No statistical result produced.");
        StatisticsDetailsText().Text(L"");
        StatisticsErrorInfoBar().Message(to_hstring(
            x17::statistics::describe(result.error())));
        StatisticsErrorInfoBar().IsOpen(true);
        return;
    }

    StatisticsErrorInfoBar().IsOpen(false);
    StatisticsSummaryText().Text(to_hstring(std::format(
        "Observed {} | H0 background {:.6g} events | H1 total {:.6g} events",
        result->observedCount, result->backgroundMean,
        result->backgroundMean + result->signalMean)));
    StatisticsDetailsText().Text(to_hstring(std::format(
        "log L(H0) = {:.8g} | log L(H1) = {:.8g} | 2 Δlog L = {:.8g} "
        "(signed, fixed hypotheses) | Exact one-sided local p-value = {:.8g}",
        result->nullLogLikelihood, result->alternativeLogLikelihood,
        result->twiceLogLikelihoodRatio, result->localUpperTailPValue)));
}

void StatisticalAnalysisPage::RunPseudoExperimentsButton_Click(
    const IInspectable&, const mux::RoutedEventArgs&) {
    if (!m_progressTimer) {
        PseudoExperimentErrorInfoBar().Message(L"The UI dispatcher is unavailable; calculation not started.");
        PseudoExperimentErrorInfoBar().IsOpen(true);
        return;
    }
    const auto started = m_services.controller->statistics().startPoissonPower({
        .backgroundMean = BackgroundMeanBox().Value(),
        .signalMean = SignalMeanBox().Value(),
        .nominalSignificance = NominalSignificanceBox().Value(),
        .experimentCount = PseudoExperimentCountBox().Value(),
        .randomSeed = PseudoExperimentSeedBox().Value()});
    if (!started) {
        PseudoExperimentErrorInfoBar().Message(to_hstring(
            x17::services::describe(started.error())));
        PseudoExperimentErrorInfoBar().IsOpen(true);
        return;
    }
    m_displayedResult.reset();
    PseudoExperimentErrorInfoBar().IsOpen(false);
    PseudoExperimentDetailsText().Text(L"");
    RefreshJobs();
}

void StatisticalAnalysisPage::CancelPseudoExperimentsButton_Click(
    const IInspectable&, const mux::RoutedEventArgs&) {
    m_services.controller->statistics().cancelPoissonPower();
    RefreshJobs();
}

void StatisticalAnalysisPage::RefreshJobs() {
    if (m_services.controller == nullptr) {
        return;
    }
    const bool pseudoExperimentsRunning = RefreshPseudoExperiments();
    const bool peakSearchRunning = RefreshPeakSearchJob();
    const bool researchRunning = RefreshResearch();
    const bool globalFitRunning = RefreshGlobalFit();
    if (m_progressTimer) {
        if (pseudoExperimentsRunning || peakSearchRunning || researchRunning || globalFitRunning) {
            m_progressTimer.Start();
        } else {
            m_progressTimer.Stop();
        }
    }
}

void StatisticalAnalysisPage::RunResearchButton_Click(const IInspectable&, const mux::RoutedEventArgs&) {
    if (!m_progressTimer) {
        ResearchErrorInfoBar().Message(L"The UI dispatcher is unavailable; research not started.");
        ResearchErrorInfoBar().IsOpen(true);
        return;
    }
    const auto started = m_services.controller->statistics().startResearch({
        ResearchMinimumBox().Value(), ResearchMaximumBox().Value(), ResearchToleranceBox().Value(),
        ResearchDepthBox().Value(), ResearchCorrelationBox().Value(),
        ResearchCouplingMinimumBox().Value(), ResearchCouplingMaximumBox().Value(), ResearchCouplingPointsBox().Value()});
    if (!started) {
        ResearchErrorInfoBar().Message(to_hstring(x17::services::describe(started.error())));
        ResearchErrorInfoBar().IsOpen(true);
        return;
    }
    m_displayedResearch.reset();
    m_researchOutcomeLogged = false;
    ResearchReportBox().Text(L"");
    EvidenceSummaryText().Text(L"Extended evidence exploration running; no conclusion yet.");
    ExportResearchButton().IsEnabled(false);
    ResearchErrorInfoBar().IsOpen(false);
    m_services.controller->logger().info("research", "Started bounded recursive research on version-pinned published parameters.");
    RefreshJobs();
}

void StatisticalAnalysisPage::CancelResearchButton_Click(const IInspectable&, const mux::RoutedEventArgs&) {
    m_services.controller->statistics().cancelResearch();
    RefreshJobs();
}

bool StatisticalAnalysisPage::RefreshResearch() {
    const auto snapshot = m_services.controller->statistics().researchSnapshot();
    const bool running = snapshot.status == x17::services::JobStatus::Running;
    RunResearchButton().IsEnabled(!running);
    CancelResearchButton().IsEnabled(running);
    ResearchMinimumBox().IsEnabled(!running);
    ResearchMaximumBox().IsEnabled(!running);
    ResearchToleranceBox().IsEnabled(!running);
    ResearchDepthBox().IsEnabled(!running);
    ResearchCorrelationBox().IsEnabled(!running);
    ResearchCouplingMinimumBox().IsEnabled(!running);
    ResearchCouplingMaximumBox().IsEnabled(!running);
    ResearchCouplingPointsBox().IsEnabled(!running);
    ResearchProgress().Value(snapshot.requested > 0
        ? 100.0 * static_cast<double>(snapshot.completed) / static_cast<double>(snapshot.requested) : 0.0);
    if (running) {
        ResearchSummaryText().Text(to_hstring(std::format("{} recursive research and validations: {} %",
            snapshot.cancellationRequested ? "Cancelling" : "Running", snapshot.completed)));
        return true;
    }
    if (snapshot.status == x17::services::JobStatus::Failed || snapshot.status == x17::services::JobStatus::Cancelled) {
        const std::string message = snapshot.error ? x17::statistics::describe(*snapshot.error)
            : snapshot.workerError ? x17::services::describe(*snapshot.workerError) : "Research stopped without a result.";
        ResearchErrorInfoBar().Message(to_hstring(message));
        ResearchErrorInfoBar().IsOpen(true);
        ResearchSummaryText().Text(L"No research result published.");
        EvidenceSummaryText().Text(L"No extended evidence result published.");
        if (!m_researchOutcomeLogged) {
            m_researchOutcomeLogged = true;
            m_services.controller->logger().warning("research", message);
        }
        return false;
    }
    if (!snapshot.result || snapshot.result == m_displayedResearch) {
        return false;
    }
    m_displayedResearch = snapshot.result;
    const auto& result = *snapshot.result;
    const auto& research = result.research;
    const auto passed = std::ranges::count(result.validations, x17::diagnostics::ValidationStatus::Pass,
                                           &x17::diagnostics::ValidationResult::status);
    ResearchErrorInfoBar().IsOpen(false);
    ResearchReportBox().Text(to_hstring(result.report));
    ResearchSummaryText().Text(to_hstring(std::format(
        "Recursive research: {}{} | mass {:.6f} +/- {:.6f} MeV/c² | {} refinements, {} sensitivity checks | "
        "Physics validations: {} / {} PASS. NOT A DISCOVERY.",
        research.converged ? "CONVERGED" : "DEPTH LIMIT",
        research.boundaryLimited ? " / BOUNDARY WARNING" : "",
        research.fit.mass, research.fit.standardError, research.steps.size(), research.sensitivity.size(),
        passed, result.validations.size())));
    EvidenceSummaryText().Text(to_hstring(std::format(
        "Bundled evidence: {} records audited | {} family/correlation fits | {} benchmark sweeps of {} couplings. "
        "See the coverage guide, {} pairwise mass differences and {} lifetime record(s) with spin-specific coupling ceilings. "
        "Confirmation NOT ESTABLISHED; see every result and exclusion assumption in the report.",
        result.exploration.audit.size(), result.exploration.familyFits.size(), result.exploration.couplingScans.size(),
        result.exploration.options.couplingPoints, research.contrasts.size(), result.exploration.lifetimes.size())));
    ExportResearchButton().IsEnabled(true);
    if (!m_researchOutcomeLogged) {
        m_researchOutcomeLogged = true;
        m_services.controller->logger().info("research", to_string(ResearchSummaryText().Text()));
    }
    return false;
}

void StatisticalAnalysisPage::ExportResearchButton_Click(const IInspectable&, const mux::RoutedEventArgs&) {
    ExportReportAsync(false);
}

void StatisticalAnalysisPage::RunGlobalFitButton_Click(const IInspectable&, const mux::RoutedEventArgs&) {
    if (!m_progressTimer) {
        GlobalFitErrorInfoBar().Message(L"The UI dispatcher is unavailable; joint fit not started.");
        GlobalFitErrorInfoBar().IsOpen(true);
        return;
    }
    const auto started = m_services.controller->statistics().startGlobalFit({
        std::filesystem::path{GlobalFitPathBox().Text().c_str()}, GlobalFitMinimumBox().Value(),
        GlobalFitMaximumBox().Value(), GlobalFitMassPointsBox().Value(), GlobalFitToysBox().Value(), GlobalFitSeedBox().Value()});
    if (!started) {
        GlobalFitErrorInfoBar().Message(to_hstring(x17::services::describe(started.error())));
        GlobalFitErrorInfoBar().IsOpen(true);
        return;
    }
    m_displayedGlobalFit.reset();
    m_globalFitOutcomeLogged = false;
    GlobalFitReportBox().Text(L"");
    GlobalFitErrorInfoBar().IsOpen(false);
    m_services.controller->logger().info("joint-fit", "Started sourced joint spectrum search; no discovery claim.");
    RefreshJobs();
}

void StatisticalAnalysisPage::CancelGlobalFitButton_Click(const IInspectable&, const mux::RoutedEventArgs&) {
    m_services.controller->statistics().cancelGlobalFit();
    RefreshJobs();
}

void StatisticalAnalysisPage::ExportGlobalFitButton_Click(const IInspectable&, const mux::RoutedEventArgs&) {
    ExportReportAsync(true);
}

winrt::fire_and_forget StatisticalAnalysisPage::BrowseGlobalFitButton_Click(const IInspectable&, const mux::RoutedEventArgs&) {
    const auto weak = get_weak();
    try {
        if (!m_services.nativeWindowHandle) {
            GlobalFitErrorInfoBar().Message(L"The application window handle is not available.");
            GlobalFitErrorInfoBar().IsOpen(true);
            co_return;
        }
        winrt::Windows::Storage::Pickers::FileOpenPicker picker;
        picker.FileTypeFilter().Append(L".json");
        picker.as<::IInitializeWithWindow>()->Initialize(reinterpret_cast<HWND>(m_services.nativeWindowHandle));
        const auto file = co_await picker.PickSingleFileAsync();
        if (file) {
            if (const auto self = weak.get()) self->GlobalFitPathBox().Text(file.Path());
        }
    } catch (const winrt::hresult_error& error) {
        if (const auto self = weak.get()) {
            self->GlobalFitErrorInfoBar().Message(error.message());
            self->GlobalFitErrorInfoBar().IsOpen(true);
            self->m_services.controller->logger().error("joint-fit", "File selection failed: " + to_string(error.message()));
        }
    }
}

bool StatisticalAnalysisPage::RefreshGlobalFit() {
    const auto snapshot = m_services.controller->statistics().globalFitSnapshot();
    const bool running = snapshot.status == x17::services::JobStatus::Running;
    RunGlobalFitButton().IsEnabled(!running);
    CancelGlobalFitButton().IsEnabled(running);
    BrowseGlobalFitButton().IsEnabled(!running);
    GlobalFitPathBox().IsEnabled(!running);
    for (const auto& box : {GlobalFitMinimumBox(), GlobalFitMaximumBox(), GlobalFitMassPointsBox(),
                           GlobalFitToysBox(), GlobalFitSeedBox()}) box.IsEnabled(!running);
    ExportGlobalFitButton().IsEnabled(!running && snapshot.result != nullptr);
    GlobalFitProgress().Value(snapshot.requested > 0
        ? 100.0 * static_cast<double>(snapshot.completed) / static_cast<double>(snapshot.requested) : 0.0);
    if (running) {
        GlobalFitSummaryText().Text(to_hstring(std::format("{} joint spectrum search: {} / {} fits",
            snapshot.cancellationRequested ? "Cancelling" : "Running", snapshot.completed, snapshot.requested)));
        return true;
    }
    if (snapshot.status == x17::services::JobStatus::Failed || snapshot.status == x17::services::JobStatus::Cancelled) {
        const std::string message = snapshot.error ? x17::statistics::describe(*snapshot.error)
            : snapshot.workerError ? x17::services::describe(*snapshot.workerError) : "Joint fit stopped without a result.";
        m_displayedGlobalFit.reset();
        GlobalFitReportBox().Text(L"");
        GlobalFitSummaryText().Text(L"No joint spectrum result published.");
        GlobalFitErrorInfoBar().Message(to_hstring(message));
        GlobalFitErrorInfoBar().IsOpen(true);
        if (!m_globalFitOutcomeLogged) {
            m_globalFitOutcomeLogged = true;
            m_services.controller->logger().warning("joint-fit", message);
        }
    } else if (snapshot.result && snapshot.result != m_displayedGlobalFit) {
        m_displayedGlobalFit = snapshot.result;
        const auto& result = snapshot.result->analysis;
        GlobalFitErrorInfoBar().IsOpen(false);
        GlobalFitReportBox().Text(to_hstring(snapshot.result->report));
        GlobalFitSummaryText().Text(to_hstring(std::format(
            "Joint spectrum search: COMPLETED | {} datasets | {} mass points | best grid mass {:.6g} MeV/c^2 | "
            "{} / {} null maxima >= observed. NOT A CONFIRMATION.",
            result.data.datasets.size(), result.scan.size(), result.scan[result.bestIndex].mass,
            result.exceeding, result.nullMaxima.size())));
        if (!m_globalFitOutcomeLogged) {
            m_globalFitOutcomeLogged = true;
            m_services.controller->logger().info("joint-fit", to_string(GlobalFitSummaryText().Text()));
        }
    }
    return false;
}

winrt::fire_and_forget StatisticalAnalysisPage::ExportReportAsync(bool joint) {
    const auto weak = get_weak();
    try {
        if (joint ? !m_displayedGlobalFit : !m_displayedResearch) {
            co_return;
        }
        if (m_services.nativeWindowHandle == 0) {
            const auto bar = joint ? GlobalFitErrorInfoBar() : ResearchErrorInfoBar();
            bar.Message(L"The application window handle is not available.");
            bar.IsOpen(true);
            co_return;
        }
        const auto report = to_hstring(joint ? m_displayedGlobalFit->report : m_displayedResearch->report);
        winrt::Windows::Storage::Pickers::FileSavePicker picker;
        picker.FileTypeChoices().Insert(L"Research report", winrt::single_threaded_vector<hstring>({L".txt"}));
        picker.SuggestedFileName(joint ? L"x17-joint-spectrum-search.txt" : L"x17-published-mass-research.txt");
        picker.as<::IInitializeWithWindow>()->Initialize(reinterpret_cast<HWND>(m_services.nativeWindowHandle));
        const auto file = co_await picker.PickSaveFileAsync();
        if (!file) {
            co_return;
        }
        co_await winrt::Windows::Storage::FileIO::WriteTextAsync(file, report);
        if (const auto self = weak.get()) {
            self->m_services.controller->logger().info(joint ? "joint-fit" : "research", "Research report exported: " + to_string(file.Name()));
        }
    } catch (const winrt::hresult_error& error) {
        if (const auto self = weak.get()) {
            const auto bar = joint ? self->GlobalFitErrorInfoBar() : self->ResearchErrorInfoBar();
            bar.Message(error.message());
            bar.IsOpen(true);
            self->m_services.controller->logger().error(joint ? "joint-fit" : "research", "Report export failed: " + to_string(error.message()));
        }
    }
}

bool StatisticalAnalysisPage::RefreshPseudoExperiments() {
    const auto snapshot = m_services.controller->statistics().pseudoExperimentSnapshot();
    const bool running = snapshot.status == x17::services::JobStatus::Running;
    RunPseudoExperimentsButton().IsEnabled(!running);
    CancelPseudoExperimentsButton().IsEnabled(running);
    PseudoExperimentProgress().Value(snapshot.requested > 0
        ? 100.0 * static_cast<double>(snapshot.completed) / static_cast<double>(snapshot.requested) : 0.0);
    if (running) {
        PseudoExperimentSummaryText().Text(to_hstring(std::format(
            "{} pseudo-experiments: {} of {} per hypothesis",
            snapshot.cancellationRequested ? "Cancelling" : "Running", snapshot.completed, snapshot.requested)));
        return true;
    }
    if (snapshot.status == x17::services::JobStatus::Cancelled ||
        snapshot.status == x17::services::JobStatus::Failed) {
        PseudoExperimentSummaryText().Text(snapshot.status == x17::services::JobStatus::Cancelled
            ? L"Pseudo-experiments cancelled; no complete result." : L"No pseudo-experiment result produced.");
        PseudoExperimentDetailsText().Text(L"");
        if (snapshot.error) {
            PseudoExperimentErrorInfoBar().Message(to_hstring(x17::statistics::describe(*snapshot.error)));
        } else if (snapshot.workerError) {
            PseudoExperimentErrorInfoBar().Message(to_hstring(x17::services::describe(*snapshot.workerError)));
        }
        PseudoExperimentErrorInfoBar().IsOpen(true);
        return false;
    }
    if (!snapshot.result || snapshot.result == m_displayedResult) {
        return false;
    }
    m_displayedResult = snapshot.result;
    const auto& result = snapshot.result;
    PseudoExperimentSummaryText().Text(to_hstring(std::format(
        "Empirical false-positive rate = {:.5g} ± {:.3g} | "
        "Empirical power = {:.5g} ± {:.3g} (Monte Carlo standard errors)",
        result->empiricalFalsePositiveRate, result->nullMonteCarloStandardError,
        result->empiricalPower, result->alternativeMonteCarloStandardError)));
    PseudoExperimentDetailsText().Text(to_hstring(std::format(
        "Reject H0 when N ≥ {} | Nominal local threshold = {:.6g} | {} trials per hypothesis | "
        "Seed {} | H0 mean {:.6g}, H1 mean {:.6g} | SIMULATION | "
        "Repeatability is tied to the C++ standard-library implementation.",
        result->criticalCount, result->nominalSignificance, result->experimentCount,
        result->randomSeed, result->backgroundMean, result->backgroundMean + result->signalMean)));
    return false;
}

void StatisticalAnalysisPage::EvaluateInferenceButton_Click(
    const IInspectable&, const mux::RoutedEventArgs&) {
    const auto result = m_services.controller->statistics().inferPoisson({
        .observedCount = ObservedCountBox().Value(),
        .backgroundMean = BackgroundMeanBox().Value(),
        .testedSignal = SignalMeanBox().Value(),
        .backgroundStandardDeviation = BackgroundDeviationBox().Value(),
        .intervalProbability = IntervalProbabilityBox().Value(),
        .exposure = ExposureBox().Value(),
        .priorShape = PriorShapeBox().Value(),
        .priorRate = PriorRateBox().Value()});
    InferenceErrorInfoBar().IsOpen(!result);
    if (!result) {
        InferenceSummaryText().Text(L"No interval inference produced.");
        InferenceErrorInfoBar().Message(to_hstring(x17::statistics::describe(result.error())));
        return;
    }
    InferenceSummaryText().Text(to_hstring(std::format(
        "Profile likelihood q = {:.6g}; best signal = {:.6g}, best background = {:.6g}, "
        "background at tested signal = {:.6g}. No calibrated p-value or sigma.\n"
        "Garwood {:.3g}% confidence interval for TOTAL mean: [{:.6g}, {:.6g}] events.\n"
        "Gamma posterior (shape {:.6g}, rate {:.6g}): TOTAL rate mean {:.6g}, standard deviation {:.6g}; "
        "{:.3g}% equal-tail credible interval [{:.6g}, {:.6g}] per exposure unit. STATISTICAL RESULT",
        result->profile.statistic, result->profile.bestSignal, result->profile.bestBackground,
        result->profile.testedBackground, 100.0 * result->confidenceInterval.probability,
        result->confidenceInterval.lower, result->confidenceInterval.upper,
        result->posterior.shape, result->posterior.rate, result->posterior.mean,
        result->posterior.standardDeviation, 100.0 * result->posterior.credibleInterval.probability,
        result->posterior.credibleInterval.lower, result->posterior.credibleInterval.upper)));
}

x17::controllers::PeakSearchInput StatisticalAnalysisPage::PeakInput() {
    return {
        .minimumMass = PeakMinimumMassBox().Value(),
        .maximumMass = PeakMaximumMassBox().Value(),
        .binCount = PeakBinCountBox().Value(),
        .peakMass = PeakMassBox().Value(),
        .peakResolution = PeakResolutionBox().Value(),
        .openingAngleDegrees = PeakOpeningAngleBox().Value(),
        .expectedSignal = PeakSignalBox().Value(),
        .expectedBackground = PeakBackgroundBox().Value(),
        .backgroundSlope = PeakSlopeBox().Value(),
        .uncertaintyPercent = {EnergyScaleUncertaintyBox().Value(), AngularScaleUncertaintyBox().Value(),
                               ResolutionUncertaintyBox().Value(), EfficiencyUncertaintyBox().Value(),
                               BackgroundNormalizationUncertaintyBox().Value()}};
}

std::optional<std::vector<std::uint64_t>> StatisticalAnalysisPage::ParsedCounts(
    const mux::Controls::InfoBar& errorBar) {
    auto counts = x17::controllers::StatisticalController::parseCounts(to_string(PeakCountsBox().Text()));
    if (!counts) {
        if (errorBar == PeakJobErrorInfoBar()) {
            errorBar.Title(L"Peak-search calculation unavailable");
            errorBar.Severity(mux::Controls::InfoBarSeverity::Error);
        }
        errorBar.Message(to_hstring(x17::statistics::describe(counts.error())));
        errorBar.IsOpen(true);
        return std::nullopt;
    }
    return std::move(*counts);
}

std::string StatisticalAnalysisPage::CountsProvenance() {
    const auto text = to_string(PeakCountsBox().Text());
    if (!m_generatedCounts.empty() && text == m_generatedCounts) {
        return m_generatedCountsLabel;
    }
    return "USER INPUT counts";
}

void StatisticalAnalysisPage::PeakCountsBox_TextChanged(const IInspectable&, const mux::Controls::TextChangedEventArgs&) {
    const auto text = to_string(PeakCountsBox().Text());
    if (!m_generatedCounts.empty() && text == m_generatedCounts) {
        PeakCountsProvenanceText().Text(to_hstring(m_generatedCountsLabel + "; edit them to enter your own counts (USER INPUT)."));
    } else if (text.find_first_not_of(" ,;\t\r\n") == std::string::npos) {
        PeakCountsProvenanceText().Text(L"No counts entered. Typed counts are USER INPUT.");
    } else {
        PeakCountsProvenanceText().Text(L"Counts typed or edited by the user: USER INPUT, not experimental data from this application.");
    }
}

void StatisticalAnalysisPage::GeneratePeakDataButton_Click(const IInspectable&, const mux::RoutedEventArgs&) {
    const double signalStrength = InjectedSignalStrengthBox().Value();
    const double seed = PseudoDataSeedBox().Value();
    const auto data = x17::controllers::StatisticalController::generatePeakSearchData(PeakInput(), signalStrength, seed);
    if (!data) {
        PeakSearchErrorInfoBar().Message(to_hstring(x17::statistics::describe(data.error())));
        PeakSearchErrorInfoBar().IsOpen(true);
        return;
    }
    PeakSearchErrorInfoBar().IsOpen(false);
    m_generatedCounts = x17::controllers::StatisticalController::formatCounts(*data);
    m_generatedCountsLabel = std::format(
        "SIMULATION pseudo-data: {} bins, injected μ = {:.6g}, seed {}, nominal nuisances", data->size(), signalStrength, seed);
    PeakCountsBox().Text(to_hstring(m_generatedCounts));
    m_services.controller->logger().info(std::string{kLogCategory}, std::format(
        "Peak-search pseudo-data generated: {} bins, mu = {:.6g}, seed {} (SIMULATION)", data->size(), signalStrength, seed));
}

void StatisticalAnalysisPage::FitPeakButton_Click(const IInspectable&, const mux::RoutedEventArgs&) {
    const auto counts = ParsedCounts(PeakSearchErrorInfoBar());
    if (!counts) {
        PeakFitSummaryText().Text(L"No peak-search fit produced.");
        PeakFitDetailsText().Text(L"");
        return;
    }
    const auto input = PeakInput();
    const auto result = x17::controllers::StatisticalController::analyzePeakSearch(input, *counts);
    if (!result) {
        PeakSearchErrorInfoBar().Message(to_hstring(x17::statistics::describe(result.error())));
        PeakSearchErrorInfoBar().IsOpen(true);
        PeakFitSummaryText().Text(L"No peak-search fit produced.");
        PeakFitDetailsText().Text(L"");
        m_services.controller->logger().warning(std::string{kLogCategory},
            std::string{"Peak-search fit failed: "} + x17::statistics::describe(result.error()));
        return;
    }
    PeakSearchErrorInfoBar().IsOpen(false);
    const auto& fit = result->bestFit;
    PeakFitSummaryText().Text(to_hstring(std::format(
        "μ̂ = {:.4g} {} (stat) {} (syst) | q0 = {:.4g}, local asymptotic p = {:.3g} (one-sided Z = {:.3g}) | "
        "Expected Z for μ = 1 (Asimov) = {:.3g}",
        fit.signalStrength, signedInterval(result->statistical), signedInterval(result->systematic),
        result->discoveryStatistic, result->asymptoticLocalPValue, result->asymptoticLocalSignificance,
        result->expectedSignificance)));
    std::string pulls;
    std::string conditionalPulls;
    for (const auto nuisance : x17::statistics::kNuisances) {
        const auto k = static_cast<std::size_t>(nuisance);
        if (input.uncertaintyPercent[k] > 0.0) {
            pulls += std::format("{}{} {:+.3f}", pulls.empty() ? "" : ", ", x17::statistics::name(nuisance), fit.nuisances[k]);
            conditionalPulls += std::format("{}{} {:+.3f}", conditionalPulls.empty() ? "" : ", ",
                x17::statistics::name(nuisance), result->backgroundOnlyFit.nuisances[k]);
        }
    }
    PeakFitDetailsText().Text(to_hstring(std::format(
        "Total 68.27 % profile-likelihood interval (−2 Δln L = 1): {}{}. Statistical part: nuisances fixed at their best fit; "
        "systematic part = √(total² − stat²) per side.\n"
        "Post-fit pulls θ̂ (prior widths): {} | background-only fit θ̂̂: {} | {} fit iterations.\n"
        "{} bins, {}. Local significance only: no look-elsewhere correction (run the look-elsewhere scan below). "
        "STATISTICAL RESULT, not a discovery claim.",
        signedInterval(result->total), result->lowerEndAtBoundary ? " (lower end truncated at μ = 0)" : "",
        pulls.empty() ? std::string{"none (all uncertainties 0 %)"} : pulls,
        conditionalPulls.empty() ? std::string{"none"} : conditionalPulls, fit.iterations,
        counts->size(), CountsProvenance())));
    m_services.controller->logger().info(std::string{kLogCategory}, std::format(
        "Peak-search fit: mu_hat = {:.6g}, stat {}, syst {}, q0 = {:.6g}, local p = {:.6g}, {}",
        fit.signalStrength, signedInterval(result->statistical), signedInterval(result->systematic),
        result->discoveryStatistic, result->asymptoticLocalPValue, CountsProvenance()));
}

void StatisticalAnalysisPage::StartedPeakJob(
    const std::expected<void, x17::services::JobError>& started, std::string description) {
    if (!started) {
        PeakJobErrorInfoBar().Title(L"Peak-search calculation unavailable");
        PeakJobErrorInfoBar().Severity(mux::Controls::InfoBarSeverity::Error);
        PeakJobErrorInfoBar().Message(to_hstring(x17::services::describe(started.error())));
        PeakJobErrorInfoBar().IsOpen(true);
        return;
    }
    m_peakJobDescription = std::move(description);
    m_peakJobCounts = CountsProvenance();
    m_peakJobOutcomeLogged = false;
    m_displayedPeakResult.reset();
    PeakJobErrorInfoBar().IsOpen(false);
    PeakJobDetailsText().Text(L"");
    ClearPeakChart(L"The chart appears when the calculation completes.");
    m_services.controller->logger().info(std::string{kLogCategory},
        std::format("Started {} ({})", m_peakJobDescription, m_peakJobCounts));
    RefreshJobs();
}

void StatisticalAnalysisPage::ScanLikelihoodButton_Click(const IInspectable&, const mux::RoutedEventArgs&) {
    auto counts = ParsedCounts(PeakJobErrorInfoBar());
    if (!counts) {
        return;
    }
    StartedPeakJob(m_services.controller->statistics().startPeakSearchScan(PeakInput(), std::move(*counts),
        {ScanMaximumBox().Value(), ScanPointsBox().Value(), QuadratureOrderBox().Value()}), "likelihood scan");
}

void StatisticalAnalysisPage::RunPeakToysButton_Click(const IInspectable&, const mux::RoutedEventArgs&) {
    auto counts = ParsedCounts(PeakJobErrorInfoBar());
    if (!counts) {
        return;
    }
    StartedPeakJob(m_services.controller->statistics().startPeakSearchPseudoExperiments(PeakInput(), std::move(*counts),
        {PeakToyCountBox().Value(), PeakToySeedBox().Value()}), "background-only pseudo-experiments");
}

void StatisticalAnalysisPage::RunLookElsewhereButton_Click(const IInspectable&, const mux::RoutedEventArgs&) {
    auto counts = ParsedCounts(PeakJobErrorInfoBar());
    if (!counts) {
        return;
    }
    StartedPeakJob(m_services.controller->statistics().startPeakSearchLookElsewhere(PeakInput(), std::move(*counts),
        {LeeMinimumMassBox().Value(), LeeMaximumMassBox().Value(), LeeMassPointsBox().Value(),
         PeakToyCountBox().Value(), PeakToySeedBox().Value()}), "look-elsewhere scan");
}

void StatisticalAnalysisPage::CancelPeakJobButton_Click(const IInspectable&, const mux::RoutedEventArgs&) {
    m_services.controller->statistics().cancelPeakSearchJob();
    RefreshJobs();
}

bool StatisticalAnalysisPage::RefreshPeakSearchJob() {
    const auto snapshot = m_services.controller->statistics().peakSearchSnapshot();
    const bool running = snapshot.status == x17::services::JobStatus::Running;
    ScanLikelihoodButton().IsEnabled(!running);
    RunPeakToysButton().IsEnabled(!running);
    RunLookElsewhereButton().IsEnabled(!running);
    CancelPeakJobButton().IsEnabled(running);
    PeakJobProgress().Value(snapshot.requested > 0
        ? 100.0 * static_cast<double>(snapshot.completed) / static_cast<double>(snapshot.requested) : 0.0);
    if (running) {
        PeakJobSummaryText().Text(to_hstring(std::format("{} {}: {} of {} steps",
            snapshot.cancellationRequested ? "Cancelling" : "Running", m_peakJobDescription,
            snapshot.completed, snapshot.requested)));
        return true;
    }
    if (snapshot.status == x17::services::JobStatus::Cancelled ||
        snapshot.status == x17::services::JobStatus::Failed) {
        const bool cancelled = snapshot.status == x17::services::JobStatus::Cancelled;
        PeakJobSummaryText().Text(cancelled ? L"Calculation cancelled; no complete result."
                                            : L"No peak-search calculation result produced.");
        PeakJobDetailsText().Text(L"");
        std::string message = snapshot.error ? x17::statistics::describe(*snapshot.error)
                            : snapshot.workerError ? x17::services::describe(*snapshot.workerError)
                                                   : "The calculation stopped without a result.";
        PeakJobErrorInfoBar().Title(cancelled ? L"Calculation cancelled" : L"Peak-search calculation unavailable");
        PeakJobErrorInfoBar().Severity(cancelled ? mux::Controls::InfoBarSeverity::Warning
                                                 : mux::Controls::InfoBarSeverity::Error);
        PeakJobErrorInfoBar().Message(to_hstring(message));
        PeakJobErrorInfoBar().IsOpen(true);
        if (!m_peakJobOutcomeLogged) {
            m_peakJobOutcomeLogged = true;
            m_services.controller->logger().warning(std::string{kLogCategory},
                std::format("{} {}: {}", m_peakJobDescription, cancelled ? "cancelled" : "failed", message));
        }
        return false;
    }
    if (!snapshot.result || snapshot.result == m_displayedPeakResult) {
        return false;
    }
    m_displayedPeakResult = snapshot.result;
    PeakJobErrorInfoBar().IsOpen(false);
    DisplayPeakJobResult(*snapshot.result);
    return false;
}

void StatisticalAnalysisPage::DisplayPeakJobResult(const x17::controllers::PeakSearchJobResult& result) {
    using Controller = x17::controllers::StatisticalController;
    std::string logLine;
    std::visit([&](const auto& value) {
        using T = std::decay_t<decltype(value)>;
        if constexpr (std::is_same_v<T, x17::statistics::LikelihoodScan>) {
            PeakJobSummaryText().Text(to_hstring(std::format(
                "Likelihood scan: μ̂ = {:.4g} | 95 % credible upper limit = {:.4g} (flat prior on [0, {:.4g}])",
                value.bestSignalStrength, value.credibleUpperLimit95, value.maximumSignalStrength)));
            PeakJobDetailsText().Text(to_hstring(std::format(
                "{} points. Curves: nuisances profiled (total), fixed at the best fit (statistical only) and marginalised over "
                "their Gaussian priors by a Gauss–Hermite product rule of order {} ({} nodes). The credible limit depends on "
                "the flat prior and on the scan maximum. {}. STATISTICAL RESULT.",
                value.points.size(), value.quadratureOrder, value.quadratureNodes, m_peakJobCounts)));
            logLine = std::format("Likelihood scan completed: mu_hat = {:.6g}, 95% credible upper limit = {:.6g}, {} nodes",
                value.bestSignalStrength, value.credibleUpperLimit95, value.quadratureNodes);
            ShowPeakChart(Controller::likelihoodScanChart(value), "x17-likelihood-scan");
        } else if constexpr (std::is_same_v<T, x17::statistics::TestStatisticDistribution>) {
            const auto converged = value.nullStatistics.size();
            PeakJobSummaryText().Text(to_hstring(value.exceeding == 0
                ? std::format("Empirical p estimate = 0 (0/{} exceedances; MC resolution {:.3g}, NOT an upper bound) | "
                              "observed q0 = {:.4g} | asymptotic p = {:.3g}", converged,
                              1.0 / static_cast<double>(converged), value.observedStatistic,
                              value.asymptoticPValue)
                : std::format("Empirical p = {:.4g} ± {:.2g} (one-sided Z = {}) | asymptotic p = {:.3g} | observed q0 = {:.4g}",
                              value.empiricalPValue, value.empiricalPValueError, gaussianEquivalent(value.empiricalPValue),
                              value.asymptoticPValue, value.observedStatistic)));
            PeakJobDetailsText().Text(to_hstring(std::format(
                "{} of {} pseudo-experiments converged ({} excluded); {} with q0 ≥ observed. Generated with the "
                "background-only fit θ̂̂ and randomised auxiliary measurements; seed {}. SIMULATION; repeatability is tied "
                "to the C++ standard-library implementation. {}.",
                converged, value.requested, value.failedFits, value.exceeding, value.seed, m_peakJobCounts)));
            logLine = std::format("Pseudo-experiments completed: {} converged, {} excluded, empirical p = {:.6g}, "
                                  "asymptotic p = {:.6g}, seed {}",
                converged, value.failedFits, value.empiricalPValue, value.asymptoticPValue, value.seed);
            ShowPeakChart(Controller::testStatisticChart(value), "x17-q0-distribution");
        } else {
            const auto converged = value.nullMaxima.size();
            const auto& best = value.scan[value.bestIndex];
            PeakJobSummaryText().Text(to_hstring(std::format(
                "Largest local excess at {:.4g} MeV/c²: local p = {:.3g} (Z = {}) | global p {}",
                best.mass, value.minimumLocalPValue, gaussianEquivalent(value.minimumLocalPValue),
                value.exceeding == 0
                    ? std::format("estimate = 0 (0/{} exceedances; MC resolution {:.3g}, NOT an upper bound)",
                                  converged, 1.0 / static_cast<double>(converged))
                    : std::format("= {:.4g} ± {:.2g} (Z = {})", value.globalPValue, value.globalPValueError,
                                  gaussianEquivalent(value.globalPValue)))));
            PeakJobDetailsText().Text(to_hstring(std::format(
                "{} hypothesised masses from {:.4g} to {:.4g} MeV/c²; {} of {} background-only pseudo-experiments converged "
                "({} excluded) and were refitted at every mass; seed {}. The global p-value accounts for searching the whole "
                "mass window. {}. STATISTICAL RESULT.",
                value.scan.size(), value.scan.front().mass, value.scan.back().mass, converged, value.requested,
                value.failedFits, value.seed, m_peakJobCounts)));
            logLine = std::format("Look-elsewhere scan completed: best mass {:.6g} MeV/c^2, local p = {:.6g}, "
                                  "global p {} ({} exceeding of {} converged), seed {}",
                best.mass, value.minimumLocalPValue,
                value.exceeding == 0 ? "estimate = 0 (not an upper bound)"
                                     : std::format("= {:.6g}", value.globalPValue),
                value.exceeding, converged, value.seed);
            ShowPeakChart(Controller::lookElsewhereChart(value), "x17-look-elsewhere");
        }
    }, result);
    if (!m_peakJobOutcomeLogged) {
        m_peakJobOutcomeLogged = true;
        m_services.controller->logger().info(std::string{kLogCategory}, logLine + " (" + m_peakJobCounts + ")");
    }
}

void StatisticalAnalysisPage::ShowPeakChart(
    std::expected<x17::visualization::Chart, x17::visualization::ChartError> chart, std::string fileStem) {
    if (!chart) {
        ClearPeakChart(to_hstring(std::string{"No chart: "} + x17::visualization::describe(chart.error())));
        return;
    }
    m_peakChart = std::move(*chart);
    m_peakViewport.emplace(*m_peakChart);
    m_peakChartFileStem = std::move(fileStem);
    std::string hint = m_peakChart->title + ". Series: ";
    for (std::size_t index = 0; index < m_peakChart->series.size(); ++index) {
        const auto& series = m_peakChart->series[index];
        hint += std::format("{}{} ({})", index == 0 ? "" : "; ", series.label, x17::core::label(series.provenance));
    }
    PeakJobTooltipText().Text(to_hstring(hint + ". Hover over the chart to read values."));
    ExportPeakJobCsvButton().IsEnabled(true);
    ExportPeakJobSvgButton().IsEnabled(true);
    RenderPeakChart();
}

void StatisticalAnalysisPage::ClearPeakChart(const hstring& hint) {
    m_peakChart.reset();
    m_peakViewport.reset();
    PeakJobTooltipText().Text(hint);
    ExportPeakJobCsvButton().IsEnabled(false);
    ExportPeakJobSvgButton().IsEnabled(false);
    RenderPeakChart();
}

void StatisticalAnalysisPage::RenderPeakChart() {
    m_peakRendered.reset();
    if (!m_peakChart || !m_peakViewport) {
        PeakJobCanvas().Children().Clear();
        return;
    }
    m_peakRendered = x17::views::renderChart(PeakJobCanvas(), *m_peakChart, *m_peakViewport);
}

void StatisticalAnalysisPage::PeakJobCanvas_SizeChanged(const IInspectable&, const mux::SizeChangedEventArgs&) {
    RenderPeakChart();
}

void StatisticalAnalysisPage::PeakJobCanvas_PointerMoved(
    const IInspectable&, const mux::Input::PointerRoutedEventArgs& args) {
    if (!m_peakChart || !m_peakViewport || !m_peakRendered) {
        return;
    }
    const auto point = args.GetCurrentPoint(PeakJobCanvas()).Position();
    if (const auto text = x17::views::updateCrosshair(
            *m_peakRendered, *m_peakChart, *m_peakViewport, {point.X, point.Y});
        !text.empty()) {
        PeakJobTooltipText().Text(text);
    }
}

void StatisticalAnalysisPage::ExportPeakJobCsvButton_Click(const IInspectable&, const mux::RoutedEventArgs&) {
    ExportPeakChartAsync(false);
}

void StatisticalAnalysisPage::ExportPeakJobSvgButton_Click(const IInspectable&, const mux::RoutedEventArgs&) {
    ExportPeakChartAsync(true);
}

winrt::fire_and_forget StatisticalAnalysisPage::ExportPeakChartAsync(bool svg) {
    namespace pickers = winrt::Windows::Storage::Pickers;
    const auto weak = get_weak();
    const auto reportFailure = [weak](const hstring& message) {
        if (const auto self = weak.get()) {
            self->PeakJobErrorInfoBar().Title(L"Export failed");
            self->PeakJobErrorInfoBar().Severity(mux::Controls::InfoBarSeverity::Error);
            self->PeakJobErrorInfoBar().Message(message);
            self->PeakJobErrorInfoBar().IsOpen(true);
            if (self->m_services.controller != nullptr) {
                self->m_services.controller->logger().error(std::string{kLogCategory},
                    "Peak-search chart export failed: " + to_string(message));
            }
        }
    };
    try {
        if (!m_peakChart || !m_peakViewport || m_services.controller == nullptr) {
            co_return;
        }
        if (m_services.nativeWindowHandle == 0) {
            reportFailure(L"The application window handle is not available.");
            co_return;
        }
        auto exported = svg ? x17::visualization::exportSvg(*m_peakChart, *m_peakViewport, 1200.0, 750.0)
                            : x17::visualization::exportCsv(*m_peakChart);
        if (!exported) {
            reportFailure(to_hstring(x17::visualization::describe(exported.error())));
            co_return;
        }
        const hstring content = to_hstring(*exported);
        const hstring fileName = to_hstring(m_peakChartFileStem + (svg ? ".svg" : "-data.csv"));

        pickers::FileSavePicker picker;
        picker.SuggestedStartLocation(pickers::PickerLocationId::DocumentsLibrary);
        picker.FileTypeChoices().Insert(svg ? L"SVG image" : L"CSV data",
            winrt::single_threaded_vector<hstring>({svg ? hstring{L".svg"} : hstring{L".csv"}}));
        picker.SuggestedFileName(fileName);
        picker.as<::IInitializeWithWindow>()->Initialize(reinterpret_cast<HWND>(m_services.nativeWindowHandle));
        const auto file = co_await picker.PickSaveFileAsync();
        if (!file) {
            co_return;
        }
        co_await winrt::Windows::Storage::FileIO::WriteTextAsync(file, content);
        if (const auto self = weak.get(); self && self->m_services.controller != nullptr) {
            self->m_services.controller->logger().info(std::string{kLogCategory}, std::format(
                "Peak-search chart exported as {}: {}", svg ? "SVG" : "CSV", to_string(file.Name())));
        }
    } catch (const winrt::hresult_error& error) {
        reportFailure(error.message());
    }
}

} // namespace winrt::X17ForceLab::implementation

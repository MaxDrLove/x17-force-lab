#pragma once

#include "StatisticalAnalysisPage.g.h"
#include "ChartRenderer.h"
#include "PageHost.h"
#include "controllers/StatisticalController.h"
#include "visualization/Chart.h"
#include <winrt/Microsoft.UI.Dispatching.h>

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace winrt::X17ForceLab::implementation {

/// Fixed-background Poisson counting analysis plus a binned peak search with systematic uncertainties.
struct StatisticalAnalysisPage : StatisticalAnalysisPageT<StatisticalAnalysisPage> {
    StatisticalAnalysisPage() = default;

    void OnNavigatedTo(const Microsoft::UI::Xaml::Navigation::NavigationEventArgs& args);
    void OnNavigatedFrom(const Microsoft::UI::Xaml::Navigation::NavigationEventArgs& args);
    void Attach(const x17::views::ShellServices& services);
    void FreezeReplicationButton_Click(const IInspectable&, const Microsoft::UI::Xaml::RoutedEventArgs&);
    void RunReplicationButton_Click(const IInspectable&, const Microsoft::UI::Xaml::RoutedEventArgs&);
    void ExportReplicationPlanButton_Click(const IInspectable&, const Microsoft::UI::Xaml::RoutedEventArgs&);
    void ExportReplicationReportButton_Click(const IInspectable&, const Microsoft::UI::Xaml::RoutedEventArgs&);
    winrt::fire_and_forget BrowseReplicationButton_Click(const IInspectable&, const Microsoft::UI::Xaml::RoutedEventArgs&);
    void RunResearchButton_Click(const IInspectable&, const Microsoft::UI::Xaml::RoutedEventArgs&);
    void CancelResearchButton_Click(const IInspectable&, const Microsoft::UI::Xaml::RoutedEventArgs&);
    void ExportResearchButton_Click(const IInspectable&, const Microsoft::UI::Xaml::RoutedEventArgs&);
    void ObservedOnOffButton_Click(const IInspectable&, const Microsoft::UI::Xaml::RoutedEventArgs&);
    void RunGlobalFitButton_Click(const IInspectable&, const Microsoft::UI::Xaml::RoutedEventArgs&);
    void CancelGlobalFitButton_Click(const IInspectable&, const Microsoft::UI::Xaml::RoutedEventArgs&);
    void ExportGlobalFitButton_Click(const IInspectable&, const Microsoft::UI::Xaml::RoutedEventArgs&);
    winrt::fire_and_forget BrowseGlobalFitButton_Click(const IInspectable&, const Microsoft::UI::Xaml::RoutedEventArgs&);
    void EvaluateButton_Click(
        const IInspectable& sender, const Microsoft::UI::Xaml::RoutedEventArgs& args);
    void RunPseudoExperimentsButton_Click(
        const IInspectable& sender, const Microsoft::UI::Xaml::RoutedEventArgs& args);
    void CancelPseudoExperimentsButton_Click(
        const IInspectable& sender, const Microsoft::UI::Xaml::RoutedEventArgs& args);
    void EvaluateInferenceButton_Click(
        const IInspectable& sender, const Microsoft::UI::Xaml::RoutedEventArgs& args);
    void PeakCountsBox_TextChanged(const IInspectable&, const Microsoft::UI::Xaml::Controls::TextChangedEventArgs&);
    void GeneratePeakDataButton_Click(const IInspectable&, const Microsoft::UI::Xaml::RoutedEventArgs&);
    void FitPeakButton_Click(const IInspectable&, const Microsoft::UI::Xaml::RoutedEventArgs&);
    void ScanLikelihoodButton_Click(const IInspectable&, const Microsoft::UI::Xaml::RoutedEventArgs&);
    void RunPeakToysButton_Click(const IInspectable&, const Microsoft::UI::Xaml::RoutedEventArgs&);
    void RunLookElsewhereButton_Click(const IInspectable&, const Microsoft::UI::Xaml::RoutedEventArgs&);
    void CancelPeakJobButton_Click(const IInspectable&, const Microsoft::UI::Xaml::RoutedEventArgs&);
    void PeakJobCanvas_SizeChanged(const IInspectable&, const Microsoft::UI::Xaml::SizeChangedEventArgs&);
    void PeakJobCanvas_PointerMoved(const IInspectable&, const Microsoft::UI::Xaml::Input::PointerRoutedEventArgs& args);
    void ExportPeakJobCsvButton_Click(const IInspectable&, const Microsoft::UI::Xaml::RoutedEventArgs&);
    void ExportPeakJobSvgButton_Click(const IInspectable&, const Microsoft::UI::Xaml::RoutedEventArgs&);

private:
    void RefreshReplication();
    void ReplicationError(const std::string& message);
    winrt::fire_and_forget ExportReplicationAsync(bool result);
    void RefreshJobs();
    [[nodiscard]] bool RefreshResearch();
    [[nodiscard]] bool RefreshGlobalFit();
    winrt::fire_and_forget ExportReportAsync(bool joint);
    [[nodiscard]] bool RefreshPseudoExperiments();
    [[nodiscard]] bool RefreshPeakSearchJob();
    [[nodiscard]] x17::controllers::PeakSearchInput PeakInput();
    [[nodiscard]] std::optional<std::vector<std::uint64_t>> ParsedCounts(
        const Microsoft::UI::Xaml::Controls::InfoBar& errorBar);
    [[nodiscard]] std::string CountsProvenance();
    void StartedPeakJob(const std::expected<void, x17::services::JobError>& started, std::string description);
    void DisplayPeakJobResult(const x17::controllers::PeakSearchJobResult& result);
    void ShowPeakChart(std::expected<x17::visualization::Chart, x17::visualization::ChartError> chart, std::string fileStem);
    void ClearPeakChart(const hstring& hint);
    void RenderPeakChart();
    winrt::fire_and_forget ExportPeakChartAsync(bool svg);

    x17::views::ShellServices m_services;
    bool m_replicationExporting{};
    Microsoft::UI::Dispatching::DispatcherQueueTimer m_progressTimer{nullptr};
    std::shared_ptr<const x17::statistics::PoissonPseudoExperimentResult> m_displayedResult;
    std::shared_ptr<const x17::controllers::PeakSearchJobResult> m_displayedPeakResult;
    std::shared_ptr<const x17::controllers::ResearchWorkflowResult> m_displayedResearch;
    bool m_researchOutcomeLogged{true};
    std::shared_ptr<const x17::controllers::GlobalFitWorkflowResult> m_displayedGlobalFit;
    bool m_globalFitOutcomeLogged{true};
    std::optional<x17::visualization::Chart> m_peakChart;
    std::optional<x17::visualization::ChartViewport> m_peakViewport;
    std::optional<x17::views::RenderedChart> m_peakRendered;
    std::string m_peakChartFileStem;
    std::string m_peakJobDescription;
    std::string m_peakJobCounts;
    bool m_peakJobOutcomeLogged{true};
    std::string m_generatedCounts;
    std::string m_generatedCountsLabel;
};

} // namespace winrt::X17ForceLab::implementation

namespace winrt::X17ForceLab::factory_implementation {

struct StatisticalAnalysisPage : StatisticalAnalysisPageT<StatisticalAnalysisPage, implementation::StatisticalAnalysisPage> {};

} // namespace winrt::X17ForceLab::factory_implementation

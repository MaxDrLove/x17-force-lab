#pragma once

#include "statistics/StatisticalEngine.h"
#include "statistics/Systematics.h"
#include "statistics/MassResearch.h"
#include "statistics/EvidenceResearch.h"
#include "statistics/GlobalFit.h"
#include "statistics/ReplicationTest.h"
#include "diagnostics/ValidationSuite.h"
#include "services/BackgroundJob.h"
#include "visualization/Chart.h"

#include <cstdint>
#include <expected>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace x17::controllers {

struct PoissonAnalysisInput {
    double observedCount{};
    double backgroundMean{};
    double signalMean{};
};

struct PoissonAnalysisResult {
    std::uint64_t observedCount{};
    double backgroundMean{};
    double signalMean{};
    double nullLogLikelihood{};
    double alternativeLogLikelihood{};
    double twiceLogLikelihoodRatio{};
    double localUpperTailPValue{};
};

struct PoissonPseudoExperimentInput {
    double backgroundMean{};
    double signalMean{};
    double nominalSignificance{};
    double experimentCount{};
    double randomSeed{};
};

struct PoissonInferenceInput {
    double observedCount{};
    double backgroundMean{};
    double testedSignal{};
    double backgroundStandardDeviation{};
    double intervalProbability{0.95};
    double exposure{1.0};
    double priorShape{1.0};
    double priorRate{1.0};
};

struct PoissonInferenceResult {
    statistics::ProfileLikelihoodResult profile;
    statistics::ProbabilityInterval confidenceInterval;
    statistics::GammaPosteriorResult posterior;
};

using PseudoExperimentSnapshot = services::JobSnapshot<
    statistics::PoissonPseudoExperimentResult, statistics::StatisticsError>;

/// UI-facing binned peak-search model with uniform bins; every value is a user assumption.
struct PeakSearchInput {
    double minimumMass{};              ///< MeV/c^2
    double maximumMass{};              ///< MeV/c^2
    double binCount{};                 ///< integer, 1 to 1,000
    double peakMass{};                 ///< MeV/c^2
    double peakResolution{};           ///< MeV/c^2
    double openingAngleDegrees{};
    double expectedSignal{};           ///< events at mu = 1
    double expectedBackground{};       ///< events inside the bin range
    double backgroundSlope{};          ///< per MeV/c^2
    statistics::NuisanceValues uncertaintyPercent{}; ///< 1-sigma relative uncertainties, 0 to 100 %
};

struct PeakSearchScanInput {
    double maximumSignalStrength{};
    double pointCount{};
    double quadratureOrder{};
};

struct PeakSearchToyInput {
    double toyCount{};
    double randomSeed{};
};

struct LookElsewhereInput {
    double minimumMass{};
    double maximumMass{};
    double massPoints{};
    double toyCount{};
    double randomSeed{};
};

using PeakSearchJobResult = std::variant<statistics::LikelihoodScan,
    statistics::TestStatisticDistribution, statistics::LookElsewhereResult>;
using PeakSearchJobSnapshot = services::JobSnapshot<PeakSearchJobResult, statistics::SystematicsError>;

struct ResearchInput {
    double minimumMass{15.0};
    double maximumMass{19.0};
    double tolerance{0.0001};
    double maximumDepth{64.0};
    double systematicCorrelation{0.0};
    double minimumElectronCoupling{1e-5};
    double maximumElectronCoupling{1e-2};
    double couplingPoints{121};
};

struct ResearchWorkflowResult {
    statistics::MassResearchResult research;
    std::vector<diagnostics::ValidationResult> validations;
    std::string report;
    statistics::EvidenceExploration exploration;
};

using ResearchSnapshot = services::JobSnapshot<ResearchWorkflowResult, statistics::ResearchError>;

struct GlobalFitInput {
    std::filesystem::path path;
    double minimumMass{15.0};
    double maximumMass{19.0};
    double massPoints{9};
    double toyCount{100};
    double seed{17};
};

struct GlobalFitWorkflowResult {
    statistics::GlobalFitResult analysis;
    std::string report;
};

using GlobalFitSnapshot = services::JobSnapshot<GlobalFitWorkflowResult, statistics::GlobalFitError>;

struct ReplicationWorkflow {
    statistics::ReplicationPlan plan;
    std::string frozenAtUtc;
    std::string protocolJson;
    bool protocolExported{};
    std::optional<statistics::ReplicationResult> result;
    std::optional<statistics::ReplicationError> error;
    std::string report;
};

/// Validates the UI-facing fixed-background counting inputs before calling the pure engine.
class StatisticalController {
public:
    [[nodiscard]] std::expected<void, statistics::ReplicationError> freezeReplication(
        const std::filesystem::path& protocolPath, bool observationsUnseen);
    [[nodiscard]] std::expected<void, statistics::ReplicationError> markReplicationProtocolExported();
    [[nodiscard]] std::expected<void, statistics::ReplicationError> evaluateReplication(
        const std::filesystem::path& observationsPath);
    [[nodiscard]] const std::optional<ReplicationWorkflow>& replication() const noexcept { return replication_; }

    [[nodiscard]] static std::expected<std::string, statistics::StatisticsError> observedOnOffReport(
        double onCount, double offCount, double transfer, double upperMarginPercent);
    [[nodiscard]] static std::expected<GlobalFitWorkflowResult, statistics::GlobalFitError> runGlobalFit(
        const GlobalFitInput& input, std::stop_token stop = {}, const statistics::SystematicsProgress& progress = {});
    [[nodiscard]] std::expected<void, services::JobError> startGlobalFit(const GlobalFitInput& input);
    void cancelGlobalFit() { globalFitJob_.cancel(); }
    [[nodiscard]] GlobalFitSnapshot globalFitSnapshot() const { return globalFitJob_.snapshot(); }

    [[nodiscard]] static std::expected<ResearchWorkflowResult, statistics::ResearchError> runResearch(
        const ResearchInput& input, std::stop_token stop = {}, const statistics::StatisticsProgress& progress = {});
    [[nodiscard]] std::expected<void, services::JobError> startResearch(const ResearchInput& input);
    void cancelResearch() { researchJob_.cancel(); }
    [[nodiscard]] ResearchSnapshot researchSnapshot() const { return researchJob_.snapshot(); }

    [[nodiscard]] std::expected<PoissonAnalysisResult, statistics::StatisticsError> analyzePoisson(
        const PoissonAnalysisInput& input) const;

    [[nodiscard]] std::expected<statistics::PoissonPseudoExperimentResult, statistics::StatisticsError>
        estimatePoissonPower(const PoissonPseudoExperimentInput& input,
            std::stop_token stop = {}, const statistics::StatisticsProgress& progress = {}) const;

    [[nodiscard]] std::expected<PoissonInferenceResult, statistics::StatisticsError> inferPoisson(
        const PoissonInferenceInput& input) const;

    [[nodiscard]] std::expected<void, services::JobError> startPoissonPower(
        const PoissonPseudoExperimentInput& input);
    void cancelPoissonPower() { pseudoExperiments_.cancel(); }
    [[nodiscard]] PseudoExperimentSnapshot pseudoExperimentSnapshot() const {
        return pseudoExperiments_.snapshot();
    }

    [[nodiscard]] static std::expected<statistics::PeakSearchModel, statistics::SystematicsError> peakSearchModel(
        const PeakSearchInput& input);
    /// Parses non-negative integer counts separated by commas, semicolons or white space.
    [[nodiscard]] static std::expected<std::vector<std::uint64_t>, statistics::SystematicsError> parseCounts(
        std::string_view text);
    [[nodiscard]] static std::string formatCounts(std::span<const std::uint64_t> counts);
    /// SIMULATION pseudo-data drawn from the model at the given signal strength and nominal nuisances.
    [[nodiscard]] static std::expected<std::vector<std::uint64_t>, statistics::SystematicsError> generatePeakSearchData(
        const PeakSearchInput& input, double signalStrength, double randomSeed);
    [[nodiscard]] static std::expected<statistics::SignalStrengthResult, statistics::SystematicsError> analyzePeakSearch(
        const PeakSearchInput& input, std::span<const std::uint64_t> observed);
    [[nodiscard]] static std::expected<statistics::LikelihoodScan, statistics::SystematicsError> scanPeakSearch(
        const PeakSearchInput& input, std::span<const std::uint64_t> observed, const PeakSearchScanInput& scan,
        std::stop_token stop = {}, const statistics::SystematicsProgress& progress = {});
    [[nodiscard]] static std::expected<statistics::TestStatisticDistribution, statistics::SystematicsError>
        peakSearchPseudoExperiments(const PeakSearchInput& input, std::span<const std::uint64_t> observed,
            const PeakSearchToyInput& toys, std::stop_token stop = {},
            const statistics::SystematicsProgress& progress = {});
    [[nodiscard]] static std::expected<statistics::LookElsewhereResult, statistics::SystematicsError>
        peakSearchLookElsewhere(const PeakSearchInput& input, std::span<const std::uint64_t> observed,
            const LookElsewhereInput& scan, std::stop_token stop = {},
            const statistics::SystematicsProgress& progress = {});

    [[nodiscard]] std::expected<void, services::JobError> startPeakSearchScan(
        const PeakSearchInput& input, std::vector<std::uint64_t> observed, const PeakSearchScanInput& scan);
    [[nodiscard]] std::expected<void, services::JobError> startPeakSearchPseudoExperiments(
        const PeakSearchInput& input, std::vector<std::uint64_t> observed, const PeakSearchToyInput& toys);
    [[nodiscard]] std::expected<void, services::JobError> startPeakSearchLookElsewhere(
        const PeakSearchInput& input, std::vector<std::uint64_t> observed, const LookElsewhereInput& scan);
    void cancelPeakSearchJob() { peakSearchJob_.cancel(); }
    [[nodiscard]] PeakSearchJobSnapshot peakSearchSnapshot() const { return peakSearchJob_.snapshot(); }

    /// -2 Delta ln L against mu for the profiled, fixed (statistical-only) and marginalised nuisances.
    [[nodiscard]] static std::expected<visualization::Chart, visualization::ChartError> likelihoodScanChart(
        const statistics::LikelihoodScan& scan);
    /// Histogram of the background-only q0 values; the observed q0 is in the chart description.
    [[nodiscard]] static std::expected<visualization::Chart, visualization::ChartError> testStatisticChart(
        const statistics::TestStatisticDistribution& distribution);
    /// Local asymptotic p-value against the hypothesised peak mass (logarithmic axis).
    [[nodiscard]] static std::expected<visualization::Chart, visualization::ChartError> lookElsewhereChart(
        const statistics::LookElsewhereResult& result);
    [[nodiscard]] static std::expected<visualization::Chart, visualization::ChartError> researchMassChart(
        const statistics::MassResearchResult& result);
    [[nodiscard]] static std::expected<visualization::Chart, visualization::ChartError> researchConvergenceChart(
        const statistics::MassResearchResult& result);
    [[nodiscard]] static std::expected<visualization::Chart, visualization::ChartError> jointScanChart(
        const statistics::GlobalFitResult& result);
    [[nodiscard]] static std::expected<visualization::Chart, visualization::ChartError> jointSpectrumChart(
        const statistics::GlobalFitResult& result, std::size_t datasetIndex);
    [[nodiscard]] static std::expected<visualization::Chart, visualization::ChartError> replicationChart(
        const statistics::ReplicationPlan& plan, const statistics::ReplicationResult& result);

private:
    std::optional<ReplicationWorkflow> replication_;
    services::BackgroundJob<statistics::PoissonPseudoExperimentResult,
        statistics::StatisticsError> pseudoExperiments_;
    services::BackgroundJob<PeakSearchJobResult, statistics::SystematicsError> peakSearchJob_;
    services::BackgroundJob<ResearchWorkflowResult, statistics::ResearchError> researchJob_;
    services::BackgroundJob<GlobalFitWorkflowResult, statistics::GlobalFitError> globalFitJob_;
};

} // namespace x17::controllers

#pragma once

#include "core/Provenance.h"
#include "statistics/Systematics.h"

#include <filesystem>
#include <map>
#include <string>
#include <string_view>

namespace x17::statistics {

struct GlobalFitError {
    std::string message;
};

[[nodiscard]] inline const std::string& describe(const GlobalFitError& error) { return error.message; }

struct ModelInputSource {
    std::string source;
    std::string version;
    core::Provenance provenance{core::Provenance::UserInput};
};

struct TruthSignalTemplate {
    double mass{};
    std::vector<double> expectedCounts;
};

struct ResponseFoldedModel {
    ModelInputSource responseSource;
    ModelInputSource backgroundSource;
    ModelInputSource signalSource;
    std::string calibrationBasis;
    std::vector<std::string> calibrationSampleIds;
    bool calibrationDisjointFromObserved{};
    std::vector<double> trueBinEdges;
    std::vector<std::vector<double>> probabilities; // [reconstructed bin][true bin], includes inefficiency.
    std::vector<double> trueBackground;
    std::vector<TruthSignalTemplate> signals;
};

struct BinnedExperiment {
    std::string id;
    std::string sampleId;
    std::string source;
    std::string version;
    core::Provenance provenance{core::Provenance::UserInput};
    std::string modelBasis;
    std::map<std::string, std::string> metadata;
    PeakSearchModel model;
    std::vector<std::uint64_t> counts;
    std::optional<ResponseFoldedModel> responseModel;
};

struct GlobalFitData {
    std::string independenceBasis;
    bool disjointSamples{};
    bool independentSystematics{};
    std::vector<BinnedExperiment> datasets;
};

struct GlobalFitOptions {
    double minimumMass{15.0};
    double maximumMass{19.0};
    std::size_t massPoints{9};
    std::size_t toyCount{100};
    std::uint64_t seed{17};
};

struct GlobalFitPoint {
    double mass{};
    double statistic{};
    std::vector<ConstrainedFit> fits;
};

struct GlobalFitPrediction {
    ExpectedCounts nominal;
    std::vector<double> fittedBackground;
    std::vector<double> fittedTotal;
};

struct GlobalFitResult {
    GlobalFitData data;
    GlobalFitOptions options;
    std::vector<ConstrainedFit> backgroundFits;
    std::vector<GlobalFitPoint> scan;
    std::size_t bestIndex{};
    std::vector<double> nullMaxima;
    std::size_t exceeding{};
    double globalPValue{};
    std::optional<double> zeroExceedanceUpper95;
    std::vector<GlobalFitPrediction> predictions;
};

class GlobalFitEngine {
public:
    static constexpr std::size_t MaximumFileBytes = 2 * 1024 * 1024;
    static constexpr std::size_t MaximumDatasets = 8;
    static constexpr std::size_t MaximumBins = 2000;
    static constexpr std::size_t MaximumFitEvaluations = 200'000;
    static constexpr std::size_t MaximumResponseCells = 200'000;

    [[nodiscard]] static std::expected<GlobalFitData, GlobalFitError> parseJson(std::string_view text);
    [[nodiscard]] static std::expected<GlobalFitData, GlobalFitError> load(const std::filesystem::path& path);
    [[nodiscard]] static std::expected<GlobalFitResult, GlobalFitError> run(
        const GlobalFitData& data, const GlobalFitOptions& options,
        std::stop_token stop = {}, const SystematicsProgress& progress = {});
    [[nodiscard]] static std::string report(const GlobalFitResult& result);
};

} // namespace x17::statistics

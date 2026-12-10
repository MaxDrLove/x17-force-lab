#pragma once

#include <expected>
#include <functional>
#include <span>
#include <stop_token>
#include <string>
#include <string_view>
#include <vector>

namespace x17::optimization {

enum class ParameterAxis {
    MassMeV,
    WidthMeV,
    ElectronCoupling,
    ProtonCoupling,
    NeutronCoupling,
    ProtonNeutronCouplingRatio,
    BranchingRatioToElectrons,
};

enum class RegionClassification {
    Allowed,
    Disfavored,
    Excluded,
    NotEvaluated,
};

enum class ParameterSpaceError {
    NoAxes,
    TooManyAxes,
    UnknownAxis,
    DuplicateAxis,
    InvalidRange,
    InvalidParameterRange,
    InvalidSampleCount,
    TooManyPoints,
    UnknownClassification,
    MissingEvidence,
    Cancelled,
};

[[nodiscard]] constexpr const char* describe(ParameterSpaceError error) noexcept {
    switch (error) {
    case ParameterSpaceError::NoAxes: return "Select at least one parameter axis.";
    case ParameterSpaceError::TooManyAxes: return "A scan can contain at most seven parameter axes.";
    case ParameterSpaceError::UnknownAxis: return "The selected parameter axis is unknown.";
    case ParameterSpaceError::DuplicateAxis: return "Each parameter axis can appear only once in a scan.";
    case ParameterSpaceError::InvalidRange: return "Axis bounds must be finite and the minimum must be less than the maximum.";
    case ParameterSpaceError::InvalidParameterRange: return "Axis bounds fall outside the physical domain of the selected parameter.";
    case ParameterSpaceError::InvalidSampleCount: return "Each axis must contain between 2 and 10000 sample points.";
    case ParameterSpaceError::TooManyPoints: return "The scan exceeds the 100000-point limit.";
    case ParameterSpaceError::UnknownClassification: return "A region assessment contains an unknown classification.";
    case ParameterSpaceError::MissingEvidence: return "Classified regions require a source or evidence label.";
    case ParameterSpaceError::Cancelled: return "The parameter scan was cancelled.";
    }
    return "Unknown parameter-space error.";
}

struct ScanAxis {
    ParameterAxis parameter{ParameterAxis::MassMeV};
    double minimum{};
    double maximum{1.0};
    std::size_t sampleCount{2};
};

struct RegionAssessment {
    RegionClassification classification{RegionClassification::NotEvaluated};
    std::string evidence;
};

struct ScanPoint {
    std::vector<double> values;
    RegionClassification classification{RegionClassification::NotEvaluated};
    std::string evidence;
};

struct ScanResult {
    std::vector<ScanAxis> axes;
    std::vector<ScanPoint> points;
};

using RegionEvaluator = std::function<RegionAssessment(std::span<const double>)>;
using ScanProgress = std::function<void(std::size_t completed, std::size_t total)>;

class ParameterSpaceExplorer {
public:
    static constexpr std::size_t MaximumDimensions = 7;
    static constexpr std::size_t MaximumPoints = 100'000;
    static constexpr std::size_t MaximumSamplesPerAxis = 10'000;

    [[nodiscard]] static std::expected<ScanResult, ParameterSpaceError> scan(
        std::span<const ScanAxis> axes,
        const RegionEvaluator& evaluator = {},
        std::stop_token stop = {},
        const ScanProgress& progress = {});
};

[[nodiscard]] const char* describe(RegionClassification classification) noexcept;
[[nodiscard]] const char* parameterAxisName(ParameterAxis axis) noexcept;
[[nodiscard]] const char* parameterAxisUnit(ParameterAxis axis) noexcept;

} // namespace x17::optimization

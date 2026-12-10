#pragma once

#include "statistics/OnOffPower.h"

#include <cstdint>
#include <cstddef>
#include <expected>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace x17::optimization {

enum class SensitivityObjective {
    Discovery,
    Exclusion,
};

struct ExperimentCandidate {
    std::string isotope;
    std::string transition;
    double beamEnergyMeV{};
    double detectorResolutionMeV{};
    double angularAcceptance{};
    std::uint64_t eventCount{};
    double expectedH0YieldPerEvent{};
    double expectedH1YieldPerEvent{};
    std::string predictionBasis;

    friend bool operator==(const ExperimentCandidate&, const ExperimentCandidate&) = default;
};

struct ExperimentDesignConstraints {
    std::optional<double> maximumBeamEnergyMeV;
    std::optional<double> maximumDetectorResolutionMeV;
    std::optional<double> minimumAngularAcceptance;
    std::optional<std::uint64_t> maximumEventCount;
};

struct RankedExperiment {
    ExperimentCandidate candidate;
    double expectedEventsH0{};
    double expectedEventsH1{};
    double klH1GivenH0{};
    double klH0GivenH1{};
    double expectedLogLikelihoodRatioUnderH1{};
    double expectedLogLikelihoodRatioUnderH0{};
    double expectedDiscoverySensitivity{};
    double expectedExclusionSensitivity{};
    double objectiveScore{};
};

struct ExperimentDesignResult {
    std::vector<RankedExperiment> rankings;
    std::size_t constraintRejectedCount{};
    SensitivityObjective objective{SensitivityObjective::Discovery};
};

struct DiscoveryStudyOptions {
    double falsePositiveThreshold{0.001};
    double targetPower{0.9};
    double relativeBackgroundStress{0.1}; // assumed scenario, not a measured uncertainty
    double targetControlRelativePrecision{0.1};
    std::optional<double> controlRegionBackgroundYieldPerEvent;
    std::optional<double> signalToControlBackgroundTransfer;
    double relativeTransferUpperMargin{}; // hard upper bound above nominal, not a standard deviation
};

struct DiscoveryExposure {
    std::uint64_t eventCount{};
    double expectedBackground{};
    double expectedSignal{};
    statistics::PoissonDiscoveryPower nominal;
    double falsePositiveRateAtHighBackground{};
    double powerAtLowBackground{};
    std::optional<double> expectedControlEvents;
    std::optional<double> controlStatisticalRelativePrecision;
    std::optional<statistics::OnOffPower> onOff;
};

struct DiscoveryStudy {
    ExperimentCandidate candidate;
    DiscoveryStudyOptions options;
    std::uint64_t eventLimit{};
    std::optional<double> requiredIncidentEventsForControl;
    std::optional<double> controlToSignalBackgroundRatio;
    std::vector<DiscoveryExposure> exposures;
};

enum class ExperimentDesignerError {
    NoCandidates,
    NoCandidateSelected,
    TooManyCandidates,
    EmptyIsotope,
    EmptyTransition,
    EmptyPredictionBasis,
    NonFiniteInput,
    NonPositiveBeamEnergy,
    NonPositiveResolution,
    InvalidAcceptance,
    InvalidEventCount,
    InvalidPrediction,
    InvalidPredictedMean,
    InvalidConstraint,
    NoCandidatesSatisfyConstraints,
    UnknownObjective,
    InvalidDiscoverySettings,
    DiscoveryNeedsExcess,
    InvalidControlRegion,
    InvalidTransferBound,
    PowerCalculationFailed,
};

[[nodiscard]] constexpr std::string_view describe(ExperimentDesignerError error) noexcept {
    switch (error) {
    case ExperimentDesignerError::NoCandidates: return "Add at least one experiment candidate.";
    case ExperimentDesignerError::NoCandidateSelected: return "Select a candidate first.";
    case ExperimentDesignerError::TooManyCandidates: return "At most 1000 experiment candidates can be ranked.";
    case ExperimentDesignerError::EmptyIsotope: return "Each candidate needs an isotope label.";
    case ExperimentDesignerError::EmptyTransition: return "Each candidate needs a transition label.";
    case ExperimentDesignerError::EmptyPredictionBasis:
        return "Each candidate needs a prediction source or assumptions note.";
    case ExperimentDesignerError::NonFiniteInput: return "Candidate values and constraints must be finite.";
    case ExperimentDesignerError::NonPositiveBeamEnergy: return "Beam energy must be strictly positive.";
    case ExperimentDesignerError::NonPositiveResolution: return "Detector resolution must be strictly positive.";
    case ExperimentDesignerError::InvalidAcceptance: return "Angular acceptance must be in (0, 1].";
    case ExperimentDesignerError::InvalidEventCount: return "Event count must be an integer from 1 to 1,000,000,000.";
    case ExperimentDesignerError::InvalidPrediction:
        return "H0 and H1 predicted yields per event must be positive and no greater than 1e12.";
    case ExperimentDesignerError::InvalidPredictedMean:
        return "The accepted predicted event means must remain finite and strictly positive.";
    case ExperimentDesignerError::InvalidConstraint: return "A design constraint is outside its valid range.";
    case ExperimentDesignerError::NoCandidatesSatisfyConstraints:
        return "No candidate satisfies the configured experiment constraints.";
    case ExperimentDesignerError::UnknownObjective: return "The selected sensitivity objective is unknown.";
    case ExperimentDesignerError::InvalidDiscoverySettings:
        return "Use finite probabilities strictly between 0 and 1 for alpha, target power and control precision, and background stress from 0 to 100 percent.";
    case ExperimentDesignerError::DiscoveryNeedsExcess:
        return "An excess-discovery study requires an H1 predicted yield greater than H0.";
    case ExperimentDesignerError::InvalidControlRegion:
        return "Supply both control yield (0 to 1e12, excluding zero) and a positive signal/control transfer. Their derived rates and exposure must be representable.";
    case ExperimentDesignerError::InvalidTransferBound:
        return "The transfer upper margin must be finite and non-negative, and requires a control region when nonzero.";
    case ExperimentDesignerError::PowerCalculationFailed:
        return "Exact Poisson power could not be evaluated for these predicted counts; no partial study is published.";
    }
    return "Unknown experiment-design error.";
}

class ExperimentDesigner {
public:
    static constexpr std::size_t MaximumCandidates = 1000;
    static constexpr std::uint64_t MaximumEventCount = 1'000'000'000;

    [[nodiscard]] static std::expected<ExperimentDesignResult, ExperimentDesignerError> rank(
        const std::vector<ExperimentCandidate>& candidates,
        const ExperimentDesignConstraints& constraints = {},
        SensitivityObjective objective = SensitivityObjective::Discovery);

    /// At most five doubling exposures from the candidate's event count, subject to design constraints.
    [[nodiscard]] static std::expected<DiscoveryStudy, ExperimentDesignerError> studyDiscovery(
        const ExperimentCandidate& candidate, const DiscoveryStudyOptions& options,
        const ExperimentDesignConstraints& constraints = {});
    [[nodiscard]] static std::string discoveryReport(const DiscoveryStudy& study);
};

} // namespace x17::optimization

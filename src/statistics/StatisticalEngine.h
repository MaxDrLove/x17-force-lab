#pragma once

#include <cstddef>
#include <cstdint>
#include <expected>
#include <functional>
#include <span>
#include <stop_token>

namespace x17::statistics {

enum class StatisticsError {
    EmptyData,
    MismatchedBins,
    InvalidExpectedCount,
    InvalidDegreesOfFreedom,
    InvalidObservedCount,
    NonFiniteInput,
    NumericalFailure,
    BothHypothesesImpossible,
    InvalidSignificanceThreshold,
    InvalidExperimentCount,
    InvalidRandomSeed,
    InvalidIntervalLevel,
    InvalidPrior,
    InvalidBackgroundUncertainty,
    InvalidOnOffTransfer,
    OnOffCountLimit,
    Cancelled,
};

[[nodiscard]] constexpr const char* describe(StatisticsError error) noexcept {
    switch (error) {
    case StatisticsError::EmptyData: return "At least one observed bin is required.";
    case StatisticsError::MismatchedBins: return "Observed and expected bin counts must have equal lengths.";
    case StatisticsError::InvalidExpectedCount: return "Expected counts must be finite and non-negative.";
    case StatisticsError::InvalidDegreesOfFreedom: return "Degrees of freedom must be positive.";
    case StatisticsError::InvalidObservedCount: return "Observed counts must be exact, non-negative integers in range.";
    case StatisticsError::NonFiniteInput: return "Input contains a non-finite value.";
    case StatisticsError::NumericalFailure: return "The statistical calculation did not converge numerically.";
    case StatisticsError::BothHypothesesImpossible: return "Both hypotheses assign zero likelihood to the observed data.";
    case StatisticsError::InvalidSignificanceThreshold: return "The significance threshold must be finite and strictly between zero and one.";
    case StatisticsError::InvalidExperimentCount: return "The pseudo-experiment count must be between 1 and 10,000,000.";
    case StatisticsError::InvalidRandomSeed: return "The random seed must be an exact, non-negative integer.";
    case StatisticsError::InvalidIntervalLevel: return "The interval probability must be finite and strictly between zero and one.";
    case StatisticsError::InvalidPrior: return "Exposure and Gamma prior shape/rate must be finite and strictly positive.";
    case StatisticsError::InvalidBackgroundUncertainty: return "The background standard deviation must be finite and non-negative.";
    case StatisticsError::InvalidOnOffTransfer: return "Supply a positive finite transfer and a finite non-negative upper margin.";
    case StatisticsError::OnOffCountLimit: return "The observed on/off test supports at most 1024 events in the two regions combined.";
    case StatisticsError::Cancelled: return "The calculation was cancelled; no complete result is available.";
    }
    return "Unknown statistics error.";
}

struct LikelihoodRatio {
    double nullLogLikelihood{};
    double alternativeLogLikelihood{};
    double twiceLogLikelihoodRatio{};
};

struct ChiSquareResult {
    double statistic{};
    std::size_t degreesOfFreedom{};
    double pValue{};
};

struct PoissonPseudoExperimentResult {
    std::size_t experimentCount{};
    std::uint64_t randomSeed{};
    std::uint64_t criticalCount{};
    std::uint64_t nullRejections{};
    std::uint64_t alternativeRejections{};
    double nominalSignificance{};
    double empiricalFalsePositiveRate{};
    double empiricalPower{};
    double nullMonteCarloStandardError{};
    double alternativeMonteCarloStandardError{};
    double backgroundMean{};
    double signalMean{};
};

struct ProbabilityInterval {
    double lower{};
    double upper{};
    double probability{};
};

struct PoissonDiscoveryPower {
    std::uint64_t criticalCount{};
    double falsePositiveRate{};
    double power{};
};

struct ProfileLikelihoodResult {
    double bestSignal{};
    double bestBackground{};
    double testedBackground{};
    double statistic{};
};

struct GammaPosteriorResult {
    double shape{};
    double rate{};
    double mean{};
    double standardDeviation{};
    ProbabilityInterval credibleInterval;
};

using StatisticsProgress = std::function<void(std::size_t completed, std::size_t requested)>;

class PoissonLikelihood {
public:
    [[nodiscard]] static std::expected<double, StatisticsError> logLikelihood(
        std::span<const std::uint64_t> observed,
        std::span<const double> expected);

    [[nodiscard]] static std::expected<LikelihoodRatio, StatisticsError> compare(
        std::span<const std::uint64_t> observed,
        std::span<const double> nullExpected,
        std::span<const double> alternativeExpected);

    /// Exact one-sided P(N >= observed | mean) for a prespecified Poisson count.
    [[nodiscard]] static std::expected<double, StatisticsError> upperTailPValue(
        std::uint64_t observed, double mean);

    /// Smallest count threshold with P(N >= k | b) <= alpha, and P(N >= k | b+s).
    /// One prespecified excess test with fixed known means, not a search-global probability.
    [[nodiscard]] static std::expected<PoissonDiscoveryPower, StatisticsError> discoveryPower(
        double backgroundMean, double signalMean, double nominalSignificance);

    [[nodiscard]] static std::expected<ProbabilityInterval, StatisticsError> meanInterval(
        std::uint64_t observed, double confidenceLevel);
};

class PoissonPseudoExperiments {
public:
    static constexpr std::size_t MaximumExperimentCount = 10'000'000;

    /// Estimates the fixed-background rejection rate and power using seeded Poisson samples.
    [[nodiscard]] static std::expected<PoissonPseudoExperimentResult, StatisticsError> estimatePower(
        double backgroundMean,
        double signalMean,
        double nominalSignificance,
        std::size_t experimentCount,
        std::uint64_t randomSeed,
        std::stop_token stop = {},
        const StatisticsProgress& progress = {});
};

class ProfileLikelihood {
public:
    /// Poisson count with a non-negative signal and an optional Gaussian background constraint.
    [[nodiscard]] static std::expected<ProfileLikelihoodResult, StatisticsError> poisson(
        std::uint64_t observed, double testedSignal, double backgroundMean,
        double backgroundStandardDeviation = 0.0);
};

class BayesianPosterior {
public:
    /// Proper Gamma(shape, rate) prior on the total Poisson rate per exposure unit.
    [[nodiscard]] static std::expected<GammaPosteriorResult, StatisticsError> poissonGamma(
        std::uint64_t observed, double exposure, double priorShape, double priorRate,
        double credibleLevel);
};

class ChiSquare {
public:
    [[nodiscard]] static std::expected<double, StatisticsError> survival(
        double statistic, std::size_t degreesOfFreedom);

    /// Pearson goodness-of-fit statistic and asymptotic survival probability.
    [[nodiscard]] static std::expected<ChiSquareResult, StatisticsError> pearson(
        std::span<const std::uint64_t> observed,
        std::span<const double> expected,
        std::size_t fittedParameterCount = 0);
};

} // namespace x17::statistics

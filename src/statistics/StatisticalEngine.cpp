#include "statistics/StatisticalEngine.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <optional>
#include <random>

namespace x17::statistics {

namespace {

constexpr double kConvergenceTolerance = 1e-14;
constexpr int kMaximumIterations = 10000;
constexpr std::uint64_t kLargestExactDoubleInteger = 9'007'199'254'740'991;
constexpr double kLargestExactDoubleIntegerExclusive = 9'007'199'254'740'992.0;

[[nodiscard]] bool validObserved(std::uint64_t observed) noexcept {
    return observed <= kLargestExactDoubleInteger;
}

[[nodiscard]] std::expected<void, StatisticsError> validateInputs(
    std::span<const std::uint64_t> observed,
    std::span<const double> expected) {
    if (observed.empty()) {
        return std::unexpected(StatisticsError::EmptyData);
    }
    if (observed.size() != expected.size()) {
        return std::unexpected(StatisticsError::MismatchedBins);
    }
    for (std::size_t index = 0; index < observed.size(); ++index) {
        if (!validObserved(observed[index])) {
            return std::unexpected(StatisticsError::InvalidObservedCount);
        }
        if (!std::isfinite(expected[index]) || expected[index] < 0.0) {
            return std::unexpected(StatisticsError::InvalidExpectedCount);
        }
    }
    return {};
}

[[nodiscard]] double logPoissonTerm(std::uint64_t observed, double mean) noexcept {
    if (mean == 0.0) {
        return observed == 0 ? 0.0 : -std::numeric_limits<double>::infinity();
    }
    const double count = static_cast<double>(observed);
    return count * std::log(mean) - mean - std::lgamma(count + 1.0);
}

[[nodiscard]] std::optional<double> gammaLowerSeries(double shape, double value) {
    const double logScale = -value + shape * std::log(value) - std::lgamma(shape);
    if (!std::isfinite(logScale)) {
        return std::nullopt;
    }
    double term = 1.0 / shape;
    double sum = term;
    double currentShape = shape;
    for (int iteration = 0; iteration < kMaximumIterations; ++iteration) {
        currentShape += 1.0;
        term *= value / currentShape;
        sum += term;
        if (std::abs(term) <= std::abs(sum) * kConvergenceTolerance) {
            const double probability = sum * std::exp(logScale);
            if (!std::isfinite(probability)) {
                return std::nullopt;
            }
            return std::clamp(probability, 0.0, 1.0);
        }
    }
    return std::nullopt;
}

[[nodiscard]] std::optional<double> gammaUpperFraction(double shape, double value) {
    const double logScale = -value + shape * std::log(value) - std::lgamma(shape);
    if (!std::isfinite(logScale)) {
        return std::nullopt;
    }
    const double tiny = std::numeric_limits<double>::min() / kConvergenceTolerance;
    double b = value + 1.0 - shape;
    double c = 1.0 / tiny;
    double d = 1.0 / std::max(std::abs(b), tiny);
    if (b < 0.0) {
        d = -d;
    }
    double fraction = d;
    for (int iteration = 1; iteration <= kMaximumIterations; ++iteration) {
        const double i = static_cast<double>(iteration);
        const double coefficient = -i * (i - shape);
        b += 2.0;
        d = coefficient * d + b;
        if (std::abs(d) < tiny) {
            d = std::copysign(tiny, d);
        }
        c = b + coefficient / c;
        if (std::abs(c) < tiny) {
            c = std::copysign(tiny, c);
        }
        d = 1.0 / d;
        const double delta = d * c;
        fraction *= delta;
        if (std::abs(delta - 1.0) <= kConvergenceTolerance) {
            const double probability = std::exp(logScale) * fraction;
            if (!std::isfinite(probability)) {
                return std::nullopt;
            }
            return std::clamp(probability, 0.0, 1.0);
        }
    }
    return std::nullopt;
}

[[nodiscard]] std::optional<double> regularizedGammaP(double shape, double value) {
    if (!std::isfinite(shape) || !std::isfinite(value) || shape <= 0.0 || value < 0.0) {
        return std::nullopt;
    }
    if (value == 0.0) {
        return 0.0;
    }
    if (value < shape + 1.0) {
        return gammaLowerSeries(shape, value);
    }
    const auto upper = gammaUpperFraction(shape, value);
    return upper ? std::optional<double>{std::clamp(1.0 - *upper, 0.0, 1.0)}
                 : std::nullopt;
}

[[nodiscard]] std::optional<double> regularizedGammaQ(double shape, double value) {
    if (!std::isfinite(shape) || !std::isfinite(value) || shape <= 0.0 || value < 0.0) {
        return std::nullopt;
    }
    if (value == 0.0) {
        return 1.0;
    }
    if (value < shape + 1.0) {
        const auto lower = gammaLowerSeries(shape, value);
        return lower ? std::optional<double>{std::clamp(1.0 - *lower, 0.0, 1.0)}
                     : std::nullopt;
    }
    return gammaUpperFraction(shape, value);
}

[[nodiscard]] std::expected<double, StatisticsError> gammaUpperTail(
    double shape, double value) {
    const auto upper = regularizedGammaQ(shape, value);
    if (!upper) {
        return std::unexpected(StatisticsError::NumericalFailure);
    }
    return *upper;
}

[[nodiscard]] bool validIntervalLevel(double level) noexcept {
    return std::isfinite(level) && level > 0.0 && level < 1.0;
}

[[nodiscard]] std::expected<double, StatisticsError> gammaQuantile(
    double shape, double probability) {
    const auto below = [shape, probability](double value) -> std::optional<bool> {
        if (probability <= 0.5) {
            const auto p = regularizedGammaP(shape, value);
            return p ? std::optional<bool>{*p < probability} : std::nullopt;
        }
        const auto q = regularizedGammaQ(shape, value);
        return q ? std::optional<bool>{*q > 1.0 - probability} : std::nullopt;
    };
    double low = 0.0;
    double high = std::max(1.0, shape);
    for (;;) {
        const auto isBelow = below(high);
        if (!isBelow || !std::isfinite(high)) {
            return std::unexpected(StatisticsError::NumericalFailure);
        }
        if (!*isBelow) {
            break;
        }
        low = high;
        high *= 2.0;
    }
    for (int iteration = 0; iteration < 512; ++iteration) {
        const double middle = low + (high - low) / 2.0;
        if (middle == low || middle == high ||
            high - low <= 1e-12 * std::max(middle, std::numeric_limits<double>::min())) {
            return middle;
        }
        const auto isBelow = below(middle);
        if (!isBelow) {
            return std::unexpected(StatisticsError::NumericalFailure);
        }
        if (*isBelow) {
            low = middle;
        } else {
            high = middle;
        }
    }
    return std::unexpected(StatisticsError::NumericalFailure);
}

[[nodiscard]] double profiledBackground(
    double count, double signal, double background, double deviation) {
    if (deviation == 0.0) {
        return background;
    }
    const double variance = deviation * deviation;
    const double a = signal + background - variance;
    const double root = std::hypot(a, 2.0 * std::sqrt(count) * deviation);
    const double total = a >= 0.0 ? 0.5 * a + 0.5 * root
        : (count / (0.5 * root - 0.5 * a)) * variance;
    return std::max(0.0, total - signal);
}

[[nodiscard]] std::expected<std::uint64_t, StatisticsError> criticalCountFor(
    double backgroundMean, double nominalSignificance) {
    std::uint64_t low = 0;
    std::uint64_t high = std::max<std::uint64_t>(
        1, static_cast<std::uint64_t>(std::ceil(backgroundMean)));

    while (true) {
        const auto pValue = PoissonLikelihood::upperTailPValue(high, backgroundMean);
        if (!pValue) {
            return std::unexpected(pValue.error());
        }
        if (*pValue <= nominalSignificance) {
            break;
        }
        if (high == kLargestExactDoubleInteger) {
            return std::unexpected(StatisticsError::NumericalFailure);
        }
        high = high > kLargestExactDoubleInteger / 2
            ? kLargestExactDoubleInteger
            : high * 2;
    }

    while (high - low > 1) {
        const std::uint64_t middle = low + (high - low) / 2;
        const auto pValue = PoissonLikelihood::upperTailPValue(middle, backgroundMean);
        if (!pValue) {
            return std::unexpected(pValue.error());
        }
        if (*pValue <= nominalSignificance) {
            high = middle;
        } else {
            low = middle;
        }
    }
    return high;
}

} // namespace

std::expected<double, StatisticsError> PoissonLikelihood::logLikelihood(
    std::span<const std::uint64_t> observed,
    std::span<const double> expected) {
    const auto valid = validateInputs(observed, expected);
    if (!valid) {
        return std::unexpected(valid.error());
    }

    double total = 0.0;
    for (std::size_t index = 0; index < observed.size(); ++index) {
        total += logPoissonTerm(observed[index], expected[index]);
    }
    if (std::isnan(total)) {
        return std::unexpected(StatisticsError::NumericalFailure);
    }
    return total;
}

std::expected<LikelihoodRatio, StatisticsError> PoissonLikelihood::compare(
    std::span<const std::uint64_t> observed,
    std::span<const double> nullExpected,
    std::span<const double> alternativeExpected) {
    const auto nullLogLikelihood = logLikelihood(observed, nullExpected);
    if (!nullLogLikelihood) {
        return std::unexpected(nullLogLikelihood.error());
    }
    const auto alternativeLogLikelihood = logLikelihood(observed, alternativeExpected);
    if (!alternativeLogLikelihood) {
        return std::unexpected(alternativeLogLikelihood.error());
    }
    if (std::isinf(*nullLogLikelihood) && std::isinf(*alternativeLogLikelihood)) {
        return std::unexpected(StatisticsError::BothHypothesesImpossible);
    }

    const double ratio = 2.0 * (*alternativeLogLikelihood - *nullLogLikelihood);
    return LikelihoodRatio{
        .nullLogLikelihood = *nullLogLikelihood,
        .alternativeLogLikelihood = *alternativeLogLikelihood,
        .twiceLogLikelihoodRatio = ratio};
}

std::expected<double, StatisticsError> PoissonLikelihood::upperTailPValue(
    std::uint64_t observed, double mean) {
    if (!validObserved(observed)) {
        return std::unexpected(StatisticsError::InvalidObservedCount);
    }
    if (!std::isfinite(mean) || mean < 0.0) {
        return std::unexpected(StatisticsError::InvalidExpectedCount);
    }
    if (observed == 0) {
        return 1.0;
    }
    if (mean == 0.0) {
        return 0.0;
    }
    const auto probability = regularizedGammaP(static_cast<double>(observed), mean);
    if (!probability) {
        return std::unexpected(StatisticsError::NumericalFailure);
    }
    return std::clamp(*probability, 0.0, 1.0);
}

std::expected<ProbabilityInterval, StatisticsError> PoissonLikelihood::meanInterval(
    std::uint64_t observed, double confidenceLevel) {
    if (!validObserved(observed)) {
        return std::unexpected(StatisticsError::InvalidObservedCount);
    }
    if (!validIntervalLevel(confidenceLevel)) {
        return std::unexpected(StatisticsError::InvalidIntervalLevel);
    }
    const double tail = (1.0 - confidenceLevel) / 2.0;
    const auto lower = observed == 0 ? std::expected<double, StatisticsError>{0.0}
        : gammaQuantile(static_cast<double>(observed), tail);
    if (!lower) {
        return std::unexpected(lower.error());
    }
    const auto upper = gammaQuantile(static_cast<double>(observed) + 1.0, 1.0 - tail);
    if (!upper) {
        return std::unexpected(upper.error());
    }
    return ProbabilityInterval{*lower, *upper, confidenceLevel};
}

std::expected<PoissonDiscoveryPower, StatisticsError> PoissonLikelihood::discoveryPower(
    double backgroundMean, double signalMean, double nominalSignificance) {
    if (!std::isfinite(backgroundMean) || backgroundMean < 0.0 ||
        !std::isfinite(signalMean) || signalMean < 0.0 ||
        !std::isfinite(backgroundMean + signalMean) ||
        backgroundMean + signalMean >= kLargestExactDoubleIntegerExclusive) {
        return std::unexpected(StatisticsError::InvalidExpectedCount);
    }
    if (!validIntervalLevel(nominalSignificance)) {
        return std::unexpected(StatisticsError::InvalidSignificanceThreshold);
    }
    const auto critical = criticalCountFor(backgroundMean, nominalSignificance);
    if (!critical) return std::unexpected(critical.error());
    const auto falsePositiveRate = upperTailPValue(*critical, backgroundMean);
    if (!falsePositiveRate) return std::unexpected(falsePositiveRate.error());
    const auto power = upperTailPValue(*critical, backgroundMean + signalMean);
    if (!power) return std::unexpected(power.error());
    return PoissonDiscoveryPower{*critical, *falsePositiveRate, *power};
}

std::expected<ProfileLikelihoodResult, StatisticsError> ProfileLikelihood::poisson(
    std::uint64_t observed, double testedSignal, double backgroundMean,
    double backgroundStandardDeviation) {
    if (!validObserved(observed)) {
        return std::unexpected(StatisticsError::InvalidObservedCount);
    }
    if (!std::isfinite(testedSignal) || testedSignal < 0.0 ||
        !std::isfinite(backgroundMean) || backgroundMean < 0.0 ||
        !std::isfinite(testedSignal + backgroundMean)) {
        return std::unexpected(StatisticsError::InvalidExpectedCount);
    }
    if (!std::isfinite(backgroundStandardDeviation) || backgroundStandardDeviation < 0.0) {
        return std::unexpected(StatisticsError::InvalidBackgroundUncertainty);
    }
    const double count = static_cast<double>(observed);
    const double bestSignal = std::max(0.0, count - backgroundMean);
    const double bestBackground = profiledBackground(
        count, bestSignal, backgroundMean, backgroundStandardDeviation);
    const double testedBackground = profiledBackground(
        count, testedSignal, backgroundMean, backgroundStandardDeviation);
    if (!std::isfinite(bestBackground) || !std::isfinite(testedBackground) ||
        !std::isfinite(backgroundStandardDeviation * backgroundStandardDeviation)) {
        return std::unexpected(StatisticsError::NumericalFailure);
    }
    const auto logLikelihood = [=](double signal, double background) {
        const double pull = backgroundStandardDeviation > 0.0
            ? (background - backgroundMean) / backgroundStandardDeviation : 0.0;
        return logPoissonTerm(observed, signal + background) - 0.5 * pull * pull;
    };
    const double difference = logLikelihood(bestSignal, bestBackground) -
        logLikelihood(testedSignal, testedBackground);
    if (std::isnan(difference) || difference < -1e-10) {
        return std::unexpected(StatisticsError::NumericalFailure);
    }
    return ProfileLikelihoodResult{
        bestSignal, bestBackground, testedBackground, std::max(0.0, 2.0 * difference)};
}

std::expected<GammaPosteriorResult, StatisticsError> BayesianPosterior::poissonGamma(
    std::uint64_t observed, double exposure, double priorShape, double priorRate,
    double credibleLevel) {
    if (!validObserved(observed)) {
        return std::unexpected(StatisticsError::InvalidObservedCount);
    }
    if (!std::isfinite(exposure) || exposure <= 0.0 || !std::isfinite(priorShape) ||
        priorShape <= 0.0 || !std::isfinite(priorRate) || priorRate <= 0.0) {
        return std::unexpected(StatisticsError::InvalidPrior);
    }
    if (!validIntervalLevel(credibleLevel)) {
        return std::unexpected(StatisticsError::InvalidIntervalLevel);
    }
    const double shape = priorShape + static_cast<double>(observed);
    const double rate = priorRate + exposure;
    const double tail = (1.0 - credibleLevel) / 2.0;
    if (!std::isfinite(shape) || !std::isfinite(rate)) {
        return std::unexpected(StatisticsError::NumericalFailure);
    }
    const auto lower = gammaQuantile(shape, tail);
    const auto upper = gammaQuantile(shape, 1.0 - tail);
    if (!lower || !upper || !std::isfinite(shape / rate) ||
        !std::isfinite(std::sqrt(shape) / rate) || (upper && !std::isfinite(*upper / rate))) {
        return std::unexpected(StatisticsError::NumericalFailure);
    }
    return GammaPosteriorResult{
        shape, rate, shape / rate, std::sqrt(shape) / rate,
        {*lower / rate, *upper / rate, credibleLevel}};
}

std::expected<PoissonPseudoExperimentResult, StatisticsError>
PoissonPseudoExperiments::estimatePower(
    double backgroundMean,
    double signalMean,
    double nominalSignificance,
    std::size_t experimentCount,
    std::uint64_t randomSeed,
    std::stop_token stop,
    const StatisticsProgress& progress) {
    if (!std::isfinite(backgroundMean) || backgroundMean < 0.0 ||
        !std::isfinite(signalMean) || signalMean < 0.0 ||
        !std::isfinite(backgroundMean + signalMean) ||
        backgroundMean >= kLargestExactDoubleIntegerExclusive ||
        backgroundMean + signalMean >= kLargestExactDoubleIntegerExclusive) {
        return std::unexpected(StatisticsError::InvalidExpectedCount);
    }
    if (!std::isfinite(nominalSignificance) ||
        nominalSignificance <= 0.0 || nominalSignificance >= 1.0) {
        return std::unexpected(StatisticsError::InvalidSignificanceThreshold);
    }
    if (experimentCount == 0 || experimentCount > MaximumExperimentCount) {
        return std::unexpected(StatisticsError::InvalidExperimentCount);
    }
    if (progress) {
        progress(0, experimentCount);
    }
    if (stop.stop_requested()) {
        return std::unexpected(StatisticsError::Cancelled);
    }

    const auto criticalCount = criticalCountFor(backgroundMean, nominalSignificance);
    if (!criticalCount) {
        return std::unexpected(criticalCount.error());
    }

    std::mt19937_64 generator(randomSeed);
    std::optional<std::poisson_distribution<std::uint64_t>> nullSampler;
    std::optional<std::poisson_distribution<std::uint64_t>> alternativeSampler;
    if (backgroundMean > 0.0) {
        nullSampler.emplace(backgroundMean);
    }
    if (backgroundMean + signalMean > 0.0) {
        alternativeSampler.emplace(backgroundMean + signalMean);
    }
    std::uint64_t nullRejections = 0;
    std::uint64_t alternativeRejections = 0;
    for (std::size_t experiment = 0; experiment < experimentCount; ++experiment) {
        if (experiment % 256 == 0) {
            if (stop.stop_requested()) {
                return std::unexpected(StatisticsError::Cancelled);
            }
            if (progress) {
                progress(experiment, experimentCount);
            }
        }
        nullRejections += (nullSampler ? (*nullSampler)(generator) : 0) >= *criticalCount;
        alternativeRejections += (alternativeSampler ? (*alternativeSampler)(generator) : 0) >= *criticalCount;
    }
    if (progress) {
        progress(experimentCount, experimentCount);
    }

    const double count = static_cast<double>(experimentCount);
    const double falsePositiveRate = static_cast<double>(nullRejections) / count;
    const double power = static_cast<double>(alternativeRejections) / count;
    return PoissonPseudoExperimentResult{
        .experimentCount = experimentCount,
        .randomSeed = randomSeed,
        .criticalCount = *criticalCount,
        .nullRejections = nullRejections,
        .alternativeRejections = alternativeRejections,
        .nominalSignificance = nominalSignificance,
        .empiricalFalsePositiveRate = falsePositiveRate,
        .empiricalPower = power,
        .nullMonteCarloStandardError =
            std::sqrt(falsePositiveRate * (1.0 - falsePositiveRate) / count),
        .alternativeMonteCarloStandardError =
            std::sqrt(power * (1.0 - power) / count),
        .backgroundMean = backgroundMean,
        .signalMean = signalMean};
}

std::expected<ChiSquareResult, StatisticsError> ChiSquare::pearson(
    std::span<const std::uint64_t> observed,
    std::span<const double> expected,
    std::size_t fittedParameterCount) {
    const auto valid = validateInputs(observed, expected);
    if (!valid) {
        return std::unexpected(valid.error());
    }
    if (fittedParameterCount >= observed.size()) {
        return std::unexpected(StatisticsError::InvalidDegreesOfFreedom);
    }

    double statistic = 0.0;
    for (std::size_t index = 0; index < observed.size(); ++index) {
        if (expected[index] <= 0.0) {
            return std::unexpected(StatisticsError::InvalidExpectedCount);
        }
        const double residual = static_cast<double>(observed[index]) - expected[index];
        statistic += residual * residual / expected[index];
    }
    if (!std::isfinite(statistic)) {
        return std::unexpected(StatisticsError::NumericalFailure);
    }
    const std::size_t degreesOfFreedom = observed.size() - fittedParameterCount;
    const auto pValue = survival(statistic, degreesOfFreedom);
    if (!pValue) {
        return std::unexpected(pValue.error());
    }
    return ChiSquareResult{statistic, degreesOfFreedom, *pValue};
}

std::expected<double, StatisticsError> ChiSquare::survival(double statistic, std::size_t degreesOfFreedom) {
    if (!std::isfinite(statistic) || statistic < 0.0) {
        return std::unexpected(StatisticsError::NonFiniteInput);
    }
    if (degreesOfFreedom == 0) {
        return std::unexpected(StatisticsError::InvalidDegreesOfFreedom);
    }
    return gammaUpperTail(static_cast<double>(degreesOfFreedom) / 2.0, statistic / 2.0);
}

} // namespace x17::statistics

#include "statistics/Systematics.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <numeric>
#include <optional>
#include <stop_token>
#include <vector>

using Catch::Matchers::WithinAbs;
using Catch::Matchers::WithinRel;
namespace stats = x17::statistics;
using stats::Nuisance;
using stats::NuisanceValues;
using stats::PeakSearchModel;
using stats::SystematicsError;

namespace {

constexpr std::size_t at(Nuisance nuisance) { return static_cast<std::size_t>(nuisance); }

// One wide bin holding the whole peak: lambda = mu * s + b, the textbook counting experiment.
PeakSearchModel countingModel(double signal, double background) {
    PeakSearchModel model;
    model.binEdges = {0.0, 100.0};
    model.peakMass = 50.0;
    model.peakResolution = 1.0;
    model.referenceOpeningAngleDegrees = 140.0;
    model.expectedSignal = signal;
    model.expectedBackground = background;
    return model;
}

PeakSearchModel peakModel(double signal, double background, const NuisanceValues& deltas) {
    PeakSearchModel model;
    for (int i = 0; i <= 40; ++i) {
        model.binEdges.push_back(10.0 + 0.5 * i);
    }
    model.peakMass = 17.0;
    model.peakResolution = 0.5;
    model.referenceOpeningAngleDegrees = 140.0;
    model.expectedSignal = signal;
    model.expectedBackground = background;
    model.backgroundSlope = 0.05;
    model.relativeUncertainty = deltas;
    return model;
}

double sum(const std::vector<double>& values) { return std::accumulate(values.begin(), values.end(), 0.0); }

struct Moments {
    double mean;
    double variance;
};

Moments binnedMoments(const PeakSearchModel& model, const std::vector<double>& counts) {
    double weight = 0.0;
    double first = 0.0;
    double second = 0.0;
    for (std::size_t i = 0; i < counts.size(); ++i) {
        const double centre = 0.5 * (model.binEdges[i] + model.binEdges[i + 1]);
        weight += counts[i];
        first += counts[i] * centre;
        second += counts[i] * centre * centre;
    }
    const double mean = first / weight;
    return {mean, second / weight - mean * mean};
}

// q(lambda) = 2 [n ln(n / lambda) + lambda - n] for one Poisson bin.
double countingStatistic(double n, double lambda) {
    return 2.0 * ((n > 0.0 ? n * std::log(n / lambda) : 0.0) + lambda - n);
}

} // namespace

TEST_CASE("Gauss-Hermite rules integrate exp(-x^2) moments exactly", "[statistics][systematics]") {
    for (std::size_t order = 2; order <= 20; ++order) {
        const auto rule = stats::gaussHermite(order);
        REQUIRE(rule.nodes.size() == order);
        REQUIRE(rule.weights.size() == order);
        for (std::size_t k = 0; k < order && k <= 4; ++k) {
            double moment = 0.0;
            for (std::size_t i = 0; i < order; ++i) {
                moment += rule.weights[i] * std::pow(rule.nodes[i], 2.0 * static_cast<double>(k));
            }
            CHECK_THAT(moment, WithinRel(std::tgamma(static_cast<double>(k) + 0.5), 1e-12));
        }
        for (std::size_t i = 0; i < order; ++i) {
            CHECK_THAT(rule.nodes[i], WithinAbs(-rule.nodes[order - 1 - i], 1e-13));
            CHECK(rule.weights[i] > 0.0);
        }
    }
    const auto two = stats::gaussHermite(2);
    CHECK_THAT(std::abs(two.nodes[0]), WithinAbs(1.0 / std::numbers::sqrt2, 1e-14));
}

TEST_CASE("Expected counts follow each systematic response", "[statistics][systematics]") {
    constexpr NuisanceValues deltas{0.01, 0.05, 0.1, 0.1, 0.2};
    const auto model = peakModel(50.0, 400.0, deltas);
    const auto nominal = stats::expectedCounts(model, NuisanceValues{});
    REQUIRE(nominal.has_value());
    const double fraction = 0.5 * (std::erf(13.0 / 0.5 / std::numbers::sqrt2) + std::erf(7.0 / 0.5 / std::numbers::sqrt2));
    CHECK_THAT(nominal->signalFractionInRange, WithinRel(fraction, 1e-14));
    CHECK_THAT(sum(nominal->background), WithinRel(400.0, 1e-13));
    CHECK_THAT(sum(nominal->signal), WithinRel(50.0 * fraction, 1e-12));
    // Exponential background: the first bin is exp(0.05 * 19.5) times the last.
    CHECK_THAT(nominal->background.front() / nominal->background.back(), WithinRel(std::exp(0.05 * 19.5), 1e-12));
    const auto nominalMoments = binnedMoments(model, nominal->signal);
    CHECK_THAT(nominalMoments.mean, WithinAbs(17.0, 1e-8));
    // Sheppard's correction; binning aliasing is of order exp(-2 pi^2 sigma^2 / w^2) = 2.7e-9.
    CHECK_THAT(nominalMoments.variance, WithinRel(0.25 + 0.25 / 12.0, 1e-7));

    NuisanceValues shift{};
    shift[at(Nuisance::EnergyScale)] = 1.0;
    const auto energy = stats::expectedCounts(model, shift);
    REQUIRE(energy.has_value());
    CHECK_THAT(binnedMoments(model, energy->signal).mean, WithinAbs(17.0 * 1.01, 1e-8));

    shift = {};
    shift[at(Nuisance::AngularScale)] = 1.0;
    const auto angular = stats::expectedCounts(model, shift);
    REQUIRE(angular.has_value());
    const double alpha = 140.0 * std::numbers::pi / 180.0;
    CHECK_THAT(binnedMoments(model, angular->signal).mean,
               WithinAbs(17.0 * std::sin(0.5 * alpha * 1.05) / std::sin(0.5 * alpha), 1e-8));

    shift = {};
    shift[at(Nuisance::Resolution)] = 1.0;
    const auto resolution = stats::expectedCounts(model, shift);
    REQUIRE(resolution.has_value());
    CHECK_THAT(binnedMoments(model, resolution->signal).variance, WithinRel(0.55 * 0.55 + 0.25 / 12.0, 1e-7));

    shift = {};
    shift[at(Nuisance::Efficiency)] = 1.0;
    shift[at(Nuisance::BackgroundNormalization)] = -1.0;
    const auto yields = stats::expectedCounts(model, shift);
    REQUIRE(yields.has_value());
    CHECK_THAT(sum(yields->signal), WithinRel(1.1 * sum(nominal->signal), 1e-12));
    CHECK_THAT(sum(yields->background), WithinRel(400.0 / 1.2, 1e-12));
}

TEST_CASE("Fixed templates keep their mass and shape while profiling only supported normalizations", "[statistics][systematics][response]") {
    PeakSearchModel model{.binEdges = {14, 16, 17, 20}, .peakMass = 17,
        .relativeUncertainty = {0, 0, 0, 0.1, 0.2},
        .countTemplate = stats::BinnedCountTemplate{17, {6, 36, 6}, {14, 29, 11}, 0.8}};
    const auto nominal = stats::expectedCounts(model, {});
    const auto shifted = stats::expectedCounts(model, {0, 0, 0, 1, -1});
    REQUIRE(nominal);
    REQUIRE(shifted);
    for (std::size_t i = 0; i < nominal->signal.size(); ++i) {
        CHECK_THAT(shifted->signal[i], WithinAbs(nominal->signal[i] * 1.1, 1e-13));
        CHECK_THAT(shifted->background[i], WithinAbs(nominal->background[i] / 1.2, 1e-13));
    }
    CHECK_FALSE(stats::expectedCounts(model, {0, 0, 0, 1e100, 0}));
    model.peakMass = 18;
    CHECK_FALSE(stats::expectedCounts(model, {}));
    model.peakMass = 17;
    model.relativeUncertainty[at(Nuisance::Resolution)] = 0.1;
    const auto unsupported = stats::expectedCounts(model, {});
    REQUIRE_FALSE(unsupported);
    CHECK(unsupported.error() == SystematicsError::UnsupportedTemplateUncertainty);
}

TEST_CASE("Counting-experiment fit matches the closed-form Poisson results", "[statistics][systematics]") {
    const auto model = countingModel(5.0, 10.0);
    constexpr std::array<std::uint64_t, 1> observed{25};
    const auto result = stats::analyzeSignalStrength(model, observed);
    REQUIRE(result.has_value());
    CHECK_THAT(result->bestFit.signalStrength, WithinAbs(3.0, 1e-7));
    CHECK_FALSE(result->bestFit.signalStrengthAtBoundary);
    CHECK_THAT(result->backgroundOnlyFit.signalStrength, WithinAbs(0.0, 0.0));
    const double q0 = countingStatistic(25.0, 10.0);
    CHECK_THAT(result->discoveryStatistic, WithinRel(q0, 1e-10));
    CHECK_THAT(result->asymptoticLocalSignificance, WithinRel(std::sqrt(q0), 1e-10));
    CHECK_THAT(result->asymptoticLocalPValue, WithinRel(0.5 * std::erfc(std::sqrt(q0 / 2.0)), 1e-9));
    CHECK_THAT(stats::significanceFromPValue(result->asymptoticLocalPValue),
               WithinAbs(result->asymptoticLocalSignificance, 1e-9));
    // Interval ends satisfy q = 1 with lambda = 25 + 5 * delta.
    CHECK_THAT(countingStatistic(25.0, 25.0 + 5.0 * result->total.upper), WithinAbs(1.0, 1e-7));
    CHECK_THAT(countingStatistic(25.0, 25.0 - 5.0 * result->total.lower), WithinAbs(1.0, 1e-7));
    CHECK(result->total.upper > result->total.lower); // Poisson asymmetry
    // Without nuisances the statistical and total intervals coincide and the systematic part is zero.
    CHECK_THAT(result->statistical.lower, WithinAbs(result->total.lower, 1e-9));
    CHECK_THAT(result->statistical.upper, WithinAbs(result->total.upper, 1e-9));
    CHECK(result->systematic.lower < 1e-4);
    CHECK(result->systematic.upper < 1e-4);
    CHECK_FALSE(result->lowerEndAtBoundary);
    // Asimov significance for s = 5, b = 10: sqrt(2 [(s + b) ln(1 + s / b) - s]).
    CHECK_THAT(result->expectedSignificance, WithinRel(std::sqrt(2.0 * (15.0 * std::log(1.5) - 5.0)), 1e-8));
}

TEST_CASE("Signal-strength fit respects the physical boundary", "[statistics][systematics]") {
    const auto model = countingModel(5.0, 10.0);
    constexpr std::array<std::uint64_t, 1> observed{4};
    const auto result = stats::analyzeSignalStrength(model, observed);
    REQUIRE(result.has_value());
    CHECK(result->bestFit.signalStrength == 0.0);
    CHECK(result->bestFit.signalStrengthAtBoundary);
    CHECK(result->discoveryStatistic == 0.0);
    CHECK_THAT(result->asymptoticLocalPValue, WithinAbs(0.5, 1e-15));
    CHECK(result->lowerEndAtBoundary);
    CHECK(result->total.lower == 0.0);
    // Upper end: 2 [l(mu = 0) - l(mu)] = 1 relative to the boundary maximum.
    const double base = countingStatistic(4.0, 10.0);
    CHECK_THAT(countingStatistic(4.0, 10.0 + 5.0 * result->total.upper) - base, WithinAbs(1.0, 1e-7));
}

TEST_CASE("Background normalisation uncertainty separates statistical and systematic parts", "[statistics][systematics]") {
    auto model = countingModel(50.0, 1000.0);
    model.relativeUncertainty[at(Nuisance::BackgroundNormalization)] = 0.02;
    constexpr std::array<std::uint64_t, 1> observed{1100};
    const auto result = stats::analyzeSignalStrength(model, observed);
    REQUIRE(result.has_value());
    CHECK_THAT(result->bestFit.signalStrength, WithinAbs(2.0, 1e-6));
    CHECK_THAT(result->bestFit.nuisances[at(Nuisance::BackgroundNormalization)], WithinAbs(0.0, 1e-6));
    // The statistical interval is the closed-form Poisson one (theta fixed at its best fit, 0).
    CHECK_THAT(countingStatistic(1100.0, 1100.0 + 50.0 * result->statistical.upper), WithinAbs(1.0, 1e-5));
    CHECK_THAT(countingStatistic(1100.0, 1100.0 - 50.0 * result->statistical.lower), WithinAbs(1.0, 1e-5));
    // Gaussian approximation of the systematic part: b ln(1 + delta) / s = 0.396.
    const double approximate = 1000.0 * std::log1p(0.02) / 50.0;
    CHECK_THAT(result->systematic.lower, WithinRel(approximate, 0.05));
    CHECK_THAT(result->systematic.upper, WithinRel(approximate, 0.05));
    CHECK(result->total.upper > result->statistical.upper);
    // Profiling a nuisance can only lower the discovery statistic.
    CHECK(result->discoveryStatistic < countingStatistic(1100.0, 1000.0));
    CHECK(result->expectedSignificance < std::sqrt(2.0 * (1050.0 * std::log(1.05) - 50.0)));
}

TEST_CASE("Constrained multi-bin fit recovers the generating parameters", "[statistics][systematics]") {
    constexpr NuisanceValues deltas{0.01, 0.05, 0.1, 0.05, 0.05};
    const auto model = peakModel(2000.0, 20000.0, deltas);
    const auto expected = stats::expectedCounts(model, NuisanceValues{});
    REQUIRE(expected.has_value());
    std::vector<std::uint64_t> observed;
    for (std::size_t i = 0; i < expected->signal.size(); ++i) {
        observed.push_back(static_cast<std::uint64_t>(std::llround(expected->signal[i] + expected->background[i])));
    }
    const auto fit = stats::fitPeakSearch(model, observed);
    REQUIRE(fit.has_value());
    CHECK_THAT(fit->signalStrength, WithinAbs(1.0, 0.02));
    for (const double theta : fit->nuisances) {
        CHECK(std::abs(theta) < 0.05);
    }
    CHECK(fit->signalStrengthError > 0.0);
    for (const double offset : {-1e-3, 1e-3}) {
        const auto conditional = stats::fitPeakSearch(model, observed, {.fixedSignalStrength = fit->signalStrength + offset});
        REQUIRE(conditional.has_value());
        CHECK(conditional->logLikelihood <= fit->logLikelihood + 1e-9);
    }
    const auto result = stats::analyzeSignalStrength(model, observed);
    REQUIRE(result.has_value());
    const double halfWidth = 0.5 * (result->total.lower + result->total.upper);
    CHECK_THAT(fit->signalStrengthError, WithinRel(halfWidth, 0.1));
    CHECK(result->systematic.upper > 0.0);
    CHECK(result->total.upper >= result->statistical.upper);
}

TEST_CASE("Likelihood scan compares profiled, fixed and marginalised nuisances", "[statistics][systematics]") {
    constexpr NuisanceValues deltas{0.01, 0.05, 0.1, 0.1, 0.05};
    const auto model = peakModel(30.0, 200.0, deltas);
    const auto observed = stats::generatePseudoData(model, 1.0, 2024);
    REQUIRE(observed.has_value());
    std::size_t lastCompleted = 0;
    std::size_t lastRequested = 0;
    const auto scan = stats::scanSignalStrength(model, *observed, 4.0, 41, 4, {},
        [&](std::size_t completed, std::size_t requested) { lastCompleted = completed; lastRequested = requested; });
    REQUIRE(scan.has_value());
    CHECK(scan->quadratureNodes == 1024);
    CHECK(lastCompleted == lastRequested);
    CHECK(lastRequested == 41 + 1024);
    double smallestMarginal = 1e300;
    for (const auto& point : scan->points) {
        CHECK(point.profiled >= 0.0);
        CHECK(point.statisticalOnly >= point.profiled - 1e-7);
        smallestMarginal = std::min(smallestMarginal, point.marginalised);
    }
    CHECK(smallestMarginal == 0.0);
    CHECK(scan->credibleUpperLimit95 > scan->bestSignalStrength);
    CHECK(scan->credibleUpperLimit95 < 4.0);

    // With negligible uncertainties all three curves coincide (up to the grid normalisation).
    const auto tight = peakModel(30.0, 200.0, NuisanceValues{1e-7, 1e-7, 1e-7, 1e-7, 1e-7});
    const auto narrow = stats::scanSignalStrength(tight, *observed, 4.0, 41, 3);
    REQUIRE(narrow.has_value());
    double profileMinimum = 1e300;
    for (const auto& point : narrow->points) {
        profileMinimum = std::min(profileMinimum, point.profiled);
    }
    for (const auto& point : narrow->points) {
        CHECK_THAT(point.statisticalOnly, WithinAbs(point.profiled, 1e-6));
        CHECK_THAT(point.marginalised, WithinAbs(point.profiled - profileMinimum, 1e-5));
    }
}

TEST_CASE("Gauss-Hermite marginalisation matches direct numerical integration", "[statistics][systematics]") {
    auto model = countingModel(5.0, 10.0);
    model.relativeUncertainty[at(Nuisance::BackgroundNormalization)] = 0.3;
    constexpr std::array<std::uint64_t, 1> observed{18};
    const auto scan = stats::scanSignalStrength(model, observed, 6.0, 13, 20);
    REQUIRE(scan.has_value());
    // Composite Simpson rule on theta in [-12, 12] for L(mu) = int Pois(n | mu s + b 1.3^theta) phi(theta).
    const auto logMarginal = [](double mu) {
        constexpr int intervals = 24000;
        constexpr double low = -12.0;
        constexpr double h = 24.0 / intervals;
        double total = 0.0;
        for (int i = 0; i <= intervals; ++i) {
            const double theta = low + h * i;
            const double lambda = 5.0 * mu + 10.0 * std::pow(1.3, theta);
            const double weight = (i == 0 || i == intervals) ? 1.0 : (i % 2 == 1 ? 4.0 : 2.0);
            total += weight * std::exp(18.0 * std::log(lambda) - lambda - std::lgamma(19.0) - 0.5 * theta * theta);
        }
        return std::log(total * h / 3.0 / std::sqrt(2.0 * std::numbers::pi));
    };
    std::vector<double> reference;
    for (const auto& point : scan->points) {
        reference.push_back(logMarginal(point.signalStrength));
    }
    const double largest = *std::ranges::max_element(reference);
    for (std::size_t j = 0; j < reference.size(); ++j) {
        CHECK_THAT(scan->points[j].marginalised, WithinAbs(-2.0 * (reference[j] - largest), 1e-6));
    }
}

TEST_CASE("Credible upper limit reproduces the n = 0 closed form", "[statistics][systematics]") {
    const auto model = countingModel(5.0, 3.0);
    constexpr std::array<std::uint64_t, 1> observed{0};
    const auto scan = stats::scanSignalStrength(model, observed, 4.0, 1000, 2);
    REQUIRE(scan.has_value());
    // Flat prior, n = 0: posterior proportional to exp(-mu s), truncated at mu = 4.
    const double exact = -std::log(1.0 - 0.95 * (1.0 - std::exp(-20.0))) / 5.0;
    CHECK_THAT(scan->credibleUpperLimit95, WithinRel(exact, 1e-4));
    CHECK(scan->quadratureNodes == 1);
}

TEST_CASE("Background-only pseudo-experiments are reproducible and match asymptotics", "[statistics][systematics]") {
    const auto model = countingModel(50.0, 1000.0);
    constexpr std::array<std::uint64_t, 1> observed{1050};
    std::size_t lastCompleted = 0;
    const auto first = stats::discoveryTestDistribution(model, observed, 2000, 42, {},
        [&](std::size_t completed, std::size_t) { lastCompleted = completed; });
    REQUIRE(first.has_value());
    CHECK(lastCompleted == 2000);
    CHECK(first->failedFits == 0);
    CHECK(first->nullStatistics.size() == 2000);
    CHECK_THAT(first->observedStatistic, WithinRel(countingStatistic(1050.0, 1000.0), 1e-10));
    CHECK_THAT(first->empiricalPValue, WithinAbs(first->asymptoticPValue, 0.02));
    CHECK(first->empiricalPValueError > 0.0);
    const auto zeros = std::ranges::count(first->nullStatistics, 0.0);
    CHECK_THAT(static_cast<double>(zeros) / 2000.0, WithinAbs(0.506, 0.04)); // P(n <= b), Chernoff half
    const auto aboveOne = std::ranges::count_if(first->nullStatistics, [](double q) { return q > 1.0; });
    CHECK_THAT(static_cast<double>(aboveOne) / 2000.0, WithinAbs(0.1587, 0.03)); // 1 - Phi(1)

    const auto second = stats::discoveryTestDistribution(model, observed, 2000, 42);
    REQUIRE(second.has_value());
    CHECK(second->nullStatistics == first->nullStatistics);
    const auto other = stats::discoveryTestDistribution(model, observed, 2000, 43);
    REQUIRE(other.has_value());
    CHECK(other->nullStatistics != first->nullStatistics);

    auto constrained = model;
    constrained.relativeUncertainty[at(Nuisance::BackgroundNormalization)] = 0.02;
    const auto withNuisance = stats::discoveryTestDistribution(constrained, observed, 300, 5);
    REQUIRE(withNuisance.has_value());
    CHECK(withNuisance->failedFits == 0);
    CHECK(withNuisance->observedStatistic < first->observedStatistic);
}

TEST_CASE("Look-elsewhere scan reports a global p-value above the local one", "[statistics][systematics]") {
    constexpr NuisanceValues deltas{0.01, 0.0, 0.05, 0.05, 0.03};
    const auto model = peakModel(30.0, 400.0, deltas);
    // Background-only pseudo-data: the largest local excess anywhere in 12-28 MeV is a fluctuation.
    const auto observed = stats::generatePseudoData(model, 0.0, 9);
    REQUIRE(observed.has_value());
    const auto again = stats::generatePseudoData(model, 0.0, 9);
    REQUIRE(again.has_value());
    CHECK(*again == *observed);
    const auto result = stats::lookElsewhere(model, *observed, 12.0, 28.0, 33, 200, 11);
    REQUIRE(result.has_value());
    REQUIRE(result->scan.size() == 33);
    CHECK_THAT(result->scan.front().mass, WithinAbs(12.0, 1e-12));
    CHECK_THAT(result->scan.back().mass, WithinAbs(28.0, 1e-12));
    CHECK(result->maximumStatistic == result->scan[result->bestIndex].statistic);
    CHECK_THAT(result->minimumLocalPValue, WithinRel(0.5 * std::erfc(std::sqrt(result->maximumStatistic / 2.0)), 1e-12));
    for (const auto& point : result->scan) {
        CHECK(point.statistic <= result->maximumStatistic);
        CHECK(point.signalStrength >= 0.0);
    }
    CHECK(result->failedFits == 0);
    CHECK(result->nullMaxima.size() == 200);
    CHECK(std::ranges::all_of(result->nullMaxima, [](double q) { return q >= 0.0; }));
    // About 16 resolution-wide windows are searched, so the global p-value is many times the local one.
    CHECK(result->globalPValue > 3.0 * result->minimumLocalPValue);
    CHECK(result->globalPValueError > 0.0);

    // A real injected peak (mu = 1) stays significant after the look-elsewhere correction.
    const auto withSignal = stats::generatePseudoData(model, 1.0, 7);
    REQUIRE(withSignal.has_value());
    const auto injected = stats::lookElsewhere(model, *withSignal, 12.0, 28.0, 33, 200, 11);
    REQUIRE(injected.has_value());
    CHECK(injected->minimumLocalPValue < result->minimumLocalPValue);
    CHECK(injected->globalPValue < result->globalPValue);
}

TEST_CASE("Systematics inputs are validated and jobs can be cancelled", "[statistics][systematics]") {
    const auto valid = countingModel(5.0, 10.0);
    constexpr std::array<std::uint64_t, 1> observed{12};
    const auto failure = [&](auto mutate) {
        auto model = valid;
        mutate(model);
        const auto result = stats::validate(model);
        return result ? std::optional<SystematicsError>{} : std::optional{result.error()};
    };
    CHECK(failure([](PeakSearchModel& m) { m.binEdges = {1.0}; }) == SystematicsError::InvalidBinning);
    CHECK(failure([](PeakSearchModel& m) { m.binEdges = {2.0, 1.0}; }) == SystematicsError::InvalidBinning);
    CHECK(failure([](PeakSearchModel& m) { m.peakResolution = 0.0; }) == SystematicsError::InvalidPeak);
    CHECK(failure([](PeakSearchModel& m) { m.referenceOpeningAngleDegrees = 180.0; }) == SystematicsError::InvalidOpeningAngle);
    CHECK(failure([](PeakSearchModel& m) { m.expectedSignal = 0.0; }) == SystematicsError::InvalidSignalYield);
    CHECK(failure([](PeakSearchModel& m) { m.expectedBackground = 2e12; }) == SystematicsError::InvalidBackgroundYield);
    CHECK(failure([](PeakSearchModel& m) { m.backgroundSlope = 6.0; }) == SystematicsError::InvalidBackgroundSlope);
    CHECK(failure([](PeakSearchModel& m) { m.relativeUncertainty[0] = 1.5; }) == SystematicsError::InvalidUncertainty);
    CHECK_FALSE(failure([](PeakSearchModel&) {}).has_value());

    auto outside = valid;
    outside.binEdges = {0.0, 10.0};
    outside.peakMass = 80.0;
    CHECK(stats::expectedCounts(outside, NuisanceValues{}).error() == SystematicsError::NoSignalInRange);
    constexpr std::array<std::uint64_t, 2> twoBins{1, 2};
    CHECK(stats::analyzeSignalStrength(valid, twoBins).error() == SystematicsError::MismatchedBins);
    constexpr std::array<std::uint64_t, 1> huge{std::uint64_t{1} << 53};
    CHECK(stats::fitPeakSearch(valid, huge).error() == SystematicsError::InvalidObservedCount);
    CHECK(stats::fitPeakSearch(valid, observed, {.fixedSignalStrength = -1.0}).error() == SystematicsError::InvalidSignalStrength);
    CHECK(stats::scanSignalStrength(valid, observed, 0.0, 10, 4).error() == SystematicsError::InvalidSignalStrength);
    CHECK(stats::scanSignalStrength(valid, observed, 5.0, 1, 4).error() == SystematicsError::InvalidScan);
    CHECK(stats::scanSignalStrength(valid, observed, 5.0, 10, 21).error() == SystematicsError::InvalidQuadratureOrder);
    const auto allUncertain = peakModel(30.0, 200.0, NuisanceValues{0.1, 0.1, 0.1, 0.1, 0.1});
    std::vector<std::uint64_t> forty(40, 5);
    CHECK(stats::scanSignalStrength(allUncertain, forty, 5.0, 10, 20).error() == SystematicsError::InvalidQuadratureOrder);
    CHECK(stats::discoveryTestDistribution(valid, observed, 0, 1).error() == SystematicsError::InvalidToyCount);
    CHECK(stats::lookElsewhere(valid, observed, 50.0, 150.0, 10, 10, 1).error() == SystematicsError::InvalidScan);
    CHECK(stats::generatePseudoData(valid, -0.5, 1).error() == SystematicsError::InvalidSignalStrength);
    CHECK(std::isnan(stats::significanceFromPValue(0.0)));
    CHECK(std::isnan(stats::significanceFromPValue(1.0)));
    CHECK_THAT(stats::significanceFromPValue(0.5), WithinAbs(0.0, 1e-12));
    CHECK_THAT(stats::significanceFromPValue(2.866515718791939e-7), WithinAbs(5.0, 1e-9));

    std::stop_source source;
    source.request_stop();
    CHECK(stats::scanSignalStrength(valid, observed, 5.0, 10, 4, source.get_token()).error() == SystematicsError::Cancelled);
    CHECK(stats::discoveryTestDistribution(valid, observed, 10, 1, source.get_token()).error() == SystematicsError::Cancelled);
    CHECK(stats::lookElsewhere(valid, observed, 40.0, 60.0, 5, 10, 1, source.get_token()).error() == SystematicsError::Cancelled);
}

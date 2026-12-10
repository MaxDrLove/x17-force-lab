#include "statistics/StatisticalEngine.h"
#include "statistics/OnOffPower.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <array>
#include <cmath>
#include <limits>

using Catch::Matchers::WithinAbs;
using Catch::Matchers::WithinRel;
using x17::statistics::ChiSquare;
using x17::statistics::PoissonLikelihood;
using x17::statistics::PoissonPseudoExperiments;
using x17::statistics::StatisticsError;
using x17::statistics::ProfileLikelihood;
using x17::statistics::BayesianPosterior;

TEST_CASE("Poisson log likelihood is stable for multiple bins", "[statistics][poisson]") {
    constexpr std::array<std::uint64_t, 2> observed{2, 0};
    constexpr std::array<double, 2> expected{1.0, 3.0};
    const auto result = PoissonLikelihood::logLikelihood(observed, expected);
    REQUIRE(result.has_value());
    CHECK_THAT(*result, WithinAbs(-4.693147180559945, 1e-13));
}

TEST_CASE("Poisson log likelihood handles zero means and invalid inputs", "[statistics][poisson][errors]") {
    constexpr std::array<std::uint64_t, 1> zeroObserved{0};
    constexpr std::array<double, 1> zeroMean{0.0};
    const auto zero = PoissonLikelihood::logLikelihood(zeroObserved, zeroMean);
    REQUIRE(zero.has_value());
    CHECK(*zero == 0.0);

    constexpr std::array<std::uint64_t, 1> positiveObserved{1};
    const auto impossible = PoissonLikelihood::logLikelihood(positiveObserved, zeroMean);
    REQUIRE(impossible.has_value());
    CHECK(std::isinf(*impossible));
    CHECK(*impossible < 0.0);

    constexpr std::array<double, 2> mismatchedExpected{1.0, 2.0};
    CHECK(PoissonLikelihood::logLikelihood(positiveObserved, mismatchedExpected).error() ==
          StatisticsError::MismatchedBins);
    constexpr std::array<double, 1> negativeMean{-1.0};
    CHECK(PoissonLikelihood::logLikelihood(positiveObserved, negativeMean).error() ==
          StatisticsError::InvalidExpectedCount);
    constexpr std::array<std::uint64_t, 1> impreciseObserved{9'007'199'254'740'992};
    CHECK(PoissonLikelihood::logLikelihood(impreciseObserved, zeroMean).error() ==
          StatisticsError::InvalidObservedCount);
}

TEST_CASE("Fixed Poisson hypotheses report their signed likelihood ratio", "[statistics][likelihood-ratio]") {
    constexpr std::array<std::uint64_t, 1> observed{2};
    constexpr std::array<double, 1> nullExpected{1.0};
    constexpr std::array<double, 1> alternativeExpected{2.0};
    const auto result = PoissonLikelihood::compare(observed, nullExpected, alternativeExpected);
    REQUIRE(result.has_value());
    CHECK_THAT(result->nullLogLikelihood, WithinAbs(-1.693147180559945, 1e-13));
    CHECK_THAT(result->alternativeLogLikelihood, WithinAbs(-1.306852819440055, 1e-13));
    CHECK_THAT(result->twiceLogLikelihoodRatio, WithinAbs(0.772588722239781, 1e-13));

    constexpr std::array<double, 1> impossibleMean{0.0};
    CHECK(PoissonLikelihood::compare(observed, impossibleMean, impossibleMean).error() ==
          StatisticsError::BothHypothesesImpossible);
}

TEST_CASE("Poisson upper-tail p-value is exact for a prespecified count", "[statistics][p-value]") {
    const auto tail = PoissonLikelihood::upperTailPValue(10, 5.0);
    REQUIRE(tail.has_value());
    CHECK_THAT(*tail, WithinAbs(0.0318280573062048, 1e-13));
    CHECK(PoissonLikelihood::upperTailPValue(0, 0.0).value() == 1.0);
    CHECK(PoissonLikelihood::upperTailPValue(1, 0.0).value() == 0.0);
    CHECK(PoissonLikelihood::upperTailPValue(1, std::numeric_limits<double>::quiet_NaN()).error() ==
          StatisticsError::InvalidExpectedCount);
}

TEST_CASE("Prospective power uses the smallest conservative Poisson count threshold", "[statistics][discovery-power]") {
    const auto directTail = [](std::uint64_t threshold, double mean) {
        long double probability = std::exp(-static_cast<long double>(mean));
        for (std::uint64_t n = 1; n <= threshold; ++n) probability *= mean / static_cast<long double>(n);
        long double sum = probability;
        for (std::uint64_t n = threshold + 1; n <= threshold + 200; ++n) {
            probability *= mean / static_cast<long double>(n);
            sum += probability;
        }
        return static_cast<double>(sum);
    };
    for (const auto& input : {std::array{1.0, 3.0, 0.05}, std::array{9.0, 12.0, 0.001},
                              std::array{5.0, 5.0, 2.866515718791933e-7}}) {
        const auto [background, signal, alpha] = input;
        const auto result = PoissonLikelihood::discoveryPower(background, signal, alpha);
        REQUIRE(result);
        REQUIRE(result->criticalCount > 0);
        CHECK(directTail(result->criticalCount, background) <= alpha);
        CHECK(directTail(result->criticalCount - 1, background) > alpha);
        CHECK_THAT(result->falsePositiveRate, WithinRel(directTail(result->criticalCount, background), 1e-11));
        CHECK_THAT(result->power, WithinRel(directTail(result->criticalCount, background + signal), 1e-11));
    }
    const auto simple = PoissonLikelihood::discoveryPower(1.0, 3.0, 0.05);
    REQUIRE(simple);
    CHECK(simple->criticalCount == 4);
    CHECK_THAT(simple->power, WithinAbs(1.0 - std::exp(-4.0) * (1 + 4 + 8 + 64.0 / 6.0), 1e-13));
}

TEST_CASE("Prospective power handles identical hypotheses and rejects invalid inputs", "[statistics][discovery-power]") {
    const auto empty = PoissonLikelihood::discoveryPower(0.0, 0.0, 0.05);
    REQUIRE(empty);
    CHECK(empty->criticalCount == 1);
    CHECK(empty->falsePositiveRate == 0.0);
    CHECK(empty->power == 0.0);
    const auto identical = PoissonLikelihood::discoveryPower(5.0, 0.0, 0.05);
    REQUIRE(identical);
    CHECK(identical->power == identical->falsePositiveRate);
    CHECK(PoissonLikelihood::discoveryPower(1, -1, 0.05).error() == StatisticsError::InvalidExpectedCount);
    CHECK(PoissonLikelihood::discoveryPower(-1, 2, 0.05).error() == StatisticsError::InvalidExpectedCount);
    CHECK(PoissonLikelihood::discoveryPower(9'007'199'254'740'992.0, 0, 0.05).error() == StatisticsError::InvalidExpectedCount);
    for (const double alpha : {0.0, 1.0, std::numeric_limits<double>::quiet_NaN()}) {
        CHECK(PoissonLikelihood::discoveryPower(1, 2, alpha).error() == StatisticsError::InvalidSignificanceThreshold);
    }
}

TEST_CASE("A finite control calibrates the discrete excess test even for a bounded transfer",
          "[statistics][control-region][discovery-power]") {
    using x17::statistics::onOffPower;
    // Independent enumeration using the binomial mass formula at each total then Poisson weights.
    const auto exact = onOffPower(2.5, 5, 2, 2, .05);
    const auto bounded = onOffPower(2.5, 5, 2, 2.4, .05);
    REQUIRE(exact);
    REQUIRE(bounded);
    CHECK_THAT(exact->falsePositiveRate, WithinAbs(.0121260625911262, 1e-12));
    CHECK_THAT(exact->power, WithinAbs(.150914339171993, 1e-12));
    CHECK_THAT(bounded->falsePositiveRate, WithinAbs(.00573410891002106, 1e-12));
    CHECK_THAT(bounded->power, WithinAbs(.0865874560193998, 1e-12));
    // At alpha = 1/16 the boundary (four on, zero off, equal transfer) is included.
    const auto noSignal = onOffPower(3, 0, 1, 1, .0625);
    REQUIRE(noSignal);
    CHECK_THAT(noSignal->power, WithinAbs(.0330624092759076, 1e-12));
    CHECK(noSignal->power == noSignal->falsePositiveRate);
    CHECK(onOffPower(128, 0, 1, 1, .05).has_value());
    CHECK_FALSE(onOffPower(128, 1, 1, 1, .05));
    CHECK_FALSE(onOffPower(1, 1, 2, 1.9, .05));
}

TEST_CASE("Observed on/off excess conditions on the total, including empty samples",
          "[statistics][control-region]") {
    using x17::statistics::onOffUpperTail;
    const auto tail = onOffUpperTail(6, 2, .5);
    REQUIRE(tail);
    CHECK_THAT(*tail, WithinAbs(129.0 / 6561, 1e-14));
    CHECK(onOffUpperTail(0, 0, .5) == 1.0);
    CHECK(onOffUpperTail(4, 0, 1) == .0625);
    CHECK(onOffUpperTail(1024, 1, 1).error() == StatisticsError::OnOffCountLimit);
    CHECK(onOffUpperTail(5, 1, 0).error() == StatisticsError::InvalidOnOffTransfer);
    CHECK(onOffUpperTail(100, 0, 1e-10).error() == StatisticsError::NumericalFailure);
}

TEST_CASE("Seeded pseudo-experiments estimate fixed-background false-positive rate and power",
          "[statistics][pseudo-experiments]") {
    const auto result = PoissonPseudoExperiments::estimatePower(9.0, 3.0, 0.05, 20'000, 17);
    REQUIRE(result.has_value());
    CHECK(result->experimentCount == 20'000);
    CHECK(result->randomSeed == 17);
    CHECK(result->nullRejections <= result->experimentCount);
    CHECK(result->alternativeRejections <= result->experimentCount);
    CHECK(result->empiricalFalsePositiveRate >= 0.0);
    CHECK(result->empiricalFalsePositiveRate <= 1.0);
    CHECK(result->empiricalPower > result->empiricalFalsePositiveRate);
    CHECK_THAT(result->nullMonteCarloStandardError,
               WithinRel(std::sqrt(result->empiricalFalsePositiveRate *
                   (1.0 - result->empiricalFalsePositiveRate) / 20'000.0), 1e-12));

    const auto criticalTail = PoissonLikelihood::upperTailPValue(result->criticalCount, 9.0);
    const auto previousTail = PoissonLikelihood::upperTailPValue(result->criticalCount - 1, 9.0);
    REQUIRE(criticalTail.has_value());
    REQUIRE(previousTail.has_value());
    CHECK(*criticalTail <= result->nominalSignificance);
    CHECK(*previousTail > result->nominalSignificance);

    const auto repeated = PoissonPseudoExperiments::estimatePower(9.0, 3.0, 0.05, 20'000, 17);
    REQUIRE(repeated.has_value());
    CHECK(repeated->nullRejections == result->nullRejections);
    CHECK(repeated->alternativeRejections == result->alternativeRejections);
}

TEST_CASE("Pseudo-experiments reject invalid thresholds and ensemble sizes",
          "[statistics][pseudo-experiments][errors]") {
    CHECK(PoissonPseudoExperiments::estimatePower(9.0, 3.0, 0.0, 100, 17).error() ==
          StatisticsError::InvalidSignificanceThreshold);
    CHECK(PoissonPseudoExperiments::estimatePower(9.0, 3.0, 1.0, 100, 17).error() ==
          StatisticsError::InvalidSignificanceThreshold);
    CHECK(PoissonPseudoExperiments::estimatePower(9.0, 3.0, 0.05, 0, 17).error() ==
          StatisticsError::InvalidExperimentCount);
    CHECK(PoissonPseudoExperiments::estimatePower(9.0, 3.0, 0.05,
          PoissonPseudoExperiments::MaximumExperimentCount + 1, 17).error() ==
          StatisticsError::InvalidExperimentCount);
}

TEST_CASE("Pseudo-experiments handle degenerate zero means and cooperative cancellation",
          "[statistics][pseudo-experiments]") {
    const auto zero = PoissonPseudoExperiments::estimatePower(0.0, 0.0, 0.05, 100, 17);
    REQUIRE(zero.has_value());
    CHECK(zero->criticalCount == 1);
    CHECK(zero->nullRejections == 0);
    CHECK(zero->alternativeRejections == 0);
    std::stop_source cancellation;
    std::size_t completed = 0;
    const auto cancelled = PoissonPseudoExperiments::estimatePower(
        9.0, 3.0, 0.05, 10'000, 17, cancellation.get_token(),
        [&](std::size_t done, std::size_t) {
            completed = done;
            if (done >= 512) {
                cancellation.request_stop();
            }
        });
    REQUIRE_FALSE(cancelled.has_value());
    CHECK(cancelled.error() == StatisticsError::Cancelled);
    CHECK(completed < 10'000);
}

TEST_CASE("Garwood intervals invert the exact total-count distribution",
          "[statistics][intervals]") {
    const auto zero = PoissonLikelihood::meanInterval(0, 0.95);
    REQUIRE(zero.has_value());
    CHECK(zero->lower == 0.0);
    CHECK_THAT(zero->upper, WithinRel(-std::log(0.025), 1e-11));
    const auto two = PoissonLikelihood::meanInterval(2, 0.95);
    REQUIRE(two.has_value());
    CHECK_THAT(1.0 - std::exp(-two->lower) * (1.0 + two->lower), WithinAbs(0.025, 1e-12));
    CHECK_THAT(1.0 - std::exp(-two->upper) *
        (1.0 + two->upper + two->upper * two->upper / 2.0), WithinAbs(0.975, 1e-12));
    CHECK(PoissonLikelihood::meanInterval(2, 1.0).error() == StatisticsError::InvalidIntervalLevel);
}

TEST_CASE("Poisson profiles use the constrained likelihood optimum without sigma conversion",
          "[statistics][profile]") {
    const auto fixed = ProfileLikelihood::poisson(10, 0.0, 4.0);
    REQUIRE(fixed.has_value());
    CHECK_THAT(fixed->statistic, WithinRel(2.0 * (10.0 * std::log(2.5) - 6.0), 1e-12));
    const auto nuisance = ProfileLikelihood::poisson(10, 0.0, 4.0, 2.0);
    REQUIRE(nuisance.has_value());
    CHECK_THAT(nuisance->testedBackground, WithinRel(std::sqrt(40.0), 1e-12));
    CHECK(nuisance->statistic < fixed->statistic);
    const auto best = ProfileLikelihood::poisson(10, 6.0, 4.0, 2.0);
    REQUIRE(best.has_value());
    CHECK_THAT(best->statistic, WithinAbs(0.0, 1e-12));
    const auto boundary = ProfileLikelihood::poisson(0, 0.0, 9.0, 2.0);
    REQUIRE(boundary.has_value());
    CHECK_THAT(boundary->bestBackground, WithinAbs(5.0, 1e-12));
    CHECK(boundary->bestSignal == 0.0);
    CHECK(ProfileLikelihood::poisson(1, 0.0, 4.0, -1.0).error() ==
        StatisticsError::InvalidBackgroundUncertainty);
}

TEST_CASE("Gamma-Poisson posteriors expose proper priors and equal-tail rate intervals",
          "[statistics][bayesian]") {
    const auto posterior = BayesianPosterior::poissonGamma(0, 1.0, 1.0, 1.0, 0.95);
    REQUIRE(posterior.has_value());
    CHECK_THAT(posterior->mean, WithinAbs(0.5, 1e-12));
    CHECK_THAT(posterior->credibleInterval.lower, WithinRel(-std::log(0.975) / 2.0, 1e-11));
    CHECK_THAT(posterior->credibleInterval.upper, WithinRel(-std::log(0.025) / 2.0, 1e-11));
    const auto updated = BayesianPosterior::poissonGamma(3, 2.0, 2.0, 1.0, 0.9);
    REQUIRE(updated.has_value());
    CHECK_THAT(updated->mean, WithinRel(5.0 / 3.0, 1e-12));
    CHECK(BayesianPosterior::poissonGamma(0, 1.0, 0.0, 1.0, 0.95).error() ==
        StatisticsError::InvalidPrior);
}

TEST_CASE("Pearson chi-square reports statistic, degrees of freedom and p-value", "[statistics][chi-square]") {
    constexpr std::array<std::uint64_t, 2> observed{12, 8};
    constexpr std::array<double, 2> expected{10.0, 10.0};
    const auto result = ChiSquare::pearson(observed, expected, 0);
    REQUIRE(result.has_value());
    CHECK_THAT(result->statistic, WithinAbs(0.8, 1e-14));
    CHECK(result->degreesOfFreedom == 2);
    CHECK_THAT(result->pValue, WithinAbs(0.670320046035639, 1e-13));

    constexpr std::array<std::uint64_t, 2> highStatisticObserved{1000, 0};
    constexpr std::array<double, 2> highStatisticExpected{500.0, 500.0};
    const auto smallTail = ChiSquare::pearson(highStatisticObserved, highStatisticExpected);
    REQUIRE(smallTail.has_value());
    CHECK_THAT(smallTail->pValue, WithinRel(std::exp(-500.0), 1e-12));
}

TEST_CASE("Pearson chi-square rejects undefined degrees and empty expected bins", "[statistics][chi-square][errors]") {
    constexpr std::array<std::uint64_t, 2> observed{1, 1};
    constexpr std::array<double, 2> expected{1.0, 1.0};
    CHECK(ChiSquare::pearson(observed, expected, 2).error() ==
          StatisticsError::InvalidDegreesOfFreedom);
    constexpr std::array<double, 2> zeroExpected{1.0, 0.0};
    CHECK(ChiSquare::pearson(observed, zeroExpected, 0).error() ==
          StatisticsError::InvalidExpectedCount);
}

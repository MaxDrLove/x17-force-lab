#include "optimization/ExperimentDesigner.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <cmath>
#include <limits>
#include <vector>

using Catch::Matchers::WithinRel;
using namespace x17::optimization;

namespace {

ExperimentCandidate candidate(
    std::string isotope, double h0, double h1, std::uint64_t events, double acceptance = 1.0) {
    return {
        .isotope = std::move(isotope),
        .transition = "user-defined transition",
        .beamEnergyMeV = 10.0,
        .detectorResolutionMeV = 0.2,
        .angularAcceptance = acceptance,
        .eventCount = events,
        .expectedH0YieldPerEvent = h0,
        .expectedH1YieldPerEvent = h1,
        .predictionBasis = "test assumptions"};
}

} // namespace

TEST_CASE("Experiment ranking computes Poisson KL and expected log likelihood ratios",
          "[optimization][experiment-design]") {
    const std::vector candidates{candidate("candidate-A", 2.0, 3.0, 100, 0.5)};
    const auto result = ExperimentDesigner::rank(candidates);
    REQUIRE(result.has_value());
    REQUIRE(result->rankings.size() == 1);
    const auto& score = result->rankings.front();
    CHECK(score.expectedEventsH0 == 100.0);
    CHECK(score.expectedEventsH1 == 150.0);
    CHECK_THAT(score.klH1GivenH0, WithinRel(150.0 * std::log(1.5) - 50.0, 1e-14));
    CHECK_THAT(score.expectedLogLikelihoodRatioUnderH1, WithinRel(score.klH1GivenH0, 1e-14));
    CHECK_THAT(score.expectedLogLikelihoodRatioUnderH0, WithinRel(-score.klH0GivenH1, 1e-14));
    CHECK_THAT(score.expectedDiscoverySensitivity, WithinRel(std::sqrt(2.0 * score.klH1GivenH0), 1e-14));
}

TEST_CASE("Experiment ranking selects the highest configured sensitivity and applies constraints",
          "[optimization][experiment-design]") {
    const std::vector candidates{
        candidate("low-sensitivity", 2.0, 2.1, 100),
        candidate("high-sensitivity", 2.0, 4.0, 100),
        candidate("high-energy", 2.0, 10.0, 100)};
    ExperimentDesignConstraints constraints{.maximumBeamEnergyMeV = 12.0};
    auto mutableCandidates = candidates;
    mutableCandidates.back().beamEnergyMeV = 20.0;
    const auto result = ExperimentDesigner::rank(mutableCandidates, constraints);
    REQUIRE(result.has_value());
    REQUIRE(result->rankings.size() == 2);
    CHECK(result->constraintRejectedCount == 1);
    CHECK(result->rankings.front().candidate.isotope == "high-sensitivity");

    constraints.maximumBeamEnergyMeV = 5.0;
    const auto none = ExperimentDesigner::rank(candidates, constraints);
    REQUIRE_FALSE(none.has_value());
    CHECK(none.error() == ExperimentDesignerError::NoCandidatesSatisfyConstraints);
}

TEST_CASE("Discovery and exclusion ranking objectives use their corresponding directional KL",
          "[optimization][experiment-design]") {
    const std::vector candidates{
        candidate("A", 1.0, 4.0, 100),
        candidate("B", 4.0, 1.0, 100)};
    const auto discovery = ExperimentDesigner::rank(candidates, {}, SensitivityObjective::Discovery);
    const auto exclusion = ExperimentDesigner::rank(candidates, {}, SensitivityObjective::Exclusion);
    REQUIRE(discovery.has_value());
    REQUIRE(exclusion.has_value());
    CHECK(discovery->rankings.front().candidate.isotope == "A");
    CHECK(exclusion->rankings.front().candidate.isotope == "B");
}

TEST_CASE("Experiment design rejects missing provenance, invalid inputs, and invalid constraints",
          "[optimization][experiment-design][validation]") {
    CHECK(ExperimentDesigner::rank({}).error() == ExperimentDesignerError::NoCandidates);

    auto value = candidate(" ", 1.0, 2.0, 10);
    CHECK(ExperimentDesigner::rank({value}).error() == ExperimentDesignerError::EmptyIsotope);
    value = candidate("A", 1.0, 2.0, 10);
    value.transition = "\t";
    CHECK(ExperimentDesigner::rank({value}).error() == ExperimentDesignerError::EmptyTransition);
    value = candidate("A", 1.0, 2.0, 10);
    value.predictionBasis = " ";
    CHECK(ExperimentDesigner::rank({value}).error() == ExperimentDesignerError::EmptyPredictionBasis);
    value = candidate("A", 1.0, 2.0, 10);
    value.beamEnergyMeV = 0.0;
    CHECK(ExperimentDesigner::rank({value}).error() == ExperimentDesignerError::NonPositiveBeamEnergy);
    value = candidate("A", 1.0, 2.0, 10);
    value.detectorResolutionMeV = 0.0;
    CHECK(ExperimentDesigner::rank({value}).error() == ExperimentDesignerError::NonPositiveResolution);
    value = candidate("A", 1.0, 2.0, 10);
    value.angularAcceptance = 0.0;
    CHECK(ExperimentDesigner::rank({value}).error() == ExperimentDesignerError::InvalidAcceptance);
    value = candidate("A", 0.0, 2.0, 10);
    CHECK(ExperimentDesigner::rank({value}).error() == ExperimentDesignerError::InvalidPrediction);
    value = candidate("A", 1.0, 2.0, 0);
    CHECK(ExperimentDesigner::rank({value}).error() == ExperimentDesignerError::InvalidEventCount);
    value = candidate("A", 1.0, 2.0, 10);
    value.expectedH1YieldPerEvent = std::numeric_limits<double>::quiet_NaN();
    CHECK(ExperimentDesigner::rank({value}).error() == ExperimentDesignerError::NonFiniteInput);
    value = candidate("A", std::numeric_limits<double>::denorm_min(),
        std::numeric_limits<double>::denorm_min(), 1, std::numeric_limits<double>::denorm_min());
    CHECK(ExperimentDesigner::rank({value}).error() == ExperimentDesignerError::InvalidPredictedMean);
    const auto invalidConstraint = ExperimentDesigner::rank(
        {candidate("A", 1.0, 2.0, 10)}, {.minimumAngularAcceptance = 1.1});
    REQUIRE_FALSE(invalidConstraint.has_value());
    CHECK(invalidConstraint.error() == ExperimentDesignerError::InvalidConstraint);
    CHECK(ExperimentDesigner::rank({candidate("A", 1.0, 2.0, 10)}, {},
        static_cast<SensitivityObjective>(99)).error() == ExperimentDesignerError::UnknownObjective);
}

TEST_CASE("Equal hypotheses have zero discrimination and zero sensitivity",
          "[optimization][experiment-design]") {
    const auto result = ExperimentDesigner::rank({candidate("same", 2.0, 2.0, 50)});
    REQUIRE(result.has_value());
    CHECK(result->rankings.front().klH1GivenH0 == 0.0);
    CHECK(result->rankings.front().klH0GivenH1 == 0.0);
    CHECK(result->rankings.front().expectedDiscoverySensitivity == 0.0);
    CHECK(result->rankings.front().expectedExclusionSensitivity == 0.0);
}

TEST_CASE("Discovery planning scales exposure and stresses a frozen count threshold",
          "[optimization][experiment-design][discovery-power]") {
    const auto input = candidate("power fixture", 2.0, 4.0, 5, 0.5);
    const auto result = ExperimentDesigner::studyDiscovery(input, {0.05, 0.9, 0.5});
    REQUIRE(result);
    REQUIRE(result->exposures.size() == 5);
    std::uint64_t expectedEvents = 5;
    for (const auto& point : result->exposures) {
        CHECK(point.eventCount == expectedEvents);
        CHECK(point.expectedBackground == static_cast<double>(expectedEvents));
        CHECK(point.expectedSignal == static_cast<double>(expectedEvents));
        CHECK(point.nominal.falsePositiveRate <= 0.05);
        const auto highBackground = x17::statistics::PoissonLikelihood::upperTailPValue(
            point.nominal.criticalCount, 1.5 * point.expectedBackground);
        REQUIRE(highBackground);
        CHECK(point.falsePositiveRateAtHighBackground == *highBackground);
        CHECK(point.falsePositiveRateAtHighBackground > point.nominal.falsePositiveRate);
        const auto lowPower = x17::statistics::PoissonLikelihood::upperTailPValue(
            point.nominal.criticalCount, 0.5 * point.expectedBackground + point.expectedSignal);
        REQUIRE(lowPower);
        CHECK(point.powerAtLowBackground == *lowPower);
        CHECK(point.powerAtLowBackground <= point.nominal.power);
        expectedEvents *= 2;
    }
    CHECK(result->exposures.front().falsePositiveRateAtHighBackground > 0.05);
    CHECK(result->exposures.front().nominal.power < 0.9);
    CHECK(result->exposures.back().nominal.power > 0.9);
    const auto report = ExperimentDesigner::discoveryReport(*result);
    CHECK(report.find("WARNING: stressed false alarm exceeds alpha") != std::string::npos);
    CHECK(report.find("not a minimum-exposure guarantee") != std::string::npos);
}

TEST_CASE("Discovery planning respects constraints and does not silently evaluate an invalid candidate",
          "[optimization][experiment-design][discovery-power]") {
    const auto input = candidate("power fixture", 1, 2, 10);
    const auto capped = ExperimentDesigner::studyDiscovery(input, {0.001, 0.9, 0}, {.maximumEventCount = 35});
    REQUIRE(capped);
    REQUIRE(capped->exposures.size() == 2);
    CHECK(capped->exposures.back().eventCount == 20);
    for (const auto& point : capped->exposures) {
        CHECK(point.falsePositiveRateAtHighBackground == point.nominal.falsePositiveRate);
        CHECK(point.powerAtLowBackground == point.nominal.power);
    }
    CHECK(ExperimentDesigner::studyDiscovery(input, {}, {.maximumEventCount = 5}).error() ==
        ExperimentDesignerError::NoCandidatesSatisfyConstraints);
    CHECK(ExperimentDesigner::studyDiscovery(input, {}, {.maximumBeamEnergyMeV = 5}).error() ==
        ExperimentDesignerError::NoCandidatesSatisfyConstraints);
    CHECK(ExperimentDesigner::studyDiscovery(candidate("equal", 1, 1, 10), {}).error() ==
        ExperimentDesignerError::DiscoveryNeedsExcess);
    CHECK(ExperimentDesigner::studyDiscovery(candidate("deficit", 2, 1, 10), {}).error() ==
        ExperimentDesignerError::DiscoveryNeedsExcess);
    CHECK(ExperimentDesigner::studyDiscovery(candidate("too large", 1e12, 2e12, 100), {}).error() ==
        ExperimentDesignerError::InvalidPrediction);
    CHECK(ExperimentDesigner::studyDiscovery(candidate("too large", 1e11, 1e12, 1'000'000'000), {}).error() ==
        ExperimentDesignerError::PowerCalculationFailed);
    for (const auto& options : {DiscoveryStudyOptions{0, .9, .1}, DiscoveryStudyOptions{.01, 1, .1},
                               DiscoveryStudyOptions{.01, .9, 1.1},
                               DiscoveryStudyOptions{.01, .9, std::numeric_limits<double>::quiet_NaN()}}) {
        CHECK(ExperimentDesigner::studyDiscovery(input, options).error() == ExperimentDesignerError::InvalidDiscoverySettings);
    }
}

TEST_CASE("Control-region sizing and on/off power preserve the known-background comparison",
          "[optimization][experiment-design][discovery-power][control-region]") {
    const auto input = candidate("control fixture", 2, 4, 5, 0.5);
    auto options = DiscoveryStudyOptions{0.05, 0.9, 0.5};
    options.targetControlRelativePrecision = 0.1;
    options.controlRegionBackgroundYieldPerEvent = 0.1;
    options.signalToControlBackgroundTransfer = 2.0;
    const auto study = ExperimentDesigner::studyDiscovery(input, options, {.maximumEventCount = 40});
    REQUIRE(study);
    REQUIRE(study->requiredIncidentEventsForControl);
    CHECK(*study->requiredIncidentEventsForControl == 2000.0);
    REQUIRE(study->controlToSignalBackgroundRatio);
    CHECK(*study->controlToSignalBackgroundRatio == 0.1);
    REQUIRE(study->exposures.size() == 4);
    double previousPower = 0.0;
    for (const auto& point : study->exposures) {
        REQUIRE(point.expectedControlEvents);
        REQUIRE(point.controlStatisticalRelativePrecision);
        REQUIRE(point.onOff);
        const auto transferred = x17::statistics::onOffPower(*point.expectedControlEvents,
            point.expectedSignal, 2, 2, .05);
        REQUIRE(transferred);
        CHECK(point.onOff->power == transferred->power);
        CHECK(*point.expectedControlEvents == static_cast<double>(point.eventCount) * 0.05);
        CHECK_THAT(*point.controlStatisticalRelativePrecision,
            WithinRel(1.0 / std::sqrt(*point.expectedControlEvents), 1e-14));
        CHECK(point.nominal.power > previousPower);
        previousPower = point.nominal.power;
    }
    const auto report = ExperimentDesigner::discoveryReport(*study);
    CHECK(report.find("signal/control transfer 2") != std::string::npos);
    CHECK(report.find("0.1x the candidate H0 yield") != std::string::npos);
    CHECK(report.find("estimated incident events needed 2000") != std::string::npos);
    CHECK(report.find("Target control precision is beyond the incident-event cap") != std::string::npos);
    CHECK(report.find("on/off false alarm | on/off power") != std::string::npos);
    CHECK(report.find("100%") != std::string::npos);

    options.signalToControlBackgroundTransfer.reset();
    CHECK(ExperimentDesigner::studyDiscovery(input, options).error() ==
        ExperimentDesignerError::InvalidControlRegion);
    options.signalToControlBackgroundTransfer = 2.0;
    options.controlRegionBackgroundYieldPerEvent.reset();
    CHECK(ExperimentDesigner::studyDiscovery(input, options).error() ==
        ExperimentDesignerError::InvalidControlRegion);
    options.controlRegionBackgroundYieldPerEvent = std::numeric_limits<double>::quiet_NaN();
    CHECK(ExperimentDesigner::studyDiscovery(input, options).error() ==
        ExperimentDesignerError::InvalidControlRegion);
    options.controlRegionBackgroundYieldPerEvent = 0.1;
    options.signalToControlBackgroundTransfer = std::numeric_limits<double>::infinity();
    CHECK(ExperimentDesigner::studyDiscovery(input, options).error() ==
        ExperimentDesignerError::InvalidControlRegion);
    options.controlRegionBackgroundYieldPerEvent = 1e12;
    options.signalToControlBackgroundTransfer = 1e308;
    CHECK(ExperimentDesigner::studyDiscovery(input, options).error() ==
        ExperimentDesignerError::InvalidControlRegion);
    options.controlRegionBackgroundYieldPerEvent = 0.0;
    options.signalToControlBackgroundTransfer = 2.0;
    CHECK(ExperimentDesigner::studyDiscovery(input, options).error() ==
        ExperimentDesignerError::InvalidControlRegion);
    options.controlRegionBackgroundYieldPerEvent = 0.1;
    options.signalToControlBackgroundTransfer = 2;
    options.targetControlRelativePrecision = std::numeric_limits<double>::denorm_min();
    CHECK(ExperimentDesigner::studyDiscovery(input, options).error() ==
        ExperimentDesignerError::InvalidControlRegion);
}

TEST_CASE("Large on/off exposures are labelled unavailable without losing the known-background study",
          "[optimization][experiment-design][discovery-power][control-region]") {
    const auto input = candidate("capped comparison", 1, 2, 64);
    DiscoveryStudyOptions opts;
    opts.relativeTransferUpperMargin = .2;
    CHECK(ExperimentDesigner::studyDiscovery(input, opts).error() == ExperimentDesignerError::InvalidTransferBound);
    opts.controlRegionBackgroundYieldPerEvent = 1;
    opts.signalToControlBackgroundTransfer = 1;
    const auto study = ExperimentDesigner::studyDiscovery(input, opts, {.maximumEventCount = 128});
    REQUIRE(study);
    REQUIRE(study->exposures.size() == 2);
    CHECK(study->exposures.front().onOff.has_value());
    CHECK_FALSE(study->exposures.back().onOff);
    CHECK(ExperimentDesigner::discoveryReport(*study).contains("N/A (expected total exceeds 256)"));
    opts.relativeTransferUpperMargin = -0.01;
    CHECK(ExperimentDesigner::studyDiscovery(input, opts).error() == ExperimentDesignerError::InvalidTransferBound);
}

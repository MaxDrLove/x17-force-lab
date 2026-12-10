#include "physics/Constants.h"
#include "physics/IPCModel.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <limits>

using namespace x17;
using Catch::Matchers::WithinRel;
using physics::IpcError;
using physics::IpcMultipolarity;
using physics::IpcOptions;
using physics::IPCModel;

TEST_CASE("Approximate IPC returns a finite, threshold-bounded recoil spectrum", "[physics][ipc]") {
    const auto result = IPCModel::calculate(IpcOptions{});
    REQUIRE(result.has_value());
    REQUIRE(result->spectrum.size() == 100);
    CHECK(result->spectrum.front().pairInvariantMass.value() >
          physics::constants::electronPairThreshold.value());
    CHECK(result->spectrum.back().pairInvariantMass.value() < 17.0);
    CHECK(result->producedRelativeYield > 0.0);
    CHECK_THAT(result->acceptedRelativeYield, WithinRel(result->producedRelativeYield, 1e-14));
    for (const auto& bin : result->spectrum) {
        CHECK(bin.producedDensityPerMeV >= 0.0);
        CHECK(bin.acceptedDensityPerMeV >= 0.0);
    }
}

TEST_CASE("IPC detector acceptance scales the accepted yield only", "[physics][ipc][acceptance]") {
    auto idealOptions = IpcOptions{};
    idealOptions.detectorAcceptance = 1.0;
    auto halfAcceptanceOptions = idealOptions;
    halfAcceptanceOptions.detectorAcceptance = 0.5;
    auto zeroAcceptanceOptions = idealOptions;
    zeroAcceptanceOptions.detectorAcceptance = 0.0;
    auto doubledAmplitudeOptions = idealOptions;
    doubledAmplitudeOptions.reducedTransitionAmplitude = 2.0;

    const auto ideal = IPCModel::calculate(idealOptions);
    const auto half = IPCModel::calculate(halfAcceptanceOptions);
    const auto zero = IPCModel::calculate(zeroAcceptanceOptions);
    const auto doubledAmplitude = IPCModel::calculate(doubledAmplitudeOptions);
    REQUIRE(ideal.has_value());
    REQUIRE(half.has_value());
    REQUIRE(zero.has_value());
    REQUIRE(doubledAmplitude.has_value());
    CHECK_THAT(half->producedRelativeYield, WithinRel(ideal->producedRelativeYield, 1e-14));
    CHECK_THAT(half->acceptedRelativeYield, WithinRel(ideal->acceptedRelativeYield * 0.5, 1e-14));
    CHECK_THAT(half->spectrum[20].acceptedDensityPerMeV,
               WithinRel(ideal->spectrum[20].acceptedDensityPerMeV * 0.5, 1e-14));
    CHECK(zero->acceptedRelativeYield == 0.0);
    CHECK_THAT(doubledAmplitude->producedRelativeYield,
               WithinRel(ideal->producedRelativeYield * 4.0, 1e-14));
    auto largerRadiusOptions = idealOptions;
    largerRadiusOptions.chargeRadius = core::Length{6.0};
    const auto largerRadius = IPCModel::calculate(largerRadiusOptions);
    REQUIRE(largerRadius.has_value());
    CHECK(largerRadius->spectrum[20].producedDensityPerMeV !=
          ideal->spectrum[20].producedDensityPerMeV);
}

TEST_CASE("IPC multipole parameterization gives distinct E0 and E1 shapes", "[physics][ipc][multipole]") {
    auto e0Options = IpcOptions{};
    auto e1Options = e0Options;
    e1Options.multipolarity = IpcMultipolarity::E1;
    auto m1Options = e0Options;
    m1Options.multipolarity = IpcMultipolarity::M1;

    const auto e0 = IPCModel::calculate(e0Options);
    const auto e1 = IPCModel::calculate(e1Options);
    const auto m1 = IPCModel::calculate(m1Options);
    REQUIRE(e0.has_value());
    REQUIRE(e1.has_value());
    REQUIRE(m1.has_value());
    CHECK(e0->spectrum[10].producedDensityPerMeV != e1->spectrum[10].producedDensityPerMeV);
    CHECK(e1->spectrum == m1->spectrum);
}

TEST_CASE("IPC rejects invalid and below-threshold parameters explicitly", "[physics][ipc][errors]") {
    auto options = IpcOptions{};
    options.transitionEnergy = core::Energy{
        physics::constants::electronPairThreshold.value()};
    CHECK(IPCModel::calculate(options).error() == IpcError::BelowThreshold);

    options = IpcOptions{};
    options.finalNucleusMass = core::Mass{0.0};
    CHECK(IPCModel::calculate(options).error() == IpcError::InvalidNucleusMass);

    options = IpcOptions{};
    options.chargeRadius = core::Length{-1.0};
    CHECK(IPCModel::calculate(options).error() == IpcError::InvalidNuclearRadius);

    options = IpcOptions{};
    options.detectorAcceptance = 1.1;
    CHECK(IPCModel::calculate(options).error() == IpcError::InvalidDetectorAcceptance);

    options = IpcOptions{};
    options.binCount = 4097;
    CHECK(IPCModel::calculate(options).error() == IpcError::InvalidBinCount);

    options = IpcOptions{};
    options.reducedTransitionAmplitude = std::numeric_limits<double>::quiet_NaN();
    CHECK(IPCModel::calculate(options).error() == IpcError::InvalidTransitionAmplitude);
}

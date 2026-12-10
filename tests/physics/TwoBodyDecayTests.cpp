#include "physics/Constants.h"
#include "physics/TwoBodyDecay.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <cmath>
#include <limits>

using namespace x17;
using Catch::Matchers::WithinAbs;
using Catch::Matchers::WithinRel;
using physics::BoostVector;
using physics::FourVector;
using physics::PhysicsError;
using physics::TwoBodyDecay;
using physics::UnitDirection3;
using physics::Vector3;

namespace {

constexpr double kRelativeTolerance = 1e-12;

UnitDirection3 direction(double x, double y, double z) {
    const auto result = UnitDirection3::create(Vector3{x, y, z});
    REQUIRE(result.has_value());
    return *result;
}

FourVector parentWithMomentum(double mass, double px, double py, double pz) {
    const auto result = FourVector::fromMassAndMomentum(
        core::Mass{mass}, core::Momentum{px}, core::Momentum{py}, core::Momentum{pz});
    REQUIRE(result.has_value());
    return *result;
}

} // namespace

TEST_CASE("X17 two-body decay reconstructs the parent invariant mass", "[physics][decay]") {
    constexpr double parentMass = 16.9;
    const auto parent = FourVector::atRest(core::Mass{parentMass});
    REQUIRE(parent.has_value());

    const auto decay = TwoBodyDecay::toElectronPair(*parent, direction(0.0, 0.0, 1.0));
    REQUIRE(decay.has_value());

    const double expectedEnergy = parentMass / 2.0;
    const double expectedMomentum = std::sqrt(
        expectedEnergy * expectedEnergy -
        physics::constants::electronMass.value() * physics::constants::electronMass.value());
    CHECK_THAT(decay->electron.energy().value(), WithinRel(expectedEnergy, kRelativeTolerance));
    CHECK_THAT(decay->positron.energy().value(), WithinRel(expectedEnergy, kRelativeTolerance));
    CHECK_THAT(decay->electron.pz().value(), WithinRel(expectedMomentum, kRelativeTolerance));
    CHECK_THAT(decay->positron.pz().value(), WithinRel(-expectedMomentum, kRelativeTolerance));
    CHECK_THAT((decay->electron + decay->positron).energy().value(), WithinRel(parentMass, kRelativeTolerance));
    const auto reconstructedMass = physics::pairInvariantMass(decay->electron, decay->positron);
    REQUIRE(reconstructedMass.has_value());
    CHECK_THAT(reconstructedMass->value(), WithinRel(parentMass, kRelativeTolerance));
}

TEST_CASE("Electron-pair decay is allowed exactly at threshold", "[physics][decay][threshold]") {
    const double threshold = physics::constants::electronPairThreshold.value();
    const auto parent = FourVector::atRest(core::Mass{threshold});
    REQUIRE(parent.has_value());

    const auto decay = TwoBodyDecay::toElectronPair(*parent, direction(0.0, 1.0, 0.0));
    REQUIRE(decay.has_value());
    CHECK_THAT(decay->electron.energy().value(),
               WithinRel(physics::constants::electronMass.value(), kRelativeTolerance));
    CHECK_THAT(decay->positron.energy().value(),
               WithinRel(physics::constants::electronMass.value(), kRelativeTolerance));
    CHECK_THAT(decay->electron.momentum().value(), WithinAbs(0.0, 1e-15));
    CHECK_THAT(decay->positron.momentum().value(), WithinAbs(0.0, 1e-15));
}

TEST_CASE("X17 two-body decay conserves four-momentum in a boosted frame", "[physics][decay][boost]") {
    const auto parent = parentWithMomentum(16.9, 5.0, -7.0, 20.0);
    const auto decay = TwoBodyDecay::toElectronPair(parent, direction(1.0 / std::sqrt(2.0), 0.0, 1.0 / std::sqrt(2.0)));
    REQUIRE(decay.has_value());

    const FourVector reconstructedParent = decay->electron + decay->positron;
    CHECK_THAT(reconstructedParent.energy().value(), WithinRel(parent.energy().value(), kRelativeTolerance));
    CHECK_THAT(reconstructedParent.px().value(), WithinRel(parent.px().value(), kRelativeTolerance));
    CHECK_THAT(reconstructedParent.py().value(), WithinAbs(parent.py().value(), 1e-12));
    CHECK_THAT(reconstructedParent.pz().value(), WithinRel(parent.pz().value(), kRelativeTolerance));
    const auto reconstructedMass = physics::pairInvariantMass(decay->electron, decay->positron);
    REQUIRE(reconstructedMass.has_value());
    CHECK_THAT(reconstructedMass->value(), WithinRel(16.9, kRelativeTolerance));
}

TEST_CASE("Two-body electron decay reports invalid kinematics", "[physics][decay][errors]") {
    SECTION("parent below threshold") {
        const auto parent = FourVector::atRest(core::Mass{1.0});
        REQUIRE(parent.has_value());
        CHECK(TwoBodyDecay::toElectronPair(*parent, direction(1.0, 0.0, 0.0)).error() ==
              PhysicsError::BelowThreshold);
    }

    SECTION("zero-energy parent") {
        const auto parent = FourVector::atRest(core::Mass{0.0});
        REQUIRE(parent.has_value());
        CHECK(TwoBodyDecay::toElectronPair(*parent, direction(1.0, 0.0, 0.0)).error() ==
              PhysicsError::NonPositiveEnergy);
    }

    SECTION("non-finite parent") {
        const FourVector parent{core::Energy{std::numeric_limits<double>::infinity()},
                                core::Momentum{0.0}, core::Momentum{0.0}, core::Momentum{0.0}};
        CHECK(TwoBodyDecay::toElectronPair(parent, direction(1.0, 0.0, 0.0)).error() ==
              PhysicsError::NonFiniteInput);
    }

    SECTION("non-unit direction") {
        CHECK(UnitDirection3::create(Vector3{2.0, 0.0, 0.0}).error() ==
              PhysicsError::InvalidDirection);
    }

    SECTION("non-finite direction") {
        CHECK(UnitDirection3::create(Vector3{std::numeric_limits<double>::quiet_NaN(), 0.0, 0.0}).error() ==
              PhysicsError::NonFiniteInput);
    }
}

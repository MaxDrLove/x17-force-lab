#include "physics/ForceMediator.h"
#include "physics/Constants.h"
#include "physics/InteractionRange.h"
#include "physics/YukawaPotential.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <cmath>
#include <limits>
#include <numbers>

using Catch::Matchers::WithinRel;
using namespace x17;

TEST_CASE("Force mediator implementations expose generic spin and parity properties",
          "[physics][mediator]") {
    const physics::MediatorParameters parameters{.mass = core::Mass{10.0}};
    const physics::ScalarMediator scalar{parameters};
    const physics::PseudoscalarMediator pseudoscalar{parameters};
    const physics::VectorMediator vector{parameters};
    const physics::AxialVectorMediator axial{parameters};

    CHECK(scalar.spin() == 0);
    CHECK(scalar.parity() == physics::MediatorParity::Positive);
    CHECK(scalar.centralPotentialSign() == -1.0);
    CHECK(pseudoscalar.spin() == 0);
    CHECK(pseudoscalar.parity() == physics::MediatorParity::Negative);
    CHECK_FALSE(pseudoscalar.centralPotentialSign().has_value());
    CHECK(vector.spin() == 1);
    CHECK(vector.parity() == physics::MediatorParity::Negative);
    CHECK(vector.centralPotentialSign() == 1.0);
    CHECK(axial.spin() == 1);
    CHECK(axial.parity() == physics::MediatorParity::Positive);
    CHECK_FALSE(axial.centralPotentialSign().has_value());
}

TEST_CASE("Scalar and vector Yukawa potentials match the central-potential expression",
          "[physics][yukawa]") {
    const physics::MediatorParameters parameters{
        .mass = core::Mass{physics::constants::hbarC_MeV_fm},
        .electronCoupling = core::Coupling{1.0},
        .protonCoupling = core::Coupling{1.0}};
    const physics::ScalarMediator scalar{parameters};
    const physics::VectorMediator vector{parameters};
    const auto scalarPotential = physics::YukawaPotential::calculate(
        scalar, physics::FermionSpecies::Electron, physics::FermionSpecies::Proton, core::Length{1.0});
    const auto vectorPotential = physics::YukawaPotential::calculate(
        vector, physics::FermionSpecies::Electron, physics::FermionSpecies::Proton, core::Length{1.0});

    REQUIRE(scalarPotential.has_value());
    REQUIRE(vectorPotential.has_value());
    const double magnitude = physics::constants::hbarC_MeV_fm * std::exp(-1.0) /
        (4.0 * std::numbers::pi);
    CHECK_THAT(scalarPotential->potential.value(), WithinRel(-magnitude, 1e-14));
    CHECK_THAT(vectorPotential->potential.value(), WithinRel(magnitude, 1e-14));
    CHECK_THAT(scalarPotential->range.value(), WithinRel(1.0, 1e-14));
}

TEST_CASE("Yukawa calculation rejects missing couplings and unsupported spin-dependent models",
          "[physics][yukawa][errors]") {
    const physics::MediatorParameters parameters{.mass = core::Mass{10.0}};
    const physics::ScalarMediator scalar{parameters};
    const auto missing = physics::YukawaPotential::calculate(
        scalar, physics::FermionSpecies::Electron, physics::FermionSpecies::Proton, core::Length{1.0});
    REQUIRE_FALSE(missing.has_value());
    CHECK(missing.error() == physics::YukawaPotentialError::CouplingNotConfigured);

    const physics::PseudoscalarMediator pseudoscalar{parameters};
    const auto spinDependent = physics::YukawaPotential::calculate(
        pseudoscalar, physics::FermionSpecies::Electron, physics::FermionSpecies::Proton, core::Length{1.0});
    REQUIRE_FALSE(spinDependent.has_value());
    CHECK(spinDependent.error() == physics::YukawaPotentialError::SpinDependentPotentialUnsupported);

    const physics::AxialVectorMediator axial{parameters};
    const auto axialPotential = physics::YukawaPotential::calculate(
        axial, physics::FermionSpecies::Electron, physics::FermionSpecies::Proton, core::Length{1.0});
    REQUIRE_FALSE(axialPotential.has_value());
    CHECK(axialPotential.error() == physics::YukawaPotentialError::SpinDependentPotentialUnsupported);
}

TEST_CASE("Yukawa calculation validates physical inputs and numeric limits", "[physics][yukawa][validation]") {
    const physics::MediatorParameters valid{
        .mass = core::Mass{10.0},
        .electronCoupling = core::Coupling{1.0},
        .protonCoupling = core::Coupling{1.0}};
    const physics::ScalarMediator scalar{valid};
    CHECK(physics::YukawaPotential::calculate(
        scalar, physics::FermionSpecies::Electron, physics::FermionSpecies::Proton, core::Length{0.0}).error() ==
        physics::YukawaPotentialError::NonPositiveSeparation);

    const physics::ScalarMediator massless{physics::MediatorParameters{
        .mass = core::Mass{0.0}, .electronCoupling = core::Coupling{1.0}, .protonCoupling = core::Coupling{1.0}}};
    CHECK(physics::YukawaPotential::calculate(
        massless, physics::FermionSpecies::Electron, physics::FermionSpecies::Proton, core::Length{1.0}).error() ==
        physics::YukawaPotentialError::NonPositiveMass);

    const physics::ScalarMediator invalidWidth{physics::MediatorParameters{
        .mass = core::Mass{10.0}, .width = core::Energy{-1.0},
        .electronCoupling = core::Coupling{1.0}, .protonCoupling = core::Coupling{1.0}}};
    CHECK(physics::YukawaPotential::calculate(
        invalidWidth, physics::FermionSpecies::Electron, physics::FermionSpecies::Proton, core::Length{1.0}).error() ==
        physics::YukawaPotentialError::InvalidWidth);

    const physics::ScalarMediator nonFiniteCoupling{physics::MediatorParameters{
        .mass = core::Mass{10.0},
        .electronCoupling = core::Coupling{std::numeric_limits<double>::infinity()},
        .protonCoupling = core::Coupling{1.0}}};
    CHECK(physics::YukawaPotential::calculate(
        nonFiniteCoupling, physics::FermionSpecies::Electron, physics::FermionSpecies::Proton,
        core::Length{1.0}).error() == physics::YukawaPotentialError::NonFiniteInput);

    const physics::ScalarMediator overflow{physics::MediatorParameters{
        .mass = core::Mass{10.0},
        .electronCoupling = core::Coupling{1e308},
        .protonCoupling = core::Coupling{1e308}}};
    CHECK(physics::YukawaPotential::calculate(
        overflow, physics::FermionSpecies::Electron, physics::FermionSpecies::Proton,
        core::Length{1.0}).error() == physics::YukawaPotentialError::PotentialOverflow);
}

TEST_CASE("Zero coupling gives a zero potential without loss of interaction range", "[physics][yukawa]") {
    const physics::ScalarMediator scalar{physics::MediatorParameters{
        .mass = core::Mass{10.0}, .electronCoupling = core::Coupling{0.0},
        .protonCoupling = core::Coupling{1.0}}};
    const auto result = physics::YukawaPotential::calculate(
        scalar, physics::FermionSpecies::Electron, physics::FermionSpecies::Proton, core::Length{1.0});
    REQUIRE(result.has_value());
    CHECK(result->potential.value() == 0.0);
    CHECK(result->range.value() > 0.0);
}

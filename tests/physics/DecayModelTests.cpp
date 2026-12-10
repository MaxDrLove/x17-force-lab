#include "physics/Constants.h"
#include "physics/DecayModel.h"
#include "physics/Particle.h"
#include "physics/X17Model.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <cmath>
#include <limits>
#include <numbers>
#include <utility>

using Catch::Matchers::WithinAbs;
using Catch::Matchers::WithinRel;
using namespace x17;
using physics::BosonSpinParity;
using physics::DecayAngularModel;
using physics::PhysicsError;
using physics::PolarizationState;

namespace {

double betaFor(double mass) {
    const auto beta = physics::electronRestFrameBeta(core::Mass{mass});
    REQUIRE(beta.has_value());
    return *beta;
}

DecayAngularModel model(BosonSpinParity spin, PolarizationState polarization) {
    const auto created = DecayAngularModel::create(spin, polarization);
    REQUIRE(created.has_value());
    return *created;
}

} // namespace

TEST_CASE("Spin-1 polarized angular weights average to an isotropic distribution", "[physics][decay][spin]") {
    const double beta = betaFor(16.9);
    for (const auto spin : {BosonSpinParity::Vector, BosonSpinParity::AxialVector}) {
        const auto longitudinal = model(spin, PolarizationState::Longitudinal);
        const auto transverse = model(spin, PolarizationState::Transverse);
        const double reference = longitudinal.weight(0.0, beta) + 2.0 * transverse.weight(0.0, beta);
        for (double c = -1.0; c <= 1.0; c += 0.125) {
            CHECK_THAT(longitudinal.weight(c, beta) + 2.0 * transverse.weight(c, beta), WithinAbs(reference, 1e-14));
            CHECK(longitudinal.weight(c, beta) >= 0.0);
            CHECK(longitudinal.weight(c, beta) <= 1.0);
            CHECK(transverse.weight(c, beta) >= 0.0);
            CHECK(transverse.weight(c, beta) <= 1.0);
        }
    }
}

TEST_CASE("Angular weights follow the documented helicity formulas", "[physics][decay][spin]") {
    const double beta = 0.8;
    const double c = 0.3;
    CHECK_THAT(model(BosonSpinParity::Vector, PolarizationState::Longitudinal).weight(c, beta),
               WithinAbs(1.0 - beta * beta * c * c, 1e-15));
    CHECK_THAT(model(BosonSpinParity::Vector, PolarizationState::Transverse).weight(c, beta),
               WithinAbs(1.0 - 0.5 * beta * beta * (1.0 - c * c), 1e-15));
    CHECK_THAT(model(BosonSpinParity::AxialVector, PolarizationState::Longitudinal).weight(c, beta),
               WithinAbs(1.0 - c * c, 1e-15));
    CHECK_THAT(model(BosonSpinParity::AxialVector, PolarizationState::Transverse).weight(c, beta),
               WithinAbs(0.5 * (1.0 + c * c), 1e-15));
    CHECK(model(BosonSpinParity::Vector, PolarizationState::Unpolarized).isIsotropic());
    CHECK(model(BosonSpinParity::Scalar, PolarizationState::Unpolarized).weight(0.9, beta) == 1.0);
    CHECK(model(BosonSpinParity::Pseudoscalar, PolarizationState::Unpolarized).isIsotropic());
}

TEST_CASE("Spin-0 bosons reject a polarization state", "[physics][decay][spin][errors]") {
    CHECK(DecayAngularModel::create(BosonSpinParity::Scalar, PolarizationState::Longitudinal).error() ==
          PhysicsError::PolarizationNotApplicable);
    CHECK(DecayAngularModel::create(BosonSpinParity::Pseudoscalar, PolarizationState::Transverse).error() ==
          PhysicsError::PolarizationNotApplicable);
    CHECK(DecayAngularModel::create(static_cast<BosonSpinParity>(42), PolarizationState::Unpolarized).error() ==
          PhysicsError::InvalidParameter);
}

TEST_CASE("Partial widths to e+ e- follow the tree-level formulas and limits", "[physics][decay][width]") {
    const double mass = 16.9;
    const double g = 1e-3;
    const double me = physics::constants::electronMass.value();
    const double r = me * me / (mass * mass);
    const double beta = std::sqrt(1.0 - 4.0 * r);
    const double pi = std::numbers::pi;

    const auto width = [&](BosonSpinParity spin) {
        const auto value = physics::electronPairWidth(spin, core::Mass{mass}, core::Coupling{g});
        REQUIRE(value.has_value());
        return value->value();
    };
    CHECK_THAT(width(BosonSpinParity::Vector), WithinRel(g * g * mass * beta * (1.0 + 2.0 * r) / (12.0 * pi), 1e-14));
    CHECK_THAT(width(BosonSpinParity::AxialVector), WithinRel(g * g * mass * beta * beta * beta / (12.0 * pi), 1e-14));
    CHECK_THAT(width(BosonSpinParity::Scalar), WithinRel(g * g * mass * beta * beta * beta / (8.0 * pi), 1e-14));
    CHECK_THAT(width(BosonSpinParity::Pseudoscalar), WithinRel(g * g * mass * beta / (8.0 * pi), 1e-14));
    CHECK_THAT(width(BosonSpinParity::AxialVector) / width(BosonSpinParity::Vector),
               WithinRel(beta * beta / (1.0 + 2.0 * r), 1e-13));

    // m >> m_e: vector width tends to g^2 m / (12 pi).
    const auto heavy = physics::electronPairWidth(BosonSpinParity::Vector, core::Mass{1.0e6}, core::Coupling{g});
    REQUIRE(heavy.has_value());
    CHECK_THAT(heavy->value(), WithinRel(g * g * 1.0e6 / (12.0 * pi), 1e-9));

    // At threshold beta = 0: P-wave widths vanish.
    const auto atThreshold = physics::electronPairWidth(
        BosonSpinParity::Scalar, physics::constants::electronPairThreshold, core::Coupling{g});
    REQUIRE(atThreshold.has_value());
    CHECK(atThreshold->value() == 0.0);

    CHECK(physics::electronPairWidth(BosonSpinParity::Vector, core::Mass{1.0}, core::Coupling{g}).error() ==
          PhysicsError::BelowThreshold);
    CHECK(physics::electronPairWidth(BosonSpinParity::Vector, core::Mass{mass}, core::Coupling{std::numeric_limits<double>::quiet_NaN()}).error() ==
          PhysicsError::NonFiniteInput);

    const auto length = physics::properDecayLength(core::Energy{1e-6});
    REQUIRE(length.has_value());
    CHECK_THAT(length->value(), WithinRel(physics::constants::hbarC_MeV_fm / 1e-6, 1e-15));
    CHECK(physics::properDecayLength(core::Energy{0.0}).error() == PhysicsError::InvalidParameter);
}

TEST_CASE("X17 models are hypothetical, replaceable and validated", "[physics][x17model]") {
    physics::BosonParameters parameters;
    parameters.mass = core::Mass{16.9};
    parameters.electronCoupling = core::Coupling{1e-3};

    const auto expectations = {
        std::pair{BosonSpinParity::Vector, "VectorX17"},
        std::pair{BosonSpinParity::AxialVector, "AxialVectorX17"},
        std::pair{BosonSpinParity::Scalar, "ScalarX17"},
        std::pair{BosonSpinParity::Pseudoscalar, "PseudoScalarX17"},
    };
    for (const auto& [spin, name] : expectations) {
        const auto created = physics::X17Model::create(spin, parameters);
        REQUIRE(created.has_value());
        const auto& x17 = **created;
        CHECK(x17.spinParity() == spin);
        CHECK(x17.name() == name);
        CHECK(physics::BosonModel::provenance() == core::Provenance::HypotheticalParameter);
        const auto width = x17.electronPairPartialWidth();
        REQUIRE(width.has_value());
        CHECK(width->value() > 0.0);
        const auto mediator = x17.toMediator();
        REQUIRE(mediator != nullptr);
        CHECK(mediator->spin() == x17.spin());
    }

    auto invalid = parameters;
    invalid.branchingRatio = 1.5;
    CHECK(physics::X17Model::create(BosonSpinParity::Vector, invalid).error() == PhysicsError::InvalidParameter);
    invalid = parameters;
    invalid.width = core::Energy{-1.0};
    CHECK(physics::X17Model::create(BosonSpinParity::Vector, invalid).error() == PhysicsError::InvalidParameter);
    invalid = parameters;
    invalid.mass = core::Mass{0.0};
    CHECK(physics::X17Model::create(BosonSpinParity::Vector, invalid).error() == PhysicsError::NonPositiveMass);

    auto noCoupling = parameters;
    noCoupling.electronCoupling.reset();
    const auto uncoupled = physics::X17Model::create(BosonSpinParity::Scalar, noCoupling);
    REQUIRE(uncoupled.has_value());
    CHECK((*uncoupled)->electronPairPartialWidth().error() == PhysicsError::InvalidParameter);
    CHECK((*uncoupled)->angularModel(PolarizationState::Longitudinal).error() == PhysicsError::PolarizationNotApplicable);
}

TEST_CASE("Particles carry CODATA lepton masses and reject off-shell momenta", "[physics][particle]") {
    physics::Electron electron;
    physics::Positron positron;
    CHECK(electron.charge() == -1);
    CHECK(positron.charge() == 1);
    CHECK(electron.restMass() == physics::constants::electronMass);

    const auto onShell = physics::FourVector::fromMassAndMomentum(
        physics::constants::electronMass, core::Momentum{1.0}, core::Momentum{2.0}, core::Momentum{3.0});
    REQUIRE(onShell.has_value());
    CHECK(electron.setFourMomentum(*onShell).has_value());
    CHECK(electron.fourMomentum() == *onShell);

    const physics::FourVector offShell{core::Energy{10.0}, core::Momentum{0.0}, core::Momentum{0.0}, core::Momentum{1.0}};
    CHECK(positron.setFourMomentum(offShell).error() == PhysicsError::InvalidParameter);

    const auto nucleus = physics::Nucleus::create("8Be", 4, 4);
    REQUIRE(nucleus.has_value());
    CHECK(nucleus->massNumber() == 8U);
    CHECK(nucleus->charge() == 4);
    CHECK_FALSE(nucleus->restMass().has_value());
    CHECK(nucleus->name() == "8Be");
    CHECK(physics::Nucleus::create("", 0, 1).error() == PhysicsError::InvalidParameter);
    CHECK(physics::Nucleus::create("X", 1, 0, core::Mass{-1.0}).error() == PhysicsError::NonPositiveMass);
}

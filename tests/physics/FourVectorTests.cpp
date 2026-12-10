// Four-vector kinematics tests. Reference values are derived analytically in the comments.

#include "physics/Constants.h"
#include "physics/FourVector.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <cmath>
#include <random>

using namespace x17;
using namespace x17::core::literals;
using Catch::Matchers::WithinAbs;
using Catch::Matchers::WithinRel;
using physics::BoostVector;
using physics::FourVector;
using physics::PhysicsError;
using physics::Vector3;

namespace {

constexpr double kRel = 1e-12;

FourVector onShell(double m, double px, double py, double pz) {
    auto v = FourVector::fromMassAndMomentum(core::Mass{m}, core::Momentum{px}, core::Momentum{py}, core::Momentum{pz});
    REQUIRE(v.has_value());
    return *v;
}

BoostVector boost(double bx, double by, double bz) {
    auto b = BoostVector::create(Vector3{bx, by, bz});
    REQUIRE(b.has_value());
    return *b;
}

} // namespace

TEST_CASE("On-shell construction satisfies E^2 - |p|^2 = m^2", "[physics][fourvector]") {
    const auto v = onShell(0.51099895069, 1.0, -2.0, 3.0);
    // E^2 = 14 + m^2
    CHECK_THAT(v.energy().value(), WithinRel(std::sqrt(14.0 + 0.51099895069 * 0.51099895069), kRel));
    CHECK_THAT(v.invariantMassSquared(), WithinRel(0.51099895069 * 0.51099895069, 1e-10));
    const auto m = v.invariantMass();
    REQUIRE(m.has_value());
    CHECK_THAT(m->value(), WithinRel(0.51099895069, 1e-10));
}

TEST_CASE("Particle at rest has E = m, p = 0, beta = 0, gamma = 1", "[physics][fourvector]") {
    const auto v = FourVector::atRest(16.9_MeV_c2);
    REQUIRE(v.has_value());
    CHECK(v->energy() == 16.9_MeV);
    CHECK(v->momentumSquared() == 0.0);
    CHECK(*v->beta() == 0.0);
    CHECK(*v->gamma() == 1.0);
}

TEST_CASE("Velocity and Lorentz factor of a moving particle", "[physics][fourvector]") {
    // m = 1, |p| = sqrt(3)  =>  E = 2, beta = sqrt(3)/2, gamma = 2.
    const auto v = onShell(1.0, 0.0, 0.0, std::sqrt(3.0));
    CHECK_THAT(v.energy().value(), WithinRel(2.0, kRel));
    CHECK_THAT(*v.beta(), WithinRel(std::sqrt(3.0) / 2.0, kRel));
    CHECK_THAT(*v.gamma(), WithinRel(2.0, kRel));
}

TEST_CASE("Four-vector addition and subtraction are component-wise", "[physics][fourvector]") {
    const FourVector a{10_MeV, 1_MeV_c, 2_MeV_c, 3_MeV_c};
    const FourVector b{5_MeV, -1_MeV_c, 0.5_MeV_c, 4_MeV_c};
    const FourVector sum = a + b;
    CHECK(sum == FourVector{15_MeV, 0_MeV_c, 2.5_MeV_c, 7_MeV_c});
    CHECK((sum - b) == a);
}

TEST_CASE("Minkowski product uses the (+,-,-,-) metric", "[physics][fourvector]") {
    const FourVector a{10_MeV, 1_MeV_c, 2_MeV_c, 3_MeV_c};
    const FourVector b{5_MeV, -1_MeV_c, 0.5_MeV_c, 4_MeV_c};
    // 10*5 - (1*(-1) + 2*0.5 + 3*4) = 50 - 12 = 38
    CHECK(a.dot(b) == 38.0);
    CHECK(a.dot(a) == a.invariantMassSquared());
}

TEST_CASE("Boosting a particle at rest gives it velocity beta", "[physics][fourvector][boost]") {
    const auto rest = FourVector::atRest(core::Mass{2.0});
    REQUIRE(rest.has_value());
    const auto moving = rest->boosted(boost(0.0, 0.6, 0.0));
    // gamma = 1/sqrt(1-0.36) = 1.25 ; E' = gamma m = 2.5 ; p' = gamma m beta = 1.5
    CHECK_THAT(moving.energy().value(), WithinRel(2.5, kRel));
    CHECK_THAT(moving.py().value(), WithinRel(1.5, kRel));
    CHECK_THAT(moving.px().value(), WithinAbs(0.0, 1e-15));
    CHECK_THAT(moving.pz().value(), WithinAbs(0.0, 1e-15));
    CHECK_THAT(*moving.beta(), WithinRel(0.6, kRel));
}

TEST_CASE("Lorentz boosts preserve invariant mass and Minkowski products", "[physics][fourvector][boost]") {
    std::mt19937_64 rng{17};  // fixed seed: reproducible
    std::uniform_real_distribution<double> mom(-50.0, 50.0);
    std::uniform_real_distribution<double> mass(0.0, 20.0);
    std::uniform_real_distribution<double> dir(-1.0, 1.0);
    std::uniform_real_distribution<double> speed(0.0, 0.99);

    for (int i = 0; i < 1000; ++i) {
        const auto p = onShell(mass(rng), mom(rng), mom(rng), mom(rng));
        const auto q = onShell(mass(rng), mom(rng), mom(rng), mom(rng));
        Vector3 n{dir(rng), dir(rng), dir(rng)};
        if (n.norm() < 1e-3) {
            continue;
        }
        n = n / n.norm();
        const auto b = boost(n.x * speed(rng), n.y * speed(rng), n.z * speed(rng));

        const auto pb = p.boosted(b);
        const auto qb = q.boosted(b);
        const double scale = p.energy().value() * q.energy().value() * b.gamma() * b.gamma();
        CHECK_THAT(pb.invariantMassSquared() - p.invariantMassSquared(), WithinAbs(0.0, 1e-12 * scale));
        CHECK_THAT(pb.dot(qb) - p.dot(q), WithinAbs(0.0, 1e-12 * scale));
    }
}

TEST_CASE("Boost followed by the inverse boost is the identity", "[physics][fourvector][boost]") {
    const auto p = onShell(0.51099895069, 3.0, -4.0, 12.0);
    const auto b = boost(0.3, -0.5, 0.7);
    const auto back = p.boosted(b).boosted(b.inverse());
    CHECK_THAT(back.energy().value(), WithinRel(p.energy().value(), 1e-12));
    CHECK_THAT(back.px().value(), WithinRel(p.px().value(), 1e-12));
    CHECK_THAT(back.py().value(), WithinRel(p.py().value(), 1e-12));
    CHECK_THAT(back.pz().value(), WithinRel(p.pz().value(), 1e-12));
}

TEST_CASE("Boost to the rest frame of a particle", "[physics][fourvector][boost]") {
    const auto p = onShell(16.9, 5.0, -7.0, 20.0);
    const auto toRest = p.boostVector();
    REQUIRE(toRest.has_value());
    const auto rest = p.boosted(toRest->inverse());
    CHECK_THAT(rest.energy().value(), WithinRel(16.9, 1e-12));
    CHECK_THAT(rest.momentum().value(), WithinAbs(0.0, 1e-12));
}

TEST_CASE("Invalid kinematics are reported as errors", "[physics][fourvector][errors]") {
    SECTION("superluminal boost") {
        CHECK(BoostVector::create(Vector3{0.0, 0.0, 1.0}).error() == PhysicsError::SuperluminalBoost);
        CHECK(BoostVector::create(Vector3{0.8, 0.8, 0.0}).error() == PhysicsError::SuperluminalBoost);
    }
    SECTION("non-finite boost") {
        CHECK(BoostVector::create(Vector3{std::nan(""), 0.0, 0.0}).error() == PhysicsError::NonFiniteInput);
    }
    SECTION("negative mass") {
        CHECK(FourVector::atRest(core::Mass{-1.0}).error() == PhysicsError::NegativeMass);
    }
    SECTION("space-like four-vector") {
        const FourVector v{1_MeV, 2_MeV_c, 0_MeV_c, 0_MeV_c};
        CHECK(v.invariantMass().error() == PhysicsError::SpacelikeFourVector);
        CHECK(v.beta().error() == PhysicsError::SpacelikeFourVector);
    }
    SECTION("gamma of a massless four-vector") {
        const FourVector photon{5_MeV, 0_MeV_c, 0_MeV_c, 5_MeV_c};
        CHECK(photon.invariantMass().value() == 0.0_MeV_c2);
        CHECK(photon.gamma().error() == PhysicsError::MasslessGammaUndefined);
    }
    SECTION("non-positive energy") {
        const FourVector v{0_MeV, 0_MeV_c, 0_MeV_c, 0_MeV_c};
        CHECK(v.beta().error() == PhysicsError::NonPositiveEnergy);
    }
}

TEST_CASE("e+e- pair invariant mass reconstructs the parent mass", "[physics][fourvector][pair]") {
    // A parent of (hypothetical) mass M at rest decays into e+ e- back-to-back:
    // E = M/2 each, |p| = sqrt(E^2 - m_e^2). Then m_ee = M.
    const double me = physics::constants::electronMass.value();
    const double M = 16.9;
    const double p = std::sqrt(M * M / 4.0 - me * me);
    const auto ePlus = onShell(me, 0.0, 0.0, p);
    const auto eMinus = onShell(me, 0.0, 0.0, -p);

    const auto mee = physics::pairInvariantMass(ePlus, eMinus);
    REQUIRE(mee.has_value());
    CHECK_THAT(mee->value(), WithinRel(M, 1e-12));
    CHECK_THAT(mee->value(), WithinRel((ePlus + eMinus).invariantMass()->value(), 1e-12));

    // The invariant mass is the same in any frame.
    const auto b = boost(0.1, 0.2, -0.4);
    const auto meeBoosted = physics::pairInvariantMass(ePlus.boosted(b), eMinus.boosted(b));
    CHECK_THAT(meeBoosted->value(), WithinRel(M, 1e-12));
}

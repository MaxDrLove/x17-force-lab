#include "physics/Constants.h"
#include "physics/InteractionRange.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <cmath>
#include <limits>

using namespace x17;
using Catch::Matchers::WithinRel;

TEST_CASE("hbar*c matches the exact SI value", "[physics][constants]") {
    // hbar c = h c / (2 pi e) * 1e9 MeV fm = 197.32698045930246589... (computed with 40-digit decimal arithmetic).
    CHECK_THAT(physics::constants::hbarC_MeV_fm, WithinRel(197.3269804593024658909, 1e-15));
}

TEST_CASE("Yukawa interaction range lambda = hbar c / m", "[physics][range]") {
    SECTION("a mass equal to hbar c gives 1 fm") {
        const auto r = physics::interactionRange(core::Mass{physics::constants::hbarC_MeV_fm});
        REQUIRE(r.has_value());
        CHECK_THAT(r->value(), WithinRel(1.0, 1e-15));
    }
    SECTION("charged pion mass (PDG 139.57039 MeV) gives ~1.414 fm") {
        const auto r = physics::interactionRange(core::Mass{139.57039});
        REQUIRE(r.has_value());
        CHECK_THAT(r->value(), WithinRel(1.413816931079024, 1e-13));
    }
    SECTION("hypothetical 16.9 MeV mediator gives ~11.68 fm") {
        const auto r = physics::interactionRange(core::Mass{16.9});
        REQUIRE(r.has_value());
        CHECK_THAT(r->value(), WithinRel(11.67615268989955, 1e-13));
    }
    SECTION("range scales as 1/m") {
        const auto r1 = physics::interactionRange(core::Mass{10.0});
        const auto r2 = physics::interactionRange(core::Mass{20.0});
        CHECK_THAT(r1->value() / r2->value(), WithinRel(2.0, 1e-15));
    }
}

TEST_CASE("Interaction range rejects invalid masses", "[physics][range][errors]") {
    CHECK(physics::interactionRange(core::Mass{0.0}).error() == physics::PhysicsError::NonPositiveMass);
    CHECK(physics::interactionRange(core::Mass{-1.0}).error() == physics::PhysicsError::NonPositiveMass);
    CHECK(physics::interactionRange(core::Mass{std::numeric_limits<double>::quiet_NaN()}).error() == physics::PhysicsError::NonFiniteInput);
    CHECK(physics::interactionRange(core::Mass{std::numeric_limits<double>::infinity()}).error() == physics::PhysicsError::NonFiniteInput);
}

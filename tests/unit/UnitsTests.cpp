#include "core/Units.h"
#include "physics/InteractionRange.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <numbers>
#include <type_traits>

using namespace x17::core;
using namespace x17::core::literals;
using Catch::Matchers::WithinRel;

namespace {

template <typename A, typename B>
concept Addable = requires(A a, B b) { a + b; };

template <typename A, typename B>
concept Comparable = requires(A a, B b) { a < b; };

} // namespace

// Dimensional safety is enforced at compile time.
static_assert(Addable<Energy, Energy>);
static_assert(!Addable<Energy, Mass>);
static_assert(!Addable<Energy, Momentum>);
static_assert(!Addable<Length, double>);
static_assert(!Comparable<Mass, Energy>);
static_assert(!std::is_convertible_v<double, Energy>);
static_assert(!std::is_convertible_v<Energy, Mass>);
static_assert(!std::is_convertible_v<Degrees, Radians>);
static_assert(!std::is_invocable_v<decltype(&x17::physics::interactionRange), Energy>);
static_assert(std::is_invocable_v<decltype(&x17::physics::interactionRange), Mass>);
static_assert(std::is_same_v<decltype(Energy{} / Energy{}), double>);
static_assert(QuantityType<Mass>);
static_assert(!QuantityType<double>);

TEST_CASE("Quantity arithmetic stays within one dimension", "[core][units]") {
    const Energy a = 3.0_MeV;
    const Energy b = 1.5_MeV;
    CHECK((a + b).value() == 4.5);
    CHECK((a - b).value() == 1.5);
    CHECK((2.0 * a).value() == 6.0);
    CHECK((a / 2.0).value() == 1.5);
    CHECK(a / b == 2.0);
    CHECK(b < a);
}

TEST_CASE("Explicit mass-energy conversions (c = 1)", "[core][units]") {
    CHECK(restEnergy(16.9_MeV_c2) == 16.9_MeV);
    CHECK(massEquivalent(0.5_MeV) == 0.5_MeV_c2);
}

TEST_CASE("Angle conversions between degrees and radians", "[core][units]") {
    CHECK_THAT(toRadians(180_deg).value(), WithinRel(std::numbers::pi, 1e-15));
    CHECK_THAT(toDegrees(Radians{std::numbers::pi / 2.0}).value(), WithinRel(90.0, 1e-15));
    CHECK_THAT(toDegrees(toRadians(Degrees{137.0})).value(), WithinRel(137.0, 1e-15));
}

#pragma once

// Strong dimensional types for the X17 Force Lab engine.
//
// Unit convention (see docs/PHYSICS.md, "Units"):
//   * natural units with c = 1 inside the engine;
//   * energies in MeV, momenta in MeV/c, masses in MeV/c^2 (numerically all "MeV");
//   * lengths in femtometres (fm), converted from MeV^-1 with hbar*c = 197.3269804 MeV fm;
//   * angles in radians internally; degrees only for display/input;
//   * couplings are dimensionless.
//
// Each quantity is a distinct type so that an energy cannot be passed where a
// mass or a momentum is expected without an explicit, documented conversion.

#include <cmath>
#include <compare>
#include <concepts>
#include <numbers>

namespace x17::core {

template <typename Tag>
class Quantity {
public:
    using tag_type = Tag;

    constexpr Quantity() noexcept = default;
    constexpr explicit Quantity(double value) noexcept : value_(value) {}

    [[nodiscard]] constexpr double value() const noexcept { return value_; }

    constexpr Quantity& operator+=(Quantity other) noexcept { value_ += other.value_; return *this; }
    constexpr Quantity& operator-=(Quantity other) noexcept { value_ -= other.value_; return *this; }
    constexpr Quantity& operator*=(double factor) noexcept { value_ *= factor; return *this; }
    constexpr Quantity& operator/=(double divisor) noexcept { value_ /= divisor; return *this; }

    [[nodiscard]] friend constexpr Quantity operator+(Quantity a, Quantity b) noexcept { return Quantity{a.value_ + b.value_}; }
    [[nodiscard]] friend constexpr Quantity operator-(Quantity a, Quantity b) noexcept { return Quantity{a.value_ - b.value_}; }
    [[nodiscard]] friend constexpr Quantity operator-(Quantity a) noexcept { return Quantity{-a.value_}; }
    [[nodiscard]] friend constexpr Quantity operator*(Quantity a, double k) noexcept { return Quantity{a.value_ * k}; }
    [[nodiscard]] friend constexpr Quantity operator*(double k, Quantity a) noexcept { return Quantity{a.value_ * k}; }
    [[nodiscard]] friend constexpr Quantity operator/(Quantity a, double k) noexcept { return Quantity{a.value_ / k}; }
    // Ratio of two quantities of the same dimension is dimensionless.
    [[nodiscard]] friend constexpr double operator/(Quantity a, Quantity b) noexcept { return a.value_ / b.value_; }

    friend constexpr auto operator<=>(Quantity, Quantity) noexcept = default;
    friend constexpr bool operator==(Quantity, Quantity) noexcept = default;

    [[nodiscard]] bool isFinite() const noexcept { return std::isfinite(value_); }

private:
    double value_{0.0};
};

namespace tags {
struct EnergyMeV {};        // E, MeV
struct MomentumMeVc {};     // p, MeV/c
struct MassMeVc2 {};        // m, MeV/c^2
struct LengthFm {};         // r, fm
struct AngleRad {};         // radians
struct AngleDeg {};         // degrees
struct DimensionlessCoupling {};
} // namespace tags

using Energy = Quantity<tags::EnergyMeV>;
using Momentum = Quantity<tags::MomentumMeVc>;
using Mass = Quantity<tags::MassMeVc2>;
using Length = Quantity<tags::LengthFm>;
using Radians = Quantity<tags::AngleRad>;
using Degrees = Quantity<tags::AngleDeg>;
using Coupling = Quantity<tags::DimensionlessCoupling>;

template <typename T>
concept QuantityType = requires { typename T::tag_type; } && std::same_as<T, Quantity<typename T::tag_type>>;

// ---- Explicit conversions (c = 1) ----------------------------------------

/// Rest energy E0 = m c^2. With c = 1 the numerical value is unchanged (MeV/c^2 -> MeV).
[[nodiscard]] constexpr Energy restEnergy(Mass m) noexcept { return Energy{m.value()}; }

/// Mass equivalent m = E / c^2 (MeV -> MeV/c^2).
[[nodiscard]] constexpr Mass massEquivalent(Energy e) noexcept { return Mass{e.value()}; }

[[nodiscard]] constexpr Radians toRadians(Degrees d) noexcept { return Radians{d.value() * std::numbers::pi / 180.0}; }
[[nodiscard]] constexpr Degrees toDegrees(Radians r) noexcept { return Degrees{r.value() * 180.0 / std::numbers::pi}; }

namespace literals {
[[nodiscard]] constexpr Energy operator""_MeV(long double v) noexcept { return Energy{static_cast<double>(v)}; }
[[nodiscard]] constexpr Energy operator""_MeV(unsigned long long v) noexcept { return Energy{static_cast<double>(v)}; }
[[nodiscard]] constexpr Momentum operator""_MeV_c(long double v) noexcept { return Momentum{static_cast<double>(v)}; }
[[nodiscard]] constexpr Momentum operator""_MeV_c(unsigned long long v) noexcept { return Momentum{static_cast<double>(v)}; }
[[nodiscard]] constexpr Mass operator""_MeV_c2(long double v) noexcept { return Mass{static_cast<double>(v)}; }
[[nodiscard]] constexpr Mass operator""_MeV_c2(unsigned long long v) noexcept { return Mass{static_cast<double>(v)}; }
[[nodiscard]] constexpr Length operator""_fm(long double v) noexcept { return Length{static_cast<double>(v)}; }
[[nodiscard]] constexpr Length operator""_fm(unsigned long long v) noexcept { return Length{static_cast<double>(v)}; }
[[nodiscard]] constexpr Radians operator""_rad(long double v) noexcept { return Radians{static_cast<double>(v)}; }
[[nodiscard]] constexpr Degrees operator""_deg(long double v) noexcept { return Degrees{static_cast<double>(v)}; }
[[nodiscard]] constexpr Degrees operator""_deg(unsigned long long v) noexcept { return Degrees{static_cast<double>(v)}; }
} // namespace literals

} // namespace x17::core

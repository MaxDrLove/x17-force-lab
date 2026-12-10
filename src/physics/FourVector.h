#pragma once

// Relativistic four-momentum p^mu = (E, px, py, pz).
//
// Conventions (docs/PHYSICS.md, "Four-vectors"):
//   * natural units c = 1: E in MeV, p in MeV/c, m in MeV/c^2;
//   * Minkowski metric signature (+, -, -, -): p.q = E_p E_q - p_vec . q_vec;
//   * invariant mass m^2 = E^2 - |p|^2   (i.e. E^2 - |p|^2 c^2 = m^2 c^4 with c = 1);
//   * an active boost by velocity beta maps a particle at rest to one moving with beta.

#include "core/Units.h"
#include "physics/PhysicsError.h"
#include "physics/Vector3.h"

#include <expected>

namespace x17::physics {

/// Boost velocity beta = v/c (dimensionless) guaranteed to satisfy |beta| < 1.
class BoostVector {
public:
    [[nodiscard]] static std::expected<BoostVector, PhysicsError> create(const Vector3& beta) noexcept;

    [[nodiscard]] const Vector3& beta() const noexcept { return beta_; }
    [[nodiscard]] double magnitude() const noexcept { return beta_.norm(); }
    /// gamma = 1 / sqrt(1 - beta^2)
    [[nodiscard]] double gamma() const noexcept;
    [[nodiscard]] BoostVector inverse() const noexcept { return BoostVector{-beta_}; }

private:
    explicit BoostVector(const Vector3& beta) noexcept : beta_(beta) {}
    Vector3 beta_{};
};

class FourVector {
public:
    /// Default relative tolerance used to accept tiny negative m^2 caused by rounding
    /// (|m^2| <= tol * E^2 is treated as m = 0).
    static constexpr double defaultMassSquaredTolerance = 1e-10;

    constexpr FourVector() noexcept = default;
    constexpr FourVector(core::Energy e, core::Momentum px, core::Momentum py, core::Momentum pz) noexcept
        : e_(e.value()), p_{px.value(), py.value(), pz.value()} {}

    /// On-shell four-vector with E = sqrt(|p|^2 + m^2).
    [[nodiscard]] static std::expected<FourVector, PhysicsError> fromMassAndMomentum(
        core::Mass m, core::Momentum px, core::Momentum py, core::Momentum pz) noexcept;

    /// Particle of mass m at rest: (m, 0, 0, 0).
    [[nodiscard]] static std::expected<FourVector, PhysicsError> atRest(core::Mass m) noexcept;

    [[nodiscard]] constexpr core::Energy energy() const noexcept { return core::Energy{e_}; }
    [[nodiscard]] constexpr core::Momentum px() const noexcept { return core::Momentum{p_.x}; }
    [[nodiscard]] constexpr core::Momentum py() const noexcept { return core::Momentum{p_.y}; }
    [[nodiscard]] constexpr core::Momentum pz() const noexcept { return core::Momentum{p_.z}; }

    /// Three-momentum, components in MeV/c.
    [[nodiscard]] constexpr const Vector3& momentumVector() const noexcept { return p_; }
    /// |p| in MeV/c.
    [[nodiscard]] core::Momentum momentum() const noexcept { return core::Momentum{p_.norm()}; }
    /// |p|^2 in (MeV/c)^2.
    [[nodiscard]] constexpr double momentumSquared() const noexcept { return p_.norm2(); }

    /// Minkowski square p^mu p_mu = E^2 - |p|^2, in MeV^2 (equals m^2 for an on-shell particle).
    [[nodiscard]] constexpr double invariantMassSquared() const noexcept { return e_ * e_ - p_.norm2(); }

    /// Minkowski product with metric (+,-,-,-), in MeV^2.
    [[nodiscard]] constexpr double dot(const FourVector& o) const noexcept { return e_ * o.e_ - p_.dot(o.p_); }

    /// m = sqrt(E^2 - |p|^2). Fails for space-like vectors (beyond tolerance) and non-finite input.
    [[nodiscard]] std::expected<core::Mass, PhysicsError> invariantMass(
        double relativeTolerance = defaultMassSquaredTolerance) const noexcept;

    /// beta = |p| / E (speed in units of c). Requires E > 0 and a time-like or light-like vector.
    [[nodiscard]] std::expected<double, PhysicsError> beta() const noexcept;

    /// Velocity vector beta = p / E of a massive particle (|beta| < 1).
    [[nodiscard]] std::expected<BoostVector, PhysicsError> boostVector() const noexcept;

    /// gamma = E / m. Undefined for massless four-vectors.
    [[nodiscard]] std::expected<double, PhysicsError> gamma() const noexcept;

    /// Active Lorentz boost by velocity beta.
    ///   E'     = gamma (E + beta.p)
    ///   p_vec' = p_vec + [gamma^2/(gamma+1) (beta.p) + gamma E] beta
    [[nodiscard]] FourVector boosted(const BoostVector& boost) const noexcept;

    [[nodiscard]] bool isFinite() const noexcept;

    constexpr FourVector& operator+=(const FourVector& o) noexcept { e_ += o.e_; p_ = p_ + o.p_; return *this; }
    constexpr FourVector& operator-=(const FourVector& o) noexcept { e_ -= o.e_; p_ = p_ - o.p_; return *this; }
    [[nodiscard]] friend constexpr FourVector operator+(FourVector a, const FourVector& b) noexcept { return a += b; }
    [[nodiscard]] friend constexpr FourVector operator-(FourVector a, const FourVector& b) noexcept { return a -= b; }
    friend constexpr bool operator==(const FourVector&, const FourVector&) noexcept = default;

private:
    double e_{0.0};
    Vector3 p_{};
};

/// Invariant mass of a two-particle system using the explicit form
///   m12^2 = m1^2 + m2^2 + 2 (E1 E2 - p1 . p2)
/// (for e+ e- with m1 = m2 = m_e this is m_ee^2 = 2 m_e^2 + 2 (E+ E- - p+ . p-)).
[[nodiscard]] std::expected<core::Mass, PhysicsError> pairInvariantMass(
    const FourVector& a, const FourVector& b,
    double relativeTolerance = FourVector::defaultMassSquaredTolerance) noexcept;

} // namespace x17::physics

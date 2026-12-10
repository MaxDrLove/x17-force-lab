#include "physics/FourVector.h"

#include <cmath>

namespace x17::physics {

namespace {

[[nodiscard]] std::expected<core::Mass, PhysicsError> massFromSquared(double m2, double energy, double relativeTolerance) noexcept {
    if (!std::isfinite(m2) || !std::isfinite(energy)) {
        return std::unexpected(PhysicsError::NonFiniteInput);
    }
    if (m2 >= 0.0) {
        return core::Mass{std::sqrt(m2)};
    }
    // Accept rounding noise around m = 0 (e.g. photons, ultra-relativistic electrons).
    if (-m2 <= relativeTolerance * energy * energy) {
        return core::Mass{0.0};
    }
    return std::unexpected(PhysicsError::SpacelikeFourVector);
}

} // namespace

std::expected<BoostVector, PhysicsError> BoostVector::create(const Vector3& beta) noexcept {
    if (!beta.isFinite()) {
        return std::unexpected(PhysicsError::NonFiniteInput);
    }
    if (beta.norm2() >= 1.0) {
        return std::unexpected(PhysicsError::SuperluminalBoost);
    }
    return BoostVector{beta};
}

double BoostVector::gamma() const noexcept {
    return 1.0 / std::sqrt(1.0 - beta_.norm2());
}

std::expected<FourVector, PhysicsError> FourVector::fromMassAndMomentum(
    core::Mass m, core::Momentum px, core::Momentum py, core::Momentum pz) noexcept {
    const Vector3 p{px.value(), py.value(), pz.value()};
    if (!m.isFinite() || !p.isFinite()) {
        return std::unexpected(PhysicsError::NonFiniteInput);
    }
    if (m.value() < 0.0) {
        return std::unexpected(PhysicsError::NegativeMass);
    }
    const double e = std::sqrt(p.norm2() + m.value() * m.value());
    return FourVector{core::Energy{e}, px, py, pz};
}

std::expected<FourVector, PhysicsError> FourVector::atRest(core::Mass m) noexcept {
    return fromMassAndMomentum(m, core::Momentum{0.0}, core::Momentum{0.0}, core::Momentum{0.0});
}

std::expected<core::Mass, PhysicsError> FourVector::invariantMass(double relativeTolerance) const noexcept {
    if (!isFinite()) {
        return std::unexpected(PhysicsError::NonFiniteInput);
    }
    return massFromSquared(invariantMassSquared(), e_, relativeTolerance);
}

std::expected<double, PhysicsError> FourVector::beta() const noexcept {
    if (!isFinite()) {
        return std::unexpected(PhysicsError::NonFiniteInput);
    }
    if (e_ <= 0.0) {
        return std::unexpected(PhysicsError::NonPositiveEnergy);
    }
    const double b = p_.norm() / e_;
    if (b > 1.0 + defaultMassSquaredTolerance) {
        return std::unexpected(PhysicsError::SpacelikeFourVector);
    }
    return b > 1.0 ? 1.0 : b;
}

std::expected<BoostVector, PhysicsError> FourVector::boostVector() const noexcept {
    if (!isFinite()) {
        return std::unexpected(PhysicsError::NonFiniteInput);
    }
    if (e_ <= 0.0) {
        return std::unexpected(PhysicsError::NonPositiveEnergy);
    }
    return BoostVector::create(p_ / e_);
}

std::expected<double, PhysicsError> FourVector::gamma() const noexcept {
    if (!isFinite()) {
        return std::unexpected(PhysicsError::NonFiniteInput);
    }
    if (e_ <= 0.0) {
        return std::unexpected(PhysicsError::NonPositiveEnergy);
    }
    auto m = invariantMass();
    if (!m) {
        return std::unexpected(m.error());
    }
    if (m->value() == 0.0) {
        return std::unexpected(PhysicsError::MasslessGammaUndefined);
    }
    return e_ / m->value();
}

FourVector FourVector::boosted(const BoostVector& boost) const noexcept {
    const Vector3& b = boost.beta();
    const double b2 = b.norm2();
    if (b2 == 0.0) {
        return *this;
    }
    const double gamma = boost.gamma();
    const double bp = b.dot(p_);
    // (gamma - 1) / beta^2 written as gamma^2 / (gamma + 1): no cancellation for small beta.
    const double gamma2 = gamma * gamma / (gamma + 1.0);

    FourVector result;
    result.p_ = p_ + b * (gamma2 * bp + gamma * e_);
    result.e_ = gamma * (e_ + bp);
    return result;
}

bool FourVector::isFinite() const noexcept {
    return std::isfinite(e_) && p_.isFinite();
}

std::expected<core::Mass, PhysicsError> pairInvariantMass(const FourVector& a, const FourVector& b, double relativeTolerance) noexcept {
    if (!a.isFinite() || !b.isFinite()) {
        return std::unexpected(PhysicsError::NonFiniteInput);
    }
    const double m2 = a.invariantMassSquared() + b.invariantMassSquared() + 2.0 * a.dot(b);
    const double eSum = a.energy().value() + b.energy().value();
    return massFromSquared(m2, eSum, relativeTolerance);
}

} // namespace x17::physics

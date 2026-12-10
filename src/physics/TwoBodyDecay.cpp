#include "physics/TwoBodyDecay.h"

#include "physics/Constants.h"

#include <cmath>

namespace x17::physics {

namespace {

constexpr double kDirectionSquaredTolerance = 1e-12;

} // namespace

std::expected<UnitDirection3, PhysicsError> UnitDirection3::create(const Vector3& direction) noexcept {
    if (!direction.isFinite()) {
        return std::unexpected(PhysicsError::NonFiniteInput);
    }

    const double magnitudeSquared = direction.norm2();
    if (!std::isfinite(magnitudeSquared)) {
        return std::unexpected(PhysicsError::NonFiniteInput);
    }
    if (std::abs(magnitudeSquared - 1.0) > kDirectionSquaredTolerance) {
        return std::unexpected(PhysicsError::InvalidDirection);
    }
    return UnitDirection3{direction};
}

std::expected<ElectronPair, PhysicsError> TwoBodyDecay::toElectronPair(
    const FourVector& parent, const UnitDirection3& direction) noexcept {
    if (!parent.isFinite()) {
        return std::unexpected(PhysicsError::NonFiniteInput);
    }
    if (parent.energy().value() <= 0.0) {
        return std::unexpected(PhysicsError::NonPositiveEnergy);
    }

    const auto parentMass = parent.invariantMass();
    if (!parentMass) {
        return std::unexpected(parentMass.error());
    }
    if (parentMass->value() <= 0.0) {
        return std::unexpected(PhysicsError::NonPositiveMass);
    }
    if (parentMass->value() < constants::electronPairThreshold.value()) {
        return std::unexpected(PhysicsError::BelowThreshold);
    }

    const double daughterEnergy = parentMass->value() / 2.0;
    const double electronMass = constants::electronMass.value();
    const double momentumSquared = daughterEnergy * daughterEnergy - electronMass * electronMass;
    if (!std::isfinite(momentumSquared) || momentumSquared < 0.0) {
        return std::unexpected(PhysicsError::NonFiniteInput);
    }
    const double daughterMomentum = std::sqrt(momentumSquared);
    const Vector3 electronMomentum = direction.value() * daughterMomentum;

    const FourVector electronRest{
        core::Energy{daughterEnergy},
        core::Momentum{electronMomentum.x},
        core::Momentum{electronMomentum.y},
        core::Momentum{electronMomentum.z}};
    const FourVector positronRest{
        core::Energy{daughterEnergy},
        core::Momentum{-electronMomentum.x},
        core::Momentum{-electronMomentum.y},
        core::Momentum{-electronMomentum.z}};

    const auto boost = parent.boostVector();
    if (!boost) {
        return std::unexpected(boost.error());
    }

    const FourVector electron = electronRest.boosted(*boost);
    const FourVector positron = positronRest.boosted(*boost);
    if (!electron.isFinite() || !positron.isFinite()) {
        return std::unexpected(PhysicsError::NonFiniteInput);
    }

    return ElectronPair{electron, positron, parent, *parentMass};
}

} // namespace x17::physics

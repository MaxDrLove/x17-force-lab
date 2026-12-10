#include "physics/DecayModel.h"

#include "physics/Constants.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace x17::physics {

std::expected<DecayAngularModel, PhysicsError> DecayAngularModel::create(
    BosonSpinParity spinParity, PolarizationState polarization) noexcept {
    switch (spinParity) {
    case BosonSpinParity::Vector:
    case BosonSpinParity::AxialVector:
    case BosonSpinParity::Scalar:
    case BosonSpinParity::Pseudoscalar:
        break;
    default:
        return std::unexpected(PhysicsError::InvalidParameter);
    }
    switch (polarization) {
    case PolarizationState::Unpolarized:
    case PolarizationState::Longitudinal:
    case PolarizationState::Transverse:
        break;
    default:
        return std::unexpected(PhysicsError::InvalidParameter);
    }
    if (spinOf(spinParity) == 0U && polarization != PolarizationState::Unpolarized) {
        return std::unexpected(PhysicsError::PolarizationNotApplicable);
    }
    return DecayAngularModel{spinParity, polarization};
}

bool DecayAngularModel::isIsotropic() const noexcept {
    return polarization_ == PolarizationState::Unpolarized || spinOf(spinParity_) == 0U;
}

double DecayAngularModel::weight(double cosTheta, double electronBeta) const noexcept {
    if (isIsotropic()) {
        return 1.0;
    }
    const double c = std::clamp(std::isfinite(cosTheta) ? cosTheta : 0.0, -1.0, 1.0);
    const double beta = std::clamp(std::isfinite(electronBeta) ? electronBeta : 0.0, 0.0, 1.0);
    const double cos2 = c * c;
    const double sin2 = 1.0 - cos2;
    const double beta2 = beta * beta;
    if (spinParity_ == BosonSpinParity::Vector) {
        return polarization_ == PolarizationState::Longitudinal
            ? 1.0 - beta2 * cos2
            : 1.0 - 0.5 * beta2 * sin2;
    }
    return polarization_ == PolarizationState::Longitudinal ? sin2 : 0.5 * (1.0 + cos2);
}

std::expected<double, PhysicsError> electronRestFrameBeta(core::Mass parentMass) noexcept {
    const double mass = parentMass.value();
    if (!std::isfinite(mass)) {
        return std::unexpected(PhysicsError::NonFiniteInput);
    }
    if (mass <= 0.0) {
        return std::unexpected(PhysicsError::NonPositiveMass);
    }
    if (mass < constants::electronPairThreshold.value()) {
        return std::unexpected(PhysicsError::BelowThreshold);
    }
    const double ratio = constants::electronMass.value() / mass;
    return std::sqrt(std::max(0.0, 1.0 - 4.0 * ratio * ratio));
}

std::expected<core::Energy, PhysicsError> electronPairWidth(
    BosonSpinParity spinParity, core::Mass parentMass, core::Coupling electronCoupling) noexcept {
    if (!electronCoupling.isFinite()) {
        return std::unexpected(PhysicsError::NonFiniteInput);
    }
    const auto beta = electronRestFrameBeta(parentMass);
    if (!beta) {
        return std::unexpected(beta.error());
    }
    const double mass = parentMass.value();
    const double g2 = electronCoupling.value() * electronCoupling.value();
    const double ratio = constants::electronMass.value() / mass;
    const double pi = std::numbers::pi_v<double>;
    double width = 0.0;
    switch (spinParity) {
    case BosonSpinParity::Vector:
        width = g2 * mass * *beta * (1.0 + 2.0 * ratio * ratio) / (12.0 * pi);
        break;
    case BosonSpinParity::AxialVector:
        width = g2 * mass * *beta * *beta * *beta / (12.0 * pi);
        break;
    case BosonSpinParity::Scalar:
        width = g2 * mass * *beta * *beta * *beta / (8.0 * pi);
        break;
    case BosonSpinParity::Pseudoscalar:
        width = g2 * mass * *beta / (8.0 * pi);
        break;
    default:
        return std::unexpected(PhysicsError::InvalidParameter);
    }
    if (!std::isfinite(width)) {
        return std::unexpected(PhysicsError::NonFiniteInput);
    }
    return core::Energy{width};
}

std::expected<core::Length, PhysicsError> properDecayLength(core::Energy totalWidth) noexcept {
    if (!totalWidth.isFinite()) {
        return std::unexpected(PhysicsError::NonFiniteInput);
    }
    if (totalWidth.value() <= 0.0) {
        return std::unexpected(PhysicsError::InvalidParameter);
    }
    const double length = constants::hbarC_MeV_fm / totalWidth.value();
    if (!std::isfinite(length)) {
        return std::unexpected(PhysicsError::NonFiniteInput);
    }
    return core::Length{length};
}

} // namespace x17::physics

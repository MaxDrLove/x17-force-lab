#include "physics/YukawaPotential.h"

#include "physics/Constants.h"
#include "physics/InteractionRange.h"

#include <cmath>
#include <limits>
#include <numbers>
#include <optional>

namespace x17::physics {

namespace {

[[nodiscard]] std::optional<core::Coupling> couplingFor(
    const MediatorParameters& parameters, FermionSpecies species) noexcept {
    switch (species) {
    case FermionSpecies::Electron: return parameters.electronCoupling;
    case FermionSpecies::Proton: return parameters.protonCoupling;
    case FermionSpecies::Neutron: return parameters.neutronCoupling;
    }
    return std::nullopt;
}

[[nodiscard]] bool isKnownSpecies(FermionSpecies species) noexcept {
    switch (species) {
    case FermionSpecies::Electron:
    case FermionSpecies::Proton:
    case FermionSpecies::Neutron:
        return true;
    }
    return false;
}

} // namespace

std::expected<YukawaPotentialResult, YukawaPotentialError> YukawaPotential::calculate(
    const ForceMediator& mediator,
    FermionSpecies source,
    FermionSpecies testParticle,
    core::Length separation) noexcept {
    const auto& parameters = mediator.parameters();
    if (!isKnownSpecies(source) || !isKnownSpecies(testParticle)) {
        return std::unexpected(YukawaPotentialError::UnknownParticleSpecies);
    }
    if (!parameters.mass.isFinite() || !separation.isFinite() ||
        (parameters.width && !parameters.width->isFinite())) {
        return std::unexpected(YukawaPotentialError::NonFiniteInput);
    }
    if (parameters.mass.value() <= 0.0) {
        return std::unexpected(YukawaPotentialError::NonPositiveMass);
    }
    if (parameters.width && parameters.width->value() < 0.0) {
        return std::unexpected(YukawaPotentialError::InvalidWidth);
    }
    if (separation.value() <= 0.0) {
        return std::unexpected(YukawaPotentialError::NonPositiveSeparation);
    }

    const auto sign = mediator.centralPotentialSign();
    if (!sign) {
        return std::unexpected(YukawaPotentialError::SpinDependentPotentialUnsupported);
    }
    if (*sign != -1.0 && *sign != 1.0) {
        return std::unexpected(YukawaPotentialError::InvalidMediatorSign);
    }

    const auto sourceCoupling = couplingFor(parameters, source);
    const auto testCoupling = couplingFor(parameters, testParticle);
    if (!sourceCoupling || !testCoupling) {
        return std::unexpected(YukawaPotentialError::CouplingNotConfigured);
    }
    if (!sourceCoupling->isFinite() || !testCoupling->isFinite()) {
        return std::unexpected(YukawaPotentialError::NonFiniteInput);
    }

    const auto range = interactionRange(parameters.mass);
    if (!range) {
        return std::unexpected(YukawaPotentialError::NonPositiveMass);
    }
    if (!range->isFinite() || range->value() <= 0.0) {
        return std::unexpected(YukawaPotentialError::RangeOverflow);
    }

    const double gSource = sourceCoupling->value();
    const double gTest = testCoupling->value();
    if (gSource == 0.0 || gTest == 0.0) {
        return YukawaPotentialResult{core::Energy{0.0}, *range};
    }

    const double exponent = -separation.value() / range->value();
    const double logMagnitude = std::log(std::abs(gSource)) + std::log(std::abs(gTest)) -
        std::log(4.0 * std::numbers::pi) + std::log(constants::hbarC_MeV_fm) -
        std::log(separation.value()) + exponent;
    if (std::isnan(logMagnitude) || logMagnitude > std::log(std::numeric_limits<double>::max())) {
        return std::unexpected(YukawaPotentialError::PotentialOverflow);
    }
    const double magnitude = std::exp(logMagnitude);
    if (!std::isfinite(magnitude)) {
        return std::unexpected(YukawaPotentialError::PotentialOverflow);
    }
    const bool negative = (*sign < 0.0) != (std::signbit(gSource) != std::signbit(gTest));
    const double potential = negative ? -magnitude : magnitude;
    return YukawaPotentialResult{core::Energy{potential}, *range};
}

} // namespace x17::physics

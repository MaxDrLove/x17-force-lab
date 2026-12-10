#pragma once

#include "physics/ForceMediator.h"

#include <expected>
#include <string_view>

namespace x17::physics {

enum class YukawaPotentialError {
    UnknownMediatorType,
    UnknownParticleSpecies,
    NonFiniteInput,
    NonPositiveMass,
    InvalidWidth,
    NonPositiveSeparation,
    CouplingNotConfigured,
    InvalidMediatorSign,
    SpinDependentPotentialUnsupported,
    RangeOverflow,
    PotentialOverflow,
};

[[nodiscard]] constexpr std::string_view describe(YukawaPotentialError error) noexcept {
    switch (error) {
    case YukawaPotentialError::UnknownMediatorType: return "Unknown mediator type.";
    case YukawaPotentialError::UnknownParticleSpecies: return "Unknown source or test particle species.";
    case YukawaPotentialError::NonFiniteInput: return "Potential inputs must be finite.";
    case YukawaPotentialError::NonPositiveMass: return "Mediator mass must be strictly positive.";
    case YukawaPotentialError::InvalidWidth: return "Mediator width must be finite and non-negative.";
    case YukawaPotentialError::NonPositiveSeparation: return "Particle separation must be strictly positive.";
    case YukawaPotentialError::CouplingNotConfigured: return "The selected mediator coupling is not configured.";
    case YukawaPotentialError::InvalidMediatorSign: return "The mediator central-potential sign must be +1 or -1.";
    case YukawaPotentialError::SpinDependentPotentialUnsupported:
        return "Pseudoscalar and axial-vector exchange require spin-dependent potentials, which are not implemented.";
    case YukawaPotentialError::RangeOverflow: return "The interaction range exceeds the supported numeric range.";
    case YukawaPotentialError::PotentialOverflow: return "The Yukawa potential exceeds the supported numeric range.";
    }
    return "Unknown Yukawa potential error.";
}

struct YukawaPotentialResult {
    core::Energy potential;
    core::Length range;
};

class YukawaPotential {
public:
    [[nodiscard]] static std::expected<YukawaPotentialResult, YukawaPotentialError> calculate(
        const ForceMediator& mediator,
        FermionSpecies source,
        FermionSpecies testParticle,
        core::Length separation) noexcept;
};

} // namespace x17::physics

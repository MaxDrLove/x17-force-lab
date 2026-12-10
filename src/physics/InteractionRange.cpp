#include "physics/InteractionRange.h"

#include "physics/Constants.h"

namespace x17::physics {

std::expected<core::Length, PhysicsError> interactionRange(core::Mass mediatorMass) noexcept {
    if (!mediatorMass.isFinite()) {
        return std::unexpected(PhysicsError::NonFiniteInput);
    }
    if (mediatorMass.value() <= 0.0) {
        return std::unexpected(PhysicsError::NonPositiveMass);
    }
    return core::Length{constants::hbarC_MeV_fm / core::restEnergy(mediatorMass).value()};
}

} // namespace x17::physics

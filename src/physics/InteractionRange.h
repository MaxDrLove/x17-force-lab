#pragma once

#include "core/Units.h"
#include "physics/PhysicsError.h"

#include <expected>

namespace x17::physics {

/// Range of a Yukawa interaction mediated by a boson of mass m:
///   lambda = hbar c / (m c^2)      [fm]   (reduced Compton wavelength of the mediator)
/// with hbar c = 197.32698... MeV fm (exact SI value) and m c^2 in MeV.
/// Requires a finite, strictly positive mass.
[[nodiscard]] std::expected<core::Length, PhysicsError> interactionRange(core::Mass mediatorMass) noexcept;

} // namespace x17::physics

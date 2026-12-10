#pragma once

#include <string_view>

namespace x17::physics {

/// Failure modes of physics and simulation computations. Returned through std::expected;
/// exceptions are never used for these expected, data-dependent conditions.
enum class PhysicsError {
    NonFiniteInput,           // NaN or infinity among the inputs
    NegativeMass,             // a mass parameter is < 0
    NonPositiveEnergy,        // E <= 0 where a physical particle is required
    SpacelikeFourVector,      // E^2 - |p|^2 < 0 beyond numerical tolerance
    MasslessGammaUndefined,   // gamma = E/m undefined for m = 0
    SuperluminalBoost,        // |beta| >= 1
    NonPositiveMass,          // mass must be strictly positive (e.g. interaction range)
    BelowThreshold,           // parent mass is below the requested decay threshold
    InvalidDirection,         // direction vector is not finite and unit length
    InvalidSimulationOptions, // event count or worker count is zero
    InvalidParameter,         // a model parameter is outside its documented domain
    PolarizationNotApplicable, // a spin-0 boson cannot carry a spin-1 polarization state
    InvalidDetectorModel,     // detector resolution, acceptance or efficiency is outside its domain
};

[[nodiscard]] constexpr std::string_view describe(PhysicsError e) noexcept {
    switch (e) {
    case PhysicsError::NonFiniteInput: return "Input contains NaN or infinity.";
    case PhysicsError::NegativeMass: return "Mass must not be negative.";
    case PhysicsError::NonPositiveEnergy: return "Energy must be strictly positive for a physical particle.";
    case PhysicsError::SpacelikeFourVector: return "Four-vector is space-like (E^2 < |p|^2); invariant mass is not real.";
    case PhysicsError::MasslessGammaUndefined: return "Lorentz factor gamma = E/m is undefined for a massless four-vector.";
    case PhysicsError::SuperluminalBoost: return "Boost velocity must satisfy |beta| < 1.";
    case PhysicsError::NonPositiveMass: return "Mass must be strictly positive.";
    case PhysicsError::BelowThreshold: return "Parent mass is below the decay threshold.";
    case PhysicsError::InvalidDirection: return "Direction must be a finite unit vector.";
    case PhysicsError::InvalidSimulationOptions: return "Simulation event count and thread count must be positive.";
    case PhysicsError::InvalidParameter: return "A model parameter is outside its documented domain.";
    case PhysicsError::PolarizationNotApplicable: return "Spin-0 bosons have no polarization; use Unpolarized.";
    case PhysicsError::InvalidDetectorModel: return "Detector resolution, acceptance, efficiency or threshold is outside its allowed range.";
    }
    return "Unknown physics error.";
}

} // namespace x17::physics

#pragma once

// User-configured Monte Carlo settings of the Event Simulator (persisted in .x17project).
// The defaults reproduce the original truth-level isotropic run: parent at rest, no detector.

#include "models/X17Hypothesis.h"
#include "physics/DecayModel.h"
#include "simulation/DetectorModel.h"
#include "simulation/MonteCarloEngine.h"

#include <optional>

namespace x17::models {

struct SimulationSettings {
    simulation::AngularSampling angularSampling{simulation::AngularSampling::IsotropicPhaseSpaceApproximation};
    physics::PolarizationState polarization{physics::PolarizationState::Unpolarized};
    /// Parent kinetic energy T in the lab (MeV); a user assumption, 0 = decay at rest.
    double parentKineticEnergyMeV{0.0};
    simulation::ParentDirectionMode parentDirection{simulation::ParentDirectionMode::AsGiven};
    /// Parametric detector response; std::nullopt keeps the run at truth level.
    std::optional<simulation::DetectorParameters> detector;
};

[[nodiscard]] constexpr physics::BosonSpinParity toPhysics(SpinParity value) noexcept {
    switch (value) {
    case SpinParity::Vector: return physics::BosonSpinParity::Vector;
    case SpinParity::AxialVector: return physics::BosonSpinParity::AxialVector;
    case SpinParity::Scalar: return physics::BosonSpinParity::Scalar;
    case SpinParity::Pseudoscalar: return physics::BosonSpinParity::Pseudoscalar;
    }
    return physics::BosonSpinParity::Vector;
}

} // namespace x17::models

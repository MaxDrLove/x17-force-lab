#pragma once

// Experiment: the reaction producing the boson, the boson model, the detector and the
// run configuration, converted into Monte Carlo options. Reaction kinematics are
// user-supplied; no nuclear data is filled in by the software.

#include "core/Units.h"
#include "physics/X17Model.h"
#include "simulation/DetectorModel.h"
#include "simulation/MonteCarloEngine.h"

#include <cstddef>
#include <cstdint>
#include <expected>
#include <memory>
#include <string>

namespace x17::simulation {

/// Boson production kinematics. The parent kinetic energy T is a user assumption
/// (0 = decay at rest); the parent moves along lab +z or along an isotropic lab direction.
struct Reaction {
    std::string label{"X -> e+ e- (parent kinematics supplied by the user)"};
    core::Energy parentKineticEnergy{0.0};
    ParentDirectionMode direction{ParentDirectionMode::AsGiven};
};

struct Experiment {
    std::string name;
    Reaction reaction;
    std::shared_ptr<const physics::BosonModel> model;
    physics::PolarizationState polarization{physics::PolarizationState::Unpolarized};
    AngularSampling angularSampling{AngularSampling::SpinPolarizationModel};
    std::shared_ptr<const DetectorResponse> detector;
    std::size_t numberOfEvents{};
    std::uint64_t randomSeed{};
};

/// Parent four-momentum (m + T, 0, 0, sqrt((m + T)^2 - m^2)) for mass m and kinetic energy T >= 0.
[[nodiscard]] std::expected<physics::FourVector, physics::PhysicsError> parentFourMomentum(
    core::Mass mass, core::Energy kineticEnergy) noexcept;

[[nodiscard]] std::expected<MonteCarloOptions, physics::PhysicsError> toMonteCarloOptions(
    const Experiment& experiment, std::size_t threadCount);

} // namespace x17::simulation

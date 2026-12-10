#include "simulation/Experiment.h"

#include <cmath>

namespace x17::simulation {

std::expected<physics::FourVector, physics::PhysicsError> parentFourMomentum(
    core::Mass mass, core::Energy kineticEnergy) noexcept {
    if (!mass.isFinite() || !kineticEnergy.isFinite()) {
        return std::unexpected(physics::PhysicsError::NonFiniteInput);
    }
    if (mass.value() <= 0.0) {
        return std::unexpected(physics::PhysicsError::NonPositiveMass);
    }
    if (kineticEnergy.value() < 0.0) {
        return std::unexpected(physics::PhysicsError::InvalidParameter);
    }
    if (kineticEnergy.value() == 0.0) {
        return physics::FourVector::atRest(mass);
    }
    const double energy = mass.value() + kineticEnergy.value();
    // p^2 = (m + T)^2 - m^2 = T (T + 2 m), written to avoid cancellation for small T.
    const double momentum = std::sqrt(kineticEnergy.value() * (kineticEnergy.value() + 2.0 * mass.value()));
    if (!std::isfinite(energy) || !std::isfinite(momentum)) {
        return std::unexpected(physics::PhysicsError::NonFiniteInput);
    }
    return physics::FourVector{core::Energy{energy}, core::Momentum{0.0}, core::Momentum{0.0}, core::Momentum{momentum}};
}

std::expected<MonteCarloOptions, physics::PhysicsError> toMonteCarloOptions(
    const Experiment& experiment, std::size_t threadCount) {
    if (!experiment.model) {
        return std::unexpected(physics::PhysicsError::InvalidParameter);
    }
    const auto parent = parentFourMomentum(experiment.model->parameters().mass, experiment.reaction.parentKineticEnergy);
    if (!parent) {
        return std::unexpected(parent.error());
    }
    MonteCarloOptions options;
    options.parent = *parent;
    options.numberOfEvents = experiment.numberOfEvents;
    options.randomSeed = experiment.randomSeed;
    options.threadCount = threadCount;
    options.angularSampling = experiment.angularSampling;
    options.spinParity = experiment.model->spinParity();
    options.polarization = experiment.polarization;
    options.parentDirection = experiment.reaction.direction;
    options.detector = experiment.detector;
    return options;
}

} // namespace x17::simulation

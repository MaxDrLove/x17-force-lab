#pragma once

// Extracts one kinematic observable per event from a Monte Carlo result, at truth level
// (every generated event) or at detector level (reconstructed events only). Used by the
// Event Simulator charts; no value is interpolated, filled or invented.

#include "simulation/MonteCarloEngine.h"

#include <expected>
#include <string_view>
#include <vector>

namespace x17::simulation {

enum class EventObservable {
    ElectronPolarCosine,  // p_z / |p| of the electron in the lab
    InvariantMass,        // m_ee (MeV/c^2)
    OpeningAngleDeg,      // lab opening angle between e- and e+ (degrees, [0, 180])
    ElectronEnergy,       // E- (MeV)
    PositronEnergy,       // E+ (MeV)
    EnergySum,            // E- + E+ (MeV)
    EnergyAsymmetry,      // (E- - E+) / (E- + E+)
    MomentumImbalance,    // |p- + p+ - p_X| (MeV/c)
    RestFrameCosTheta,    // generated electron cos(theta*) in the parent rest frame (truth only)
};

enum class EventLevel {
    Truth,
    /// Detector-level kinematics of reconstructed events. RestFrameCosTheta has no
    /// detector-level counterpart: the truth value of each reconstructed event is returned.
    Detector,
};

[[nodiscard]] constexpr std::string_view displayName(EventLevel level) noexcept {
    return level == EventLevel::Truth ? "Truth level" : "Detector level";
}

/// One value per selected event, in event order. Detector level returns an empty vector
/// when the run has no detector response or no reconstructed event. Fails with
/// InvalidDirection when the electron polar cosine is undefined (|p| = 0).
[[nodiscard]] std::expected<std::vector<double>, physics::PhysicsError> eventObservableValues(
    const MonteCarloResult& result, EventObservable observable, EventLevel level);

} // namespace x17::simulation

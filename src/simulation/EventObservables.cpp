#include "simulation/EventObservables.h"

#include <algorithm>
#include <numbers>

namespace x17::simulation {

std::expected<std::vector<double>, physics::PhysicsError> eventObservableValues(
    const MonteCarloResult& result, EventObservable observable, EventLevel level) {
    const bool detector = level == EventLevel::Detector;
    std::vector<double> values;
    values.reserve(detector ? result.reconstructedEvents() : result.events.size());
    for (const auto& event : result.events) {
        if (detector && !event.isReconstructed()) {
            continue;
        }
        const auto& electron = detector ? event.detectedElectron : event.electron;
        const auto& positron = detector ? event.detectedPositron : event.positron;
        switch (observable) {
        case EventObservable::ElectronPolarCosine: {
            const double momentum = electron.momentumVector().norm();
            if (!(momentum > 0.0)) {
                return std::unexpected(physics::PhysicsError::InvalidDirection);
            }
            values.push_back(std::clamp(electron.pz().value() / momentum, -1.0, 1.0));
            continue;
        }
        case EventObservable::RestFrameCosTheta:
            values.push_back(event.restFrameCosTheta);
            continue;
        case EventObservable::InvariantMass:
            if (!detector) {
                values.push_back(event.reconstructedMass.value());
                continue;
            }
            break;
        default:
            break;
        }
        const auto pair = computePairObservables(electron, positron, event.parent);
        if (!pair) {
            return std::unexpected(pair.error());
        }
        switch (observable) {
        case EventObservable::InvariantMass: values.push_back(pair->invariantMass.value()); break;
        case EventObservable::OpeningAngleDeg:
            values.push_back(std::clamp(pair->openingAngleRad * 180.0 / std::numbers::pi, 0.0, 180.0));
            break;
        case EventObservable::ElectronEnergy: values.push_back(pair->electronEnergy.value()); break;
        case EventObservable::PositronEnergy: values.push_back(pair->positronEnergy.value()); break;
        case EventObservable::EnergySum: values.push_back(pair->energySum.value()); break;
        case EventObservable::EnergyAsymmetry: values.push_back(pair->energyAsymmetry); break;
        case EventObservable::MomentumImbalance: values.push_back(pair->momentumImbalance.value()); break;
        case EventObservable::ElectronPolarCosine:
        case EventObservable::RestFrameCosTheta:
            break;
        }
    }
    return values;
}

} // namespace x17::simulation

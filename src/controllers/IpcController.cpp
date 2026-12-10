#include "controllers/IpcController.h"

namespace x17::controllers {

std::expected<physics::IpcResult, physics::IpcError> IpcController::calculate(
    const IpcInput& input) const {
    return physics::IPCModel::calculate(physics::IpcOptions{
        .multipolarity = input.multipolarity,
        .transitionEnergy = core::Energy{input.transitionEnergyMeV},
        .finalNucleusMass = core::Mass{input.finalNucleusMassMeVc2},
        .chargeRadius = core::Length{input.chargeRadiusFm},
        .reducedTransitionAmplitude = input.reducedTransitionAmplitude,
        .detectorAcceptance = input.detectorAcceptance,
        .binCount = input.binCount});
}

} // namespace x17::controllers

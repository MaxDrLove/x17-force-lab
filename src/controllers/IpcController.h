#pragma once

#include "physics/IPCModel.h"

#include <cstddef>
#include <expected>

namespace x17::controllers {

/// View-facing IPC inputs in the UI's documented units.
struct IpcInput {
    physics::IpcMultipolarity multipolarity{physics::IpcMultipolarity::E0};
    double transitionEnergyMeV{17.0};
    double finalNucleusMassMeVc2{12000.0};
    double chargeRadiusFm{3.0};
    double reducedTransitionAmplitude{1.0};
    double detectorAcceptance{1.0};
    std::size_t binCount{100};
};

/// Adapts view input to the replaceable physics model; no WinUI dependency.
class IpcController {
public:
    [[nodiscard]] std::expected<physics::IpcResult, physics::IpcError> calculate(
        const IpcInput& input) const;
};

} // namespace x17::controllers

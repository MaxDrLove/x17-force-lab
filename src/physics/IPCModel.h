#pragma once

#include "core/Units.h"

#include <cstddef>
#include <expected>
#include <vector>

namespace x17::physics {

enum class IpcMultipolarity {
    E0,
    E1,
    M1,
};

enum class IpcError {
    InvalidMultipolarity,
    InvalidTransitionEnergy,
    BelowThreshold,
    InvalidNucleusMass,
    InvalidNuclearRadius,
    InvalidTransitionAmplitude,
    InvalidDetectorAcceptance,
    InvalidBinCount,
    NonFiniteResult,
};

[[nodiscard]] constexpr const char* describe(IpcError error) noexcept {
    switch (error) {
    case IpcError::InvalidMultipolarity: return "Select E0, E1 or M1 multipolarity.";
    case IpcError::InvalidTransitionEnergy: return "Transition energy must be finite and positive.";
    case IpcError::BelowThreshold: return "Transition energy must exceed the electron-pair threshold.";
    case IpcError::InvalidNucleusMass: return "Final-state nuclear mass must be finite and positive.";
    case IpcError::InvalidNuclearRadius: return "Nuclear radius must be finite and positive.";
    case IpcError::InvalidTransitionAmplitude: return "Reduced transition amplitude must be finite and non-negative.";
    case IpcError::InvalidDetectorAcceptance: return "Detector acceptance must be finite and between zero and one.";
    case IpcError::InvalidBinCount: return "Spectrum bin count must be between 1 and 4096.";
    case IpcError::NonFiniteResult: return "The approximate IPC calculation produced a non-finite value.";
    }
    return "Unknown IPC model error.";
}

struct IpcOptions {
    IpcMultipolarity multipolarity{IpcMultipolarity::E0};
    core::Energy transitionEnergy{17.0};
    core::Mass finalNucleusMass{12000.0};
    core::Length chargeRadius{3.0};
    double reducedTransitionAmplitude{1.0};
    double detectorAcceptance{1.0};
    std::size_t binCount{100};
};

struct IpcSpectrumBin {
    core::Mass pairInvariantMass;
    double producedDensityPerMeV{};
    double acceptedDensityPerMeV{};
    friend bool operator==(const IpcSpectrumBin&, const IpcSpectrumBin&) = default;
};

struct IpcResult {
    IpcMultipolarity multipolarity{IpcMultipolarity::E0};
    core::Energy transitionEnergy;
    core::Mass finalNucleusMass;
    core::Length chargeRadius;
    double detectorAcceptance{};
    double producedRelativeYield{};
    double acceptedRelativeYield{};
    std::vector<IpcSpectrumBin> spectrum;
};

/// A replaceable, explicitly parametric internal-pair-creation prototype.
/// Its relative spectrum is not an absolute conversion coefficient or a validated nuclear prediction.
class IPCModel {
public:
    [[nodiscard]] static std::expected<IpcResult, IpcError> calculate(
        const IpcOptions& options);
};

} // namespace x17::physics

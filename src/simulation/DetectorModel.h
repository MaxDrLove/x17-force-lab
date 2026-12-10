#pragma once

// Parametric detector response applied to truth-level e+ e- pairs
// (docs/PHYSICS.md, "Detector simulation").
//
// Pipeline per lepton: truth -> smearing (direction, energy) -> acceptance (polar window,
// dead regions) -> kinetic-energy threshold -> efficiency. An event is reconstructed only
// when both leptons survive. This is a simplified parametric model, not a transport code:
// no material, multiple scattering, bremsstrahlung or field map is simulated.
//
// DetectorResponse is the extension point for a future Geant4-based implementation.
// No Geant4 response is implemented or emulated.

#include "core/Units.h"
#include "physics/FourVector.h"
#include "physics/PhysicsError.h"

#include <cstddef>
#include <cstdint>
#include <expected>
#include <memory>
#include <random>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace x17::simulation {

/// Region of the detector without sensitivity, defined in the lab frame by a polar-angle
/// interval [thetaMin, thetaMax] and an azimuthal interval [phiMin, phiMax] (radians,
/// phi in [-pi, pi]). A lepton whose smeared direction lies inside is lost.
struct DeadRegion {
    double thetaMinRad{0.0};
    double thetaMaxRad{0.0};
    double phiMinRad{-3.141592653589793};
    double phiMaxRad{3.141592653589793};
};

struct DetectorParameters {
    /// Gaussian width sigma (rad) of the angular deflection in each of two orthogonal
    /// directions; the deflection angle follows a Rayleigh law of parameter sigma.
    double angularResolutionRad{0.0};
    /// Relative Gaussian energy resolution sigma_E / E (dimensionless).
    double relativeEnergyResolution{0.0};
    /// Polar acceptance window [min, max] around the lab +z axis (radians).
    double acceptanceMinPolarRad{0.0};
    double acceptanceMaxPolarRad{3.141592653589793};
    /// Per-lepton detection efficiency in [0, 1].
    double efficiency{1.0};
    std::vector<DeadRegion> deadRegions;
    /// Minimum reconstructed kinetic energy E - m_e per lepton (MeV).
    core::Energy kineticEnergyThreshold{0.0};
};

/// Why a truth event was not reconstructed. The first failure, electron before positron,
/// in pipeline order is reported.
enum class DetectorOutcome {
    Reconstructed,
    UnphysicalSmearedEnergy,
    OutsideAcceptance,
    DeadRegion,
    BelowEnergyThreshold,
    NotDetected,
};

inline constexpr std::size_t detectorOutcomeCount = 6;

[[nodiscard]] constexpr std::string_view displayName(DetectorOutcome outcome) noexcept {
    switch (outcome) {
    case DetectorOutcome::Reconstructed: return "Reconstructed";
    case DetectorOutcome::UnphysicalSmearedEnergy: return "Smeared energy below m_e";
    case DetectorOutcome::OutsideAcceptance: return "Outside acceptance";
    case DetectorOutcome::DeadRegion: return "Dead region";
    case DetectorOutcome::BelowEnergyThreshold: return "Below energy threshold";
    case DetectorOutcome::NotDetected: return "Lost to efficiency";
    }
    return "Unknown";
}

struct DetectedPair {
    DetectorOutcome outcome{DetectorOutcome::Reconstructed};
    physics::FourVector electron;
    physics::FourVector positron;
};

/// Interface of a detector response. Implementations must be thread-safe for concurrent
/// const calls; all randomness must come from the supplied generator so that results are
/// reproducible from the run seed.
class DetectorResponse {
public:
    virtual ~DetectorResponse() = default;
    [[nodiscard]] virtual std::string_view name() const noexcept = 0;
    [[nodiscard]] virtual std::string describe() const = 0;
    [[nodiscard]] virtual DetectedPair process(
        const physics::FourVector& electron, const physics::FourVector& positron,
        std::mt19937_64& generator) const = 0;
};

class DetectorModel final : public DetectorResponse {
public:
    [[nodiscard]] static std::expected<DetectorModel, physics::PhysicsError> create(DetectorParameters parameters);

    [[nodiscard]] const DetectorParameters& parameters() const noexcept { return parameters_; }
    [[nodiscard]] std::string_view name() const noexcept override { return "Parametric detector (simplified)"; }
    [[nodiscard]] std::string describe() const override;
    [[nodiscard]] DetectedPair process(
        const physics::FourVector& electron, const physics::FourVector& positron,
        std::mt19937_64& generator) const override;

    /// Reconstructed when the lab direction lies in the polar acceptance window and outside every dead region.
    [[nodiscard]] DetectorOutcome geometricOutcome(const physics::Vector3& direction) const noexcept;

private:
    explicit DetectorModel(DetectorParameters parameters) noexcept : parameters_(std::move(parameters)) {}

    DetectorParameters parameters_;
};

} // namespace x17::simulation

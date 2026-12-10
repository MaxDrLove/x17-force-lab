#pragma once

#include "core/Provenance.h"
#include "physics/DecayModel.h"
#include "physics/FourVector.h"
#include "physics/TwoBodyDecay.h"
#include "simulation/DetectorModel.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <functional>
#include <memory>
#include <optional>
#include <stop_token>
#include <string>
#include <vector>

namespace x17::simulation {

enum class AngularSampling {
    /// Uniform rest-frame electron direction (phase space without spin correlations).
    IsotropicPhaseSpaceApproximation,
    /// Rest-frame direction drawn from DecayAngularModel::weight by acceptance-rejection.
    SpinPolarizationModel,
};

enum class ParentDirectionMode {
    /// The parent four-momentum is used as given.
    AsGiven,
    /// The parent three-momentum keeps its magnitude but its lab direction is drawn
    /// uniformly on the sphere for each event.
    IsotropicInLab,
};

enum class MonteCarloStatus {
    Completed,
    Cancelled,
};

struct MonteCarloOptions {
    physics::FourVector parent;
    std::size_t numberOfEvents{};
    std::uint64_t randomSeed{};
    std::size_t threadCount{1};
    AngularSampling angularSampling{AngularSampling::IsotropicPhaseSpaceApproximation};
    physics::BosonSpinParity spinParity{physics::BosonSpinParity::Vector};
    physics::PolarizationState polarization{physics::PolarizationState::Unpolarized};
    ParentDirectionMode parentDirection{ParentDirectionMode::AsGiven};
    /// Optional detector response; the truth stream is identical with or without it.
    std::shared_ptr<const DetectorResponse> detector;
};

/// Kinematic observables of an e+ e- pair (natural units, MeV).
struct PairObservables {
    core::Mass invariantMass;            // m_ee^2 = 2 m_e^2 + 2 (E+ E- - p+ . p-) for on-shell leptons
    double openingAngleRad{};            // angle between p- and p+ in the lab
    core::Energy electronEnergy;
    core::Energy positronEnergy;
    core::Energy energySum;              // E- + E+
    double energyAsymmetry{};            // (E- - E+) / (E- + E+)
    core::Momentum momentumImbalance;    // |p- + p+ - p_X|; zero at truth level
};

/// Computes the pair observables. The invariant mass uses physics::pairInvariantMass.
[[nodiscard]] std::expected<PairObservables, physics::PhysicsError> computePairObservables(
    const physics::FourVector& electron, const physics::FourVector& positron,
    const physics::FourVector& parent) noexcept;

struct MonteCarloEvent {
    std::uint64_t eventIndex{};
    physics::FourVector electron;           // truth, lab frame
    physics::FourVector positron;           // truth, lab frame
    core::Mass reconstructedMass;           // truth-level m_ee (before any detector effect)
    physics::FourVector parent;             // lab-frame parent four-momentum of this event
    double restFrameCosTheta{};             // electron cos(theta) about the quantization axis, parent rest frame
    DetectorOutcome detectorOutcome{DetectorOutcome::Reconstructed};
    bool hasDetectorResponse{false};
    physics::FourVector detectedElectron;   // valid when hasDetectorResponse and outcome == Reconstructed
    physics::FourVector detectedPositron;

    [[nodiscard]] bool isReconstructed() const noexcept {
        return hasDetectorResponse && detectorOutcome == DetectorOutcome::Reconstructed;
    }
};

/// The spec's Event entity: one generated X -> e+ e- event with truth and detector levels.
using Event = MonteCarloEvent;

struct MonteCarloResult {
    std::uint64_t randomSeed{};
    std::size_t requestedEvents{};
    std::size_t completedEvents{};
    MonteCarloStatus status{MonteCarloStatus::Completed};
    AngularSampling angularSampling{AngularSampling::IsotropicPhaseSpaceApproximation};
    physics::BosonSpinParity spinParity{physics::BosonSpinParity::Vector};
    physics::PolarizationState polarization{physics::PolarizationState::Unpolarized};
    ParentDirectionMode parentDirection{ParentDirectionMode::AsGiven};
    double electronRestFrameBeta{};
    /// Number of rest-frame candidate directions drawn (>= completedEvents); the ratio
    /// completedEvents / candidateDirections is the acceptance-rejection efficiency.
    std::uint64_t candidateDirections{};
    bool detectorApplied{false};
    std::string detectorName;
    std::string detectorDescription;
    std::array<std::size_t, detectorOutcomeCount> detectorOutcomeCounts{};
    core::Provenance provenance{core::Provenance::SimulatedData};
    std::vector<MonteCarloEvent> events;

    [[nodiscard]] std::size_t reconstructedEvents() const noexcept {
        return detectorOutcomeCounts[static_cast<std::size_t>(DetectorOutcome::Reconstructed)];
    }
};

class MonteCarloEngine {
public:
    using ProgressCallback = std::function<void(std::size_t completed, std::size_t requested)>;

    /// Generates X -> e+e- events. Rest-frame electron directions are isotropic or follow
    /// the selected spin/polarization model about the quantization axis (parent flight
    /// direction when it moves, lab +z otherwise), then are boosted to the lab frame.
    /// Each event uses its own generator seeded from (randomSeed, eventIndex), and the
    /// detector uses an independent per-event stream, so results do not depend on the
    /// thread count or on whether a detector is attached.
    /// Progress callbacks run serially on the calling thread. The caller must
    /// run this blocking operation off the UI thread.
    [[nodiscard]] static std::expected<MonteCarloResult, physics::PhysicsError> run(
        const MonteCarloOptions& options, std::stop_token stopToken = {},
        ProgressCallback progressCallback = {});

    /// Approximate memory needed to store the events of a run (bytes).
    [[nodiscard]] static constexpr std::size_t estimatedEventMemoryBytes(std::size_t events) noexcept {
        return events * (sizeof(MonteCarloEvent) + 1);
    }
};

} // namespace x17::simulation

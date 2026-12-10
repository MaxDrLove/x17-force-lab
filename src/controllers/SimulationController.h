#pragma once

#include "core/Logger.h"
#include "models/SimulationSettings.h"
#include "models/Workspace.h"
#include "simulation/MonteCarloEngine.h"

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <memory>
#include <mutex>
#include <optional>
#include <stop_token>
#include <thread>

namespace x17::controllers {

enum class SimulationRunStatus {
    Idle,
    Running,
    Completed,
    Cancelled,
    Failed,
};

enum class SimulationControllerError {
    AlreadyRunning,
    InvalidEventCount,
    InvalidThreadCount,
    InvalidParentMass,
    WorkerUnavailable,
    OutOfMemory,
    InvalidSimulationSettings,
    InvalidParentKinematics,
    PolarizationNotApplicable,
    InvalidDetectorSettings,
};

struct SimulationSnapshot {
    SimulationRunStatus status{SimulationRunStatus::Idle};
    std::size_t requestedEvents{};
    std::size_t completedEvents{};
    std::uint64_t randomSeed{};
    double parentMassMeV{};
    models::SpinParity spinParity{models::SpinParity::Vector};
    models::SimulationSettings settings{};
    double elapsedSeconds{};
    double eventsPerSecond{};
    double estimatedSecondsRemaining{};
    bool cancellationRequested{};
    std::optional<physics::PhysicsError> physicsError;
    std::optional<SimulationControllerError> controllerError;
    std::shared_ptr<const simulation::MonteCarloResult> result;
};

[[nodiscard]] constexpr const char* describe(SimulationControllerError error) noexcept {
    switch (error) {
    case SimulationControllerError::AlreadyRunning: return "A simulation is already running.";
    case SimulationControllerError::InvalidEventCount: return "Event count must be greater than zero.";
    case SimulationControllerError::InvalidThreadCount: return "Worker thread count must be greater than zero.";
    case SimulationControllerError::InvalidParentMass: return "The configured X17 mass cannot be simulated.";
    case SimulationControllerError::WorkerUnavailable: return "A simulation worker thread could not be started.";
    case SimulationControllerError::OutOfMemory: return "There is not enough memory to store the simulation results.";
    case SimulationControllerError::InvalidSimulationSettings: return "The angular-sampling or parent-direction setting is not recognized.";
    case SimulationControllerError::InvalidParentKinematics: return "Parent kinetic energy must be finite and non-negative (MeV).";
    case SimulationControllerError::PolarizationNotApplicable: return "A spin-0 boson has a single spin state; choose Unpolarized.";
    case SimulationControllerError::InvalidDetectorSettings: return "Detector parameters are invalid: resolutions must be finite and non-negative, the polar window must satisfy 0 <= min < max <= 180 degrees, efficiency must be in [0, 1], dead regions must lie inside theta [0, 180] and phi [-180, 180] degrees, and the threshold must be non-negative.";
    }
    return "Unknown simulation controller error.";
}

/// Checks settings against the boson spin before a run (no events are generated).
[[nodiscard]] std::expected<void, SimulationControllerError> validateSimulationSettings(
    const models::SimulationSettings& settings, physics::BosonSpinParity spinParity);

class SimulationController {
public:
    /// `logger` (optional, not owned) receives run start, rejection, completion, cancellation and failure.
    explicit SimulationController(models::Workspace& workspace, core::Logger* logger = nullptr) noexcept
        : workspace_(workspace), logger_(logger) {}
    SimulationController(const SimulationController&) = delete;
    SimulationController& operator=(const SimulationController&) = delete;
    ~SimulationController();

    /// Runs with the settings stored in the workspace.
    [[nodiscard]] std::expected<void, SimulationControllerError> start(
        std::size_t numberOfEvents, std::uint64_t randomSeed, std::size_t threadCount);
    /// Validates and stores the settings in the workspace, then runs.
    [[nodiscard]] std::expected<void, SimulationControllerError> start(
        std::size_t numberOfEvents, std::uint64_t randomSeed, std::size_t threadCount,
        const models::SimulationSettings& settings);
    void cancel();
    [[nodiscard]] bool clear();
    [[nodiscard]] SimulationSnapshot snapshot() const;
    [[nodiscard]] models::SimulationSettings settings() const;
    /// Spin-parity of the configured hypothesis (set in X17 Explorer), used by the next run.
    [[nodiscard]] models::SpinParity configuredSpinParity() const noexcept { return workspace_.x17.spinParity; }

private:
    [[nodiscard]] std::expected<void, SimulationControllerError> startRun(
        std::size_t numberOfEvents, std::uint64_t randomSeed, std::size_t threadCount);
    void log(core::LogLevel level, std::string_view message) const noexcept;

    models::Workspace& workspace_;
    core::Logger* logger_{};
    mutable std::mutex snapshotMutex_;
    std::mutex workerMutex_;
    std::jthread worker_;
    SimulationSnapshot snapshot_{};
    std::atomic_bool running_{false};
};

} // namespace x17::controllers

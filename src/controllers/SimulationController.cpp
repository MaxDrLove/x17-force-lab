#include "controllers/SimulationController.h"

#include "physics/FourVector.h"
#include "simulation/Experiment.h"

#include <chrono>
#include <cmath>
#include <format>
#include <new>
#include <system_error>

namespace x17::controllers {

namespace {

[[nodiscard]] bool isKnown(simulation::AngularSampling value) noexcept {
    return value == simulation::AngularSampling::IsotropicPhaseSpaceApproximation ||
           value == simulation::AngularSampling::SpinPolarizationModel;
}

[[nodiscard]] bool isKnown(simulation::ParentDirectionMode value) noexcept {
    return value == simulation::ParentDirectionMode::AsGiven ||
           value == simulation::ParentDirectionMode::IsotropicInLab;
}

[[nodiscard]] bool isKnown(physics::PolarizationState value) noexcept {
    return value == physics::PolarizationState::Unpolarized ||
           value == physics::PolarizationState::Longitudinal ||
           value == physics::PolarizationState::Transverse;
}

[[nodiscard]] std::string_view samplingName(simulation::AngularSampling value) noexcept {
    return value == simulation::AngularSampling::SpinPolarizationModel
        ? "spin/polarization model" : "isotropic phase-space approximation";
}

[[nodiscard]] std::string_view polarizationName(physics::PolarizationState value) noexcept {
    switch (value) {
    case physics::PolarizationState::Unpolarized: return "unpolarized";
    case physics::PolarizationState::Longitudinal: return "longitudinal";
    case physics::PolarizationState::Transverse: return "transverse";
    }
    return "unknown";
}

/// Formats and records one entry; never throws, so logging cannot change a run's outcome.
template <typename... Args>
void logTo(core::Logger* logger, core::LogLevel level, std::format_string<Args...> format, Args&&... args) noexcept {
    if (logger == nullptr || !logger->isEnabled(level)) {
        return;
    }
    try {
        logger->log(level, "simulation", std::format(format, std::forward<Args>(args)...));
    } catch (...) {
        // Formatting failed (out of memory); the entry is skipped.
    }
}

} // namespace

std::expected<void, SimulationControllerError> validateSimulationSettings(
    const models::SimulationSettings& settings, physics::BosonSpinParity spinParity) {
    if (!isKnown(settings.angularSampling) || !isKnown(settings.parentDirection) ||
        !isKnown(settings.polarization)) {
        return std::unexpected(SimulationControllerError::InvalidSimulationSettings);
    }
    if (!std::isfinite(settings.parentKineticEnergyMeV) || settings.parentKineticEnergyMeV < 0.0) {
        return std::unexpected(SimulationControllerError::InvalidParentKinematics);
    }
    if (settings.angularSampling == simulation::AngularSampling::SpinPolarizationModel) {
        const auto model = physics::DecayAngularModel::create(spinParity, settings.polarization);
        if (!model) {
            return std::unexpected(model.error() == physics::PhysicsError::PolarizationNotApplicable
                ? SimulationControllerError::PolarizationNotApplicable
                : SimulationControllerError::InvalidSimulationSettings);
        }
    }
    if (settings.detector && !simulation::DetectorModel::create(*settings.detector)) {
        return std::unexpected(SimulationControllerError::InvalidDetectorSettings);
    }
    return {};
}

SimulationController::~SimulationController() {
    cancel();
    if (worker_.joinable()) {
        worker_.join();
    }
}

models::SimulationSettings SimulationController::settings() const {
    return workspace_.simulation;
}

std::expected<void, SimulationControllerError> SimulationController::start(
    std::size_t numberOfEvents, std::uint64_t randomSeed, std::size_t threadCount,
    const models::SimulationSettings& settings) {
    const auto reject = [this](SimulationControllerError error) {
        logTo(logger_, core::LogLevel::Warning, "Run not started: {}", describe(error));
        return std::unexpected(error);
    };
    if (numberOfEvents == 0) {
        return reject(SimulationControllerError::InvalidEventCount);
    }
    if (threadCount == 0) {
        return reject(SimulationControllerError::InvalidThreadCount);
    }
    if (running_.load(std::memory_order_acquire)) {
        return reject(SimulationControllerError::AlreadyRunning);
    }
    if (const auto valid = validateSimulationSettings(settings, models::toPhysics(workspace_.x17.spinParity)); !valid) {
        return reject(valid.error());
    }
    workspace_.simulation = settings;
    return start(numberOfEvents, randomSeed, threadCount);
}

std::expected<void, SimulationControllerError> SimulationController::start(
    std::size_t numberOfEvents, std::uint64_t randomSeed, std::size_t threadCount) {
    auto started = startRun(numberOfEvents, randomSeed, threadCount);
    if (!started) {
        logTo(logger_, core::LogLevel::Warning, "Run not started: {}", describe(started.error()));
    }
    return started;
}

void SimulationController::log(core::LogLevel level, std::string_view message) const noexcept {
    if (logger_ != nullptr) {
        logger_->log(level, "simulation", message);
    }
}

std::expected<void, SimulationControllerError> SimulationController::startRun(
    std::size_t numberOfEvents, std::uint64_t randomSeed, std::size_t threadCount) {
    if (numberOfEvents == 0) {
        return std::unexpected(SimulationControllerError::InvalidEventCount);
    }
    if (threadCount == 0) {
        return std::unexpected(SimulationControllerError::InvalidThreadCount);
    }

    std::lock_guard workerLock{workerMutex_};
    if (running_.load(std::memory_order_acquire)) {
        return std::unexpected(SimulationControllerError::AlreadyRunning);
    }
    if (worker_.joinable()) {
        worker_.join();
    }

    const models::SimulationSettings settings = workspace_.simulation;
    const auto spinParity = models::toPhysics(workspace_.x17.spinParity);
    if (const auto valid = validateSimulationSettings(settings, spinParity); !valid) {
        return std::unexpected(valid.error());
    }

    const core::Mass mass = workspace_.x17.mass.value;
    if (!mass.isFinite() || mass.value() <= 0.0) {
        return std::unexpected(SimulationControllerError::InvalidParentMass);
    }
    const auto parent = simulation::parentFourMomentum(mass, core::Energy{settings.parentKineticEnergyMeV});
    if (!parent) {
        return std::unexpected(parent.error() == physics::PhysicsError::InvalidParameter
            ? SimulationControllerError::InvalidParentKinematics
            : SimulationControllerError::InvalidParentMass);
    }

    std::shared_ptr<const simulation::DetectorResponse> detector;
    if (settings.detector) {
        auto model = simulation::DetectorModel::create(*settings.detector);
        if (!model) {
            return std::unexpected(SimulationControllerError::InvalidDetectorSettings);
        }
        try {
            detector = std::make_shared<const simulation::DetectorModel>(std::move(*model));
        } catch (const std::bad_alloc&) {
            return std::unexpected(SimulationControllerError::OutOfMemory);
        }
    }

    simulation::MonteCarloOptions options;
    options.parent = *parent;
    options.numberOfEvents = numberOfEvents;
    options.randomSeed = randomSeed;
    options.threadCount = threadCount;
    options.angularSampling = settings.angularSampling;
    options.spinParity = spinParity;
    options.polarization = settings.polarization;
    options.parentDirection = settings.parentDirection;
    options.detector = std::move(detector);

    {
        std::lock_guard snapshotLock{snapshotMutex_};
        snapshot_ = SimulationSnapshot{
            .status = SimulationRunStatus::Running,
            .requestedEvents = numberOfEvents,
            .randomSeed = randomSeed,
            .parentMassMeV = mass.value(),
            .spinParity = workspace_.x17.spinParity,
            .settings = settings};
    }
    running_.store(true, std::memory_order_release);
    logTo(logger_, core::LogLevel::Info,
                "Run started: {} events, seed {}, {} worker threads; m_X = {:.6g} MeV/c^2, {} ({}); {}{}{}; parent T = {:.6g} MeV, {}; {}",
                numberOfEvents, randomSeed, threadCount, mass.value(),
                models::displayName(workspace_.x17.spinParity), models::jpNotation(workspace_.x17.spinParity),
                samplingName(settings.angularSampling),
                settings.angularSampling == simulation::AngularSampling::SpinPolarizationModel ? ", " : "",
                settings.angularSampling == simulation::AngularSampling::SpinPolarizationModel
                    ? polarizationName(settings.polarization) : std::string_view{},
                settings.parentKineticEnergyMeV,
                settings.parentDirection == simulation::ParentDirectionMode::IsotropicInLab
                    ? "isotropic lab direction" : "along +z",
                settings.detector ? "parametric detector enabled" : "truth level (no detector)");

    try {
        worker_ = std::jthread([this, options](std::stop_token stopToken) {
            const auto startTime = std::chrono::steady_clock::now();
            auto updateProgress = [this, startTime](std::size_t completed, std::size_t requested) {
                const double elapsed = std::chrono::duration<double>(
                    std::chrono::steady_clock::now() - startTime).count();
                std::lock_guard snapshotLock{snapshotMutex_};
                snapshot_.completedEvents = completed;
                snapshot_.elapsedSeconds = elapsed;
                snapshot_.eventsPerSecond = elapsed > 0.0 ? static_cast<double>(completed) / elapsed : 0.0;
                snapshot_.estimatedSecondsRemaining = snapshot_.eventsPerSecond > 0.0
                    ? static_cast<double>(requested - completed) / snapshot_.eventsPerSecond
                    : 0.0;
            };

            try {
                auto result = simulation::MonteCarloEngine::run(options, stopToken, updateProgress);
                const double elapsed = std::chrono::duration<double>(
                    std::chrono::steady_clock::now() - startTime).count();
                std::unique_lock snapshotLock{snapshotMutex_};
                snapshot_.elapsedSeconds = elapsed;
                if (!result) {
                    snapshot_.status = SimulationRunStatus::Failed;
                    snapshot_.physicsError = result.error();
                    snapshotLock.unlock();
                    logTo(logger_, core::LogLevel::Error, "Run failed: {}", physics::describe(result.error()));
                } else {
                    auto storedResult = std::make_shared<const simulation::MonteCarloResult>(std::move(*result));
                    snapshot_.completedEvents = storedResult->completedEvents;
                    snapshot_.eventsPerSecond = elapsed > 0.0
                        ? static_cast<double>(storedResult->completedEvents) / elapsed
                        : 0.0;
                    snapshot_.estimatedSecondsRemaining = 0.0;
                    snapshot_.status = storedResult->status == simulation::MonteCarloStatus::Completed
                        ? SimulationRunStatus::Completed
                        : SimulationRunStatus::Cancelled;
                    if (snapshot_.status == SimulationRunStatus::Completed) {
                        workspace_.completedMonteCarloEvents.fetch_add(
                            storedResult->completedEvents, std::memory_order_relaxed);
                    }
                    const auto status = snapshot_.status;
                    const auto completed = snapshot_.completedEvents;
                    const auto requested = snapshot_.requestedEvents;
                    const auto rate = snapshot_.eventsPerSecond;
                    snapshot_.result = std::move(storedResult);
                    snapshotLock.unlock();
                    if (status == SimulationRunStatus::Completed) {
                        logTo(logger_, core::LogLevel::Info, "Run completed: {} events in {:.3f} s ({:.4g} events/s)",
                            completed, elapsed, rate);
                    } else {
                        logTo(logger_, core::LogLevel::Warning,
                            "Run cancelled after {} of {} events; the partial sample is not a completed simulation",
                            completed, requested);
                    }
                }
            } catch (const std::bad_alloc&) {
                {
                    std::lock_guard snapshotLock{snapshotMutex_};
                    snapshot_.status = SimulationRunStatus::Failed;
                    snapshot_.controllerError = SimulationControllerError::OutOfMemory;
                }
                log(core::LogLevel::Error, describe(SimulationControllerError::OutOfMemory));
            } catch (const std::system_error&) {
                {
                    std::lock_guard snapshotLock{snapshotMutex_};
                    snapshot_.status = SimulationRunStatus::Failed;
                    snapshot_.controllerError = SimulationControllerError::WorkerUnavailable;
                }
                log(core::LogLevel::Error, describe(SimulationControllerError::WorkerUnavailable));
            }
            running_.store(false, std::memory_order_release);
        });
    } catch (const std::system_error&) {
        std::lock_guard snapshotLock{snapshotMutex_};
        snapshot_.status = SimulationRunStatus::Failed;
        snapshot_.controllerError = SimulationControllerError::WorkerUnavailable;
        running_.store(false, std::memory_order_release);
        return std::unexpected(SimulationControllerError::WorkerUnavailable);
    }

    return {};
}

void SimulationController::cancel() {
    std::lock_guard workerLock{workerMutex_};
    if (worker_.joinable() && running_.load(std::memory_order_acquire)) {
        worker_.request_stop();
        std::lock_guard snapshotLock{snapshotMutex_};
        if (snapshot_.status == SimulationRunStatus::Running) {
            snapshot_.cancellationRequested = true;
            log(core::LogLevel::Info, "Cancellation requested");
        }
    }
}

bool SimulationController::clear() {
    std::lock_guard workerLock{workerMutex_};
    if (running_.load(std::memory_order_acquire)) {
        return false;
    }
    if (worker_.joinable()) {
        worker_.join();
    }
    std::lock_guard snapshotLock{snapshotMutex_};
    snapshot_ = {};
    return true;
}

SimulationSnapshot SimulationController::snapshot() const {
    std::lock_guard snapshotLock{snapshotMutex_};
    return snapshot_;
}

} // namespace x17::controllers

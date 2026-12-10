#include "simulation/MonteCarloEngine.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <limits>
#include <mutex>
#include <numbers>
#include <optional>
#include <random>
#include <thread>
#include <utility>

namespace x17::simulation {

namespace {

std::uint64_t eventSeed(std::uint64_t seed, std::uint64_t eventIndex) noexcept {
    std::uint64_t value = seed + eventIndex + 0x9E3779B97F4A7C15ULL;
    value = (value ^ (value >> 30U)) * 0xBF58476D1CE4E5B9ULL;
    value = (value ^ (value >> 27U)) * 0x94D049BB133111EBULL;
    return value ^ (value >> 31U);
}

/// Base seed of the detector stream, decorrelated from the truth stream of the same run.
std::uint64_t detectorBaseSeed(std::uint64_t seed) noexcept {
    return eventSeed(seed ^ 0xA0761D6478BD642FULL, 0xE7037ED1A0B428DBULL);
}

physics::Vector3 cross(const physics::Vector3& a, const physics::Vector3& b) noexcept {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}

/// Maps a direction expressed in a frame whose z axis is `axis` into the lab frame.
/// The lab +z axis is returned unchanged so that rest-parent runs are not perturbed by rounding.
physics::Vector3 alignToAxis(const physics::Vector3& local, const physics::Vector3& axis) noexcept {
    if (axis.x == 0.0 && axis.y == 0.0 && axis.z > 0.0) {
        return local;
    }
    const physics::Vector3 helper = std::abs(axis.x) < 0.9
        ? physics::Vector3{1.0, 0.0, 0.0}
        : physics::Vector3{0.0, 1.0, 0.0};
    physics::Vector3 u = cross(helper, axis);
    u = u / u.norm();
    const physics::Vector3 v = cross(axis, u);
    const physics::Vector3 lab = local.x * u + local.y * v + local.z * axis;
    return lab / lab.norm();
}

bool isKnown(AngularSampling sampling) noexcept {
    return sampling == AngularSampling::IsotropicPhaseSpaceApproximation ||
           sampling == AngularSampling::SpinPolarizationModel;
}

bool isKnown(ParentDirectionMode mode) noexcept {
    return mode == ParentDirectionMode::AsGiven || mode == ParentDirectionMode::IsotropicInLab;
}

} // namespace

std::expected<PairObservables, physics::PhysicsError> computePairObservables(
    const physics::FourVector& electron, const physics::FourVector& positron,
    const physics::FourVector& parent) noexcept {
    if (!electron.isFinite() || !positron.isFinite() || !parent.isFinite()) {
        return std::unexpected(physics::PhysicsError::NonFiniteInput);
    }
    const auto mass = physics::pairInvariantMass(electron, positron);
    if (!mass) {
        return std::unexpected(mass.error());
    }
    PairObservables observables;
    observables.invariantMass = *mass;
    const double electronMomentum = electron.momentumVector().norm();
    const double positronMomentum = positron.momentumVector().norm();
    if (electronMomentum > 0.0 && positronMomentum > 0.0) {
        const double cosine = electron.momentumVector().dot(positron.momentumVector()) /
                              (electronMomentum * positronMomentum);
        observables.openingAngleRad = std::acos(std::clamp(cosine, -1.0, 1.0));
    }
    observables.electronEnergy = electron.energy();
    observables.positronEnergy = positron.energy();
    observables.energySum = electron.energy() + positron.energy();
    if (observables.energySum.value() <= 0.0) {
        return std::unexpected(physics::PhysicsError::NonPositiveEnergy);
    }
    observables.energyAsymmetry =
        (electron.energy().value() - positron.energy().value()) / observables.energySum.value();
    const physics::Vector3 imbalance =
        electron.momentumVector() + positron.momentumVector() - parent.momentumVector();
    observables.momentumImbalance = core::Momentum{imbalance.norm()};
    return observables;
}

std::expected<MonteCarloResult, physics::PhysicsError> MonteCarloEngine::run(
    const MonteCarloOptions& options, std::stop_token stopToken, ProgressCallback progressCallback) {
    if (options.numberOfEvents == 0 || options.threadCount == 0 ||
        !isKnown(options.angularSampling) || !isKnown(options.parentDirection)) {
        return std::unexpected(physics::PhysicsError::InvalidSimulationOptions);
    }

    const auto angularModel = physics::DecayAngularModel::create(
        options.spinParity,
        options.angularSampling == AngularSampling::SpinPolarizationModel
            ? options.polarization
            : physics::PolarizationState::Unpolarized);
    if (!angularModel) {
        return std::unexpected(angularModel.error());
    }
    const bool isotropic = options.angularSampling == AngularSampling::IsotropicPhaseSpaceApproximation ||
                           angularModel->isIsotropic();

    const auto referenceDirection = physics::UnitDirection3::create(physics::Vector3{1.0, 0.0, 0.0});
    if (!referenceDirection) {
        return std::unexpected(referenceDirection.error());
    }
    const auto referenceDecay = physics::TwoBodyDecay::toElectronPair(options.parent, *referenceDirection);
    if (!referenceDecay) {
        return std::unexpected(referenceDecay.error());
    }
    const auto electronBeta = physics::electronRestFrameBeta(referenceDecay->parentMass);
    if (!electronBeta) {
        return std::unexpected(electronBeta.error());
    }

    const physics::Vector3 parentMomentum = options.parent.momentumVector();
    const double parentMomentumNorm = parentMomentum.norm();
    const bool parentMoves = parentMomentumNorm > 1e-12 * options.parent.energy().value();
    const physics::Vector3 fixedAxis = parentMoves
        ? parentMomentum / parentMomentumNorm
        : physics::Vector3{0.0, 0.0, 1.0};
    const bool randomParentDirection =
        parentMoves && options.parentDirection == ParentDirectionMode::IsotropicInLab;

    MonteCarloResult result;
    result.randomSeed = options.randomSeed;
    result.requestedEvents = options.numberOfEvents;
    result.angularSampling = options.angularSampling;
    result.spinParity = options.spinParity;
    result.polarization = angularModel->polarization();
    result.parentDirection = options.parentDirection;
    result.electronRestFrameBeta = *electronBeta;
    result.detectorApplied = options.detector != nullptr;
    if (options.detector) {
        result.detectorName = std::string{options.detector->name()};
        result.detectorDescription = options.detector->describe();
    }
    if (stopToken.stop_requested()) {
        result.status = MonteCarloStatus::Cancelled;
        return result;
    }
    if (progressCallback) {
        progressCallback(0, options.numberOfEvents);
        if (stopToken.stop_requested()) {
            result.status = MonteCarloStatus::Cancelled;
            return result;
        }
    }

    std::vector<MonteCarloEvent> events(options.numberOfEvents);
    std::vector<unsigned char> filled(options.numberOfEvents, 0U);
    std::atomic_size_t nextEvent{0};
    std::atomic_size_t completedEvents{0};
    std::stop_source workerFailureStop;
    std::mutex resultMutex;
    std::optional<physics::PhysicsError> workerError;
    std::uint64_t candidateDirections = 0;
    std::array<std::size_t, detectorOutcomeCount> outcomeCounts{};
    const std::uint64_t detectorSeed = detectorBaseSeed(options.randomSeed);
    const std::size_t workerCount = std::min(options.threadCount, options.numberOfEvents);
    std::atomic_size_t activeWorkers{workerCount};
    std::vector<std::jthread> workers;
    workers.reserve(workerCount);

    for (std::size_t workerIndex = 0; workerIndex < workerCount; ++workerIndex) {
        workers.emplace_back([&](std::stop_token workerStop) {
            std::uniform_real_distribution<double> cosThetaDistribution{-1.0, 1.0};
            std::uniform_real_distribution<double> phiDistribution{0.0, 2.0 * std::numbers::pi_v<double>};
            std::uniform_real_distribution<double> unitDistribution{0.0, 1.0};
            std::uint64_t localCandidates = 0;
            std::array<std::size_t, detectorOutcomeCount> localOutcomes{};

            const auto fail = [&](physics::PhysicsError error) {
                std::lock_guard lock{resultMutex};
                if (!workerError) {
                    workerError = error;
                }
                workerFailureStop.request_stop();
            };

            while (!workerStop.stop_requested() && !stopToken.stop_requested() &&
                   !workerFailureStop.stop_requested()) {
                const std::size_t index = nextEvent.fetch_add(1, std::memory_order_relaxed);
                if (index >= options.numberOfEvents) {
                    break;
                }

                std::mt19937_64 generator{eventSeed(options.randomSeed, static_cast<std::uint64_t>(index))};
                double cosTheta = cosThetaDistribution(generator);
                ++localCandidates;
                if (!isotropic) {
                    while (unitDistribution(generator) > angularModel->weight(cosTheta, *electronBeta)) {
                        cosTheta = cosThetaDistribution(generator);
                        ++localCandidates;
                    }
                }
                const double sinTheta = std::sqrt(std::max(0.0, 1.0 - cosTheta * cosTheta));
                const double phi = phiDistribution(generator);

                physics::FourVector parent = options.parent;
                physics::Vector3 axis = fixedAxis;
                if (randomParentDirection) {
                    const double parentCos = cosThetaDistribution(generator);
                    const double parentSin = std::sqrt(std::max(0.0, 1.0 - parentCos * parentCos));
                    const double parentPhi = phiDistribution(generator);
                    axis = physics::Vector3{parentSin * std::cos(parentPhi), parentSin * std::sin(parentPhi), parentCos};
                    const physics::Vector3 momentum = axis * parentMomentumNorm;
                    parent = physics::FourVector{
                        options.parent.energy(),
                        core::Momentum{momentum.x}, core::Momentum{momentum.y}, core::Momentum{momentum.z}};
                }

                const physics::Vector3 local{sinTheta * std::cos(phi), sinTheta * std::sin(phi), cosTheta};
                const auto direction = physics::UnitDirection3::create(alignToAxis(local, axis));
                if (!direction) {
                    fail(direction.error());
                    break;
                }

                const auto decay = physics::TwoBodyDecay::toElectronPair(parent, *direction);
                if (!decay) {
                    fail(decay.error());
                    break;
                }

                const auto reconstructedMass = physics::pairInvariantMass(decay->electron, decay->positron);
                if (!reconstructedMass) {
                    fail(reconstructedMass.error());
                    break;
                }

                MonteCarloEvent& event = events[index];
                event.eventIndex = static_cast<std::uint64_t>(index);
                event.electron = decay->electron;
                event.positron = decay->positron;
                event.reconstructedMass = *reconstructedMass;
                event.parent = parent;
                event.restFrameCosTheta = cosTheta;
                if (options.detector) {
                    std::mt19937_64 detectorGenerator{eventSeed(detectorSeed, static_cast<std::uint64_t>(index))};
                    const DetectedPair detected =
                        options.detector->process(decay->electron, decay->positron, detectorGenerator);
                    event.hasDetectorResponse = true;
                    event.detectorOutcome = detected.outcome;
                    if (detected.outcome == DetectorOutcome::Reconstructed) {
                        event.detectedElectron = detected.electron;
                        event.detectedPositron = detected.positron;
                    }
                    ++localOutcomes[static_cast<std::size_t>(detected.outcome)];
                }
                filled[index] = 1U;
                completedEvents.fetch_add(1, std::memory_order_relaxed);
            }
            {
                std::lock_guard lock{resultMutex};
                candidateDirections += localCandidates;
                for (std::size_t i = 0; i < detectorOutcomeCount; ++i) {
                    outcomeCounts[i] += localOutcomes[i];
                }
            }
            activeWorkers.fetch_sub(1, std::memory_order_release);
        });
    }

    if (progressCallback) {
        std::size_t lastReported = 0;
        while (activeWorkers.load(std::memory_order_acquire) > 0) {
            const std::size_t completed = completedEvents.load(std::memory_order_relaxed);
            if (completed != lastReported) {
                progressCallback(completed, options.numberOfEvents);
                lastReported = completed;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds{50});
        }
        const std::size_t completed = completedEvents.load(std::memory_order_relaxed);
        if (completed != lastReported) {
            progressCallback(completed, options.numberOfEvents);
        }
    }

    for (auto& worker : workers) {
        worker.join();
    }

    if (workerError) {
        return std::unexpected(*workerError);
    }

    result.completedEvents = completedEvents.load(std::memory_order_relaxed);
    result.candidateDirections = candidateDirections;
    result.detectorOutcomeCounts = outcomeCounts;
    result.status = result.completedEvents == options.numberOfEvents
        ? MonteCarloStatus::Completed
        : MonteCarloStatus::Cancelled;
    if (result.completedEvents != options.numberOfEvents) {
        std::size_t write = 0;
        for (std::size_t read = 0; read < events.size(); ++read) {
            if (filled[read] != 0U) {
                if (write != read) {
                    events[write] = std::move(events[read]);
                }
                ++write;
            }
        }
        events.resize(write);
    }
    result.events = std::move(events);
    return result;
}

} // namespace x17::simulation

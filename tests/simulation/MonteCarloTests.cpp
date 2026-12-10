#include "simulation/MonteCarloEngine.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <cmath>
#include <stop_token>
#include <thread>
#include <utility>
#include <vector>

using Catch::Matchers::WithinAbs;
using namespace x17;
using physics::FourVector;
using physics::PhysicsError;
using simulation::MonteCarloEngine;
using simulation::MonteCarloOptions;
using simulation::MonteCarloStatus;

namespace {

FourVector parentAtRest(double mass) {
    const auto parent = FourVector::atRest(x17::core::Mass{mass});
    REQUIRE(parent.has_value());
    return *parent;
}

MonteCarloOptions options(std::size_t events, std::size_t threads) {
    return MonteCarloOptions{
        .parent = parentAtRest(16.9),
        .numberOfEvents = events,
        .randomSeed = 17,
        .threadCount = threads};
}

} // namespace

TEST_CASE("Monte Carlo output is reproducible across thread counts", "[simulation][montecarlo][reproducibility]") {
    const auto singleThread = MonteCarloEngine::run(options(256, 1));
    const auto multipleThreads = MonteCarloEngine::run(options(256, 4));
    REQUIRE(singleThread.has_value());
    REQUIRE(multipleThreads.has_value());
    REQUIRE(singleThread->status == MonteCarloStatus::Completed);
    REQUIRE(multipleThreads->status == MonteCarloStatus::Completed);
    REQUIRE(singleThread->events.size() == multipleThreads->events.size());

    for (std::size_t i = 0; i < singleThread->events.size(); ++i) {
        CHECK(singleThread->events[i].eventIndex == multipleThreads->events[i].eventIndex);
        CHECK(singleThread->events[i].electron == multipleThreads->events[i].electron);
        CHECK(singleThread->events[i].positron == multipleThreads->events[i].positron);
        CHECK(singleThread->events[i].reconstructedMass == multipleThreads->events[i].reconstructedMass);
    }
}

TEST_CASE("Monte Carlo isotropic phase-space sampling has the expected angular moments", "[simulation][montecarlo][angular]") {
    constexpr std::size_t eventCount = 4096;
    const auto result = MonteCarloEngine::run(options(eventCount, 4));
    REQUIRE(result.has_value());
    REQUIRE(result->status == MonteCarloStatus::Completed);
    REQUIRE(result->events.size() == eventCount);
    CHECK(result->provenance == x17::core::Provenance::SimulatedData);
    CHECK(result->angularSampling == simulation::AngularSampling::IsotropicPhaseSpaceApproximation);

    double meanCosTheta = 0.0;
    double meanCosThetaSquared = 0.0;
    for (const auto& event : result->events) {
        const double cosTheta = event.electron.pz().value() / event.electron.momentum().value();
        meanCosTheta += cosTheta;
        meanCosThetaSquared += cosTheta * cosTheta;
        CHECK_THAT(event.reconstructedMass.value(), WithinAbs(16.9, 1e-10));
    }
    meanCosTheta /= static_cast<double>(eventCount);
    meanCosThetaSquared /= static_cast<double>(eventCount);
    CHECK_THAT(meanCosTheta, WithinAbs(0.0, 0.04));
    CHECK_THAT(meanCosThetaSquared, WithinAbs(1.0 / 3.0, 0.03));
}

TEST_CASE("Monte Carlo cancellation is explicit and retains completed-event count", "[simulation][montecarlo][cancellation]") {
    auto optionsValue = options(100, 2);
    std::stop_source stopSource;
    stopSource.request_stop();

    const auto result = MonteCarloEngine::run(optionsValue, stopSource.get_token());
    REQUIRE(result.has_value());
    CHECK(result->status == MonteCarloStatus::Cancelled);
    CHECK(result->requestedEvents == 100);
    CHECK(result->completedEvents == 0);
    CHECK(result->events.empty());
}

TEST_CASE("Monte Carlo reports progress on the calling thread", "[simulation][montecarlo][progress]") {
    const auto callerThread = std::this_thread::get_id();
    std::vector<std::pair<std::size_t, std::size_t>> updates;
    std::thread::id callbackThread;
    const auto result = MonteCarloEngine::run(
        options(64, 4), {},
        [&](std::size_t completed, std::size_t requested) {
            callbackThread = std::this_thread::get_id();
            updates.emplace_back(completed, requested);
        });

    REQUIRE(result.has_value());
    REQUIRE(result->status == MonteCarloStatus::Completed);
    REQUIRE(updates.size() >= 2);
    CHECK(callbackThread == callerThread);
    CHECK(updates.front() == std::pair<std::size_t, std::size_t>{0, 64});
    CHECK(updates.back() == std::pair<std::size_t, std::size_t>{64, 64});
    bool updatesAreOrdered = true;
    for (std::size_t i = 1; i < updates.size(); ++i) {
        updatesAreOrdered = updatesAreOrdered &&
            updates[i].first >= updates[i - 1].first && updates[i].second == 64;
    }
    CHECK(updatesAreOrdered);
}

TEST_CASE("Monte Carlo rejects empty work and zero worker count", "[simulation][montecarlo][errors]") {
    auto noEvents = options(1, 1);
    noEvents.numberOfEvents = 0;
    CHECK(MonteCarloEngine::run(noEvents).error() == PhysicsError::InvalidSimulationOptions);

    auto noWorkers = options(1, 1);
    noWorkers.threadCount = 0;
    CHECK(MonteCarloEngine::run(noWorkers).error() == PhysicsError::InvalidSimulationOptions);

    auto unknownSampling = options(1, 1);
    unknownSampling.angularSampling = static_cast<simulation::AngularSampling>(-1);
    CHECK(MonteCarloEngine::run(unknownSampling).error() == PhysicsError::InvalidSimulationOptions);
}

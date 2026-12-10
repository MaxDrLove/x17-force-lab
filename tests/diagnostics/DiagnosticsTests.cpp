#include "controllers/ApplicationController.h"
#include "diagnostics/PhysicsConsistencyEngine.h"
#include "diagnostics/ValidationSuite.h"
#include "physics/Constants.h"
#include "physics/DecayModel.h"
#include "simulation/Experiment.h"
#include "simulation/MonteCarloEngine.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <limits>
#include <stop_token>
#include <string_view>
#include <thread>

using namespace x17;
using Catch::Matchers::ContainsSubstring;
using diagnostics::ConsistencyStatus;
using diagnostics::PhysicsConsistencyEngine;
using diagnostics::ValidationKind;
using diagnostics::ValidationStatus;

namespace {

diagnostics::ConsistencyCheck find(const diagnostics::ConsistencyReport& report, std::string_view name) {
    const auto found = std::ranges::find_if(
        report.checks, [name](const diagnostics::ConsistencyCheck& check) { return check.name == name; });
    REQUIRE(found != report.checks.end());
    return *found;
}

ConsistencyStatus status(const diagnostics::ConsistencyInput& input, std::string_view name) {
    return find(PhysicsConsistencyEngine::check(input), name).status;
}

simulation::MonteCarloResult boostedSample(std::size_t events) {
    simulation::MonteCarloOptions options;
    const auto parent = simulation::parentFourMomentum(core::Mass{16.9}, core::Energy{30.0});
    REQUIRE(parent.has_value());
    options.parent = *parent;
    options.numberOfEvents = events;
    options.randomSeed = 11;
    options.threadCount = 2;
    options.angularSampling = simulation::AngularSampling::SpinPolarizationModel;
    options.parentDirection = simulation::ParentDirectionMode::IsotropicInLab;
    auto result = simulation::MonteCarloEngine::run(options);
    REQUIRE(result.has_value());
    return std::move(*result);
}

} // namespace

TEST_CASE("Consistency engine grades hypothesis parameters with explanations", "[diagnostics][consistency]") {
    diagnostics::ConsistencyInput input;
    input.massMeV = 16.9;
    const auto defaults = PhysicsConsistencyEngine::check(input);
    CHECK(defaults.checks.size() == 9);
    CHECK(find(defaults, "Mass > 0").status == ConsistencyStatus::Valid);
    CHECK(find(defaults, "e+e- energy threshold").status == ConsistencyStatus::Valid);
    CHECK(find(defaults, "Width >= 0").status == ConsistencyStatus::NotEvaluated);
    CHECK(find(defaults, "Branching ratio in [0, 1]").status == ConsistencyStatus::NotEvaluated);
    CHECK(find(defaults, "Coupling ranges").status == ConsistencyStatus::NotEvaluated);
    CHECK(find(defaults, "Four-momentum conservation").status == ConsistencyStatus::NotEvaluated);
    CHECK(find(defaults, "Finite numerical output").status == ConsistencyStatus::Valid);
    CHECK(defaults.overall() == ConsistencyStatus::Valid);
    CHECK(defaults.count(ConsistencyStatus::NotEvaluated) == 6);
    for (const auto& check : defaults.checks) {
        CHECK_FALSE(check.explanation.empty());
    }

    auto invalid = input;
    invalid.massMeV = -1.0;
    const auto negative = PhysicsConsistencyEngine::check(invalid);
    CHECK(find(negative, "Mass > 0").status == ConsistencyStatus::Invalid);
    CHECK(negative.overall() == ConsistencyStatus::Invalid);
    invalid.massMeV = std::numeric_limits<double>::quiet_NaN();
    CHECK(status(invalid, "Mass > 0") == ConsistencyStatus::Invalid);
    invalid.massMeV = 0.9;
    CHECK(status(invalid, "e+e- energy threshold") == ConsistencyStatus::Invalid);
    invalid.massMeV = physics::constants::electronPairThreshold.value();
    CHECK(status(invalid, "e+e- energy threshold") == ConsistencyStatus::Warning);

    auto width = input;
    width.widthMeV = -0.1;
    CHECK(status(width, "Width >= 0") == ConsistencyStatus::Invalid);
    width.widthMeV = 20.0;
    CHECK(status(width, "Width >= 0") == ConsistencyStatus::Warning);
    width.widthMeV = 0.0;
    CHECK(status(width, "Width >= 0") == ConsistencyStatus::Valid);

    auto br = input;
    br.branchingRatioToElectrons = 1.5;
    CHECK(status(br, "Branching ratio in [0, 1]") == ConsistencyStatus::Invalid);
    br.branchingRatioToElectrons = 1.0;
    CHECK(status(br, "Branching ratio in [0, 1]") == ConsistencyStatus::Valid);

    auto couplings = input;
    couplings.protonCoupling = 3.0;  // g^2 / 4 pi = 0.716
    CHECK(status(couplings, "Coupling ranges") == ConsistencyStatus::Valid);
    couplings.neutronCoupling = 4.0; // g^2 / 4 pi = 1.27
    const auto large = find(PhysicsConsistencyEngine::check(couplings), "Coupling ranges");
    CHECK(large.status == ConsistencyStatus::Warning);
    CHECK_THAT(large.explanation, ContainsSubstring("g_n"));
    couplings.electronCoupling = std::numeric_limits<double>::infinity();
    CHECK(status(couplings, "Coupling ranges") == ConsistencyStatus::Invalid);
}

TEST_CASE("Consistency engine compares the partial width with the total width and BR", "[diagnostics][consistency]") {
    diagnostics::ConsistencyInput input;
    input.massMeV = 16.9;
    input.spinParity = physics::BosonSpinParity::Vector;
    input.electronCoupling = 1e-3;
    const auto partial = physics::electronPairWidth(physics::BosonSpinParity::Vector, core::Mass{16.9},
                                                    core::Coupling{1e-3});
    REQUIRE(partial.has_value());
    const double gammaEe = partial->value();

    CHECK(status(input, "Partial width vs total width") == ConsistencyStatus::NotEvaluated);
    input.widthMeV = 0.5 * gammaEe;
    CHECK(status(input, "Partial width vs total width") == ConsistencyStatus::Invalid);
    input.widthMeV = 2.0 * gammaEe;
    CHECK(status(input, "Partial width vs total width") == ConsistencyStatus::Valid);
    input.branchingRatioToElectrons = 0.5;
    CHECK(status(input, "Partial width vs total width") == ConsistencyStatus::Valid);
    input.branchingRatioToElectrons = 0.6;
    CHECK(status(input, "Partial width vs total width") == ConsistencyStatus::Warning);

    input.massMeV = 0.9;
    CHECK(status(input, "Partial width vs total width") == ConsistencyStatus::NotEvaluated);
}

TEST_CASE("Consistency engine checks conservation, mass recovery and finiteness of events", "[diagnostics][consistency]") {
    const auto sample = boostedSample(400);
    diagnostics::ConsistencyInput input;
    input.massMeV = 16.9;
    input.simulation = &sample;
    const auto report = PhysicsConsistencyEngine::check(input);
    CHECK(find(report, "Four-momentum conservation").status == ConsistencyStatus::Valid);
    CHECK(find(report, "Invariant-mass recovery").status == ConsistencyStatus::Valid);
    CHECK(find(report, "Finite numerical output").status == ConsistencyStatus::Valid);
    CHECK_THAT(find(report, "Finite numerical output").explanation, ContainsSubstring("400 simulated events"));

    // A 1 keV energy defect is far beyond rounding and must be reported.
    auto broken = sample;
    auto& event = broken.events[7];
    event.electron = physics::FourVector{core::Energy{event.electron.energy().value() + 1e-3}, event.electron.px(),
                                         event.electron.py(), event.electron.pz()};
    input.simulation = &broken;
    CHECK(status(input, "Four-momentum conservation") == ConsistencyStatus::Invalid);

    broken = sample;
    broken.events[3].reconstructedMass = core::Mass{16.9 * (1.0 + 1e-8)};
    CHECK(status(input, "Invariant-mass recovery") == ConsistencyStatus::Warning);
    broken.events[3].reconstructedMass = core::Mass{std::numeric_limits<double>::quiet_NaN()};
    CHECK(status(input, "Invariant-mass recovery") == ConsistencyStatus::Invalid);
    CHECK(status(input, "Finite numerical output") == ConsistencyStatus::Invalid);
}

TEST_CASE("Validation status uses the stated tolerances", "[diagnostics][validation]") {
    CHECK(diagnostics::classify(1e-12, 1e-12, 1e-9) == ValidationStatus::Pass);
    CHECK(diagnostics::classify(1e-10, 1e-12, 1e-9) == ValidationStatus::Warning);
    CHECK(diagnostics::classify(1e-9, 1e-12, 1e-9) == ValidationStatus::Warning);
    CHECK(diagnostics::classify(2e-9, 1e-12, 1e-9) == ValidationStatus::Fail);
    CHECK(diagnostics::classify(std::numeric_limits<double>::quiet_NaN(), 1e-12, 1e-9) == ValidationStatus::Fail);
    CHECK(diagnostics::classify(std::numeric_limits<double>::infinity(), 1e-12, 1e-9) == ValidationStatus::Fail);
}

TEST_CASE("Validation suite passes every validation and is reproducible", "[diagnostics][validation]") {
    diagnostics::ValidationSuiteOptions options;
    options.threadCount = 4;
    std::size_t lastProgress = 0;
    const auto results = diagnostics::ValidationSuite::run(options, {}, [&](std::size_t completed, std::size_t total) {
        CHECK(total == diagnostics::validationKindCount);
        CHECK(completed >= lastProgress);
        lastProgress = completed;
    });
    REQUIRE(results.has_value());
    REQUIRE(results->size() == diagnostics::validationKindCount);
    CHECK(lastProgress == diagnostics::validationKindCount);
    for (std::size_t index = 0; index < results->size(); ++index) {
        const auto& result = (*results)[index];
        INFO(diagnostics::name(result.kind) << ": " << result.measured << " | " << result.details);
        CHECK(result.kind == static_cast<ValidationKind>(index));
        CHECK(result.status == ValidationStatus::Pass);
        CHECK(result.measured <= result.passTolerance);
        CHECK(result.passTolerance < result.failTolerance);
        CHECK_FALSE(result.figureOfMerit.empty());
        CHECK_FALSE(result.details.empty());
    }

    options.threadCount = 1;
    const auto serial = diagnostics::ValidationSuite::run(options);
    REQUIRE(serial.has_value());
    for (std::size_t index = 0; index < serial->size(); ++index) {
        CHECK((*serial)[index].measured == (*results)[index].measured);
    }
}

TEST_CASE("Validation suite rejects invalid options and honours cancellation", "[diagnostics][validation]") {
    diagnostics::ValidationSuiteOptions options;
    options.parentMassMeV = 0.9;
    CHECK(diagnostics::ValidationSuite::run(options).error() == diagnostics::ValidationError::InvalidOptions);
    options.parentMassMeV = 16.9;
    options.threadCount = 0;
    CHECK(diagnostics::ValidationSuite::run(options).error() == diagnostics::ValidationError::InvalidOptions);
    options.threadCount = 1;
    std::stop_source stop;
    stop.request_stop();
    CHECK(diagnostics::ValidationSuite::run(options, stop.get_token()).error() ==
          diagnostics::ValidationError::Cancelled);
    CHECK(diagnostics::ValidationSuite::run(ValidationKind::MonteCarloConvergence, options, stop.get_token()).error() ==
          diagnostics::ValidationError::Cancelled);
}

TEST_CASE("Validation controller checks the workspace and runs the suite on a worker", "[controllers][diagnostics]") {
    controllers::ApplicationController application;
    auto report = application.validation().consistencyReport();
    CHECK(report.overall() == ConsistencyStatus::Valid);
    CHECK(find(report, "Four-momentum conservation").status == ConsistencyStatus::NotEvaluated);

    auto input = application.x17Parameters().current();
    input.spinParity = models::SpinParity::AxialVector;
    input.massMeV = 17.5;
    input.electronCoupling = 1e-3;
    input.widthMeV = 1e-9;
    REQUIRE(application.x17Parameters().apply(input).applied);
    report = application.validation().consistencyReport();
    CHECK(find(report, "Partial width vs total width").status == ConsistencyStatus::Invalid);
    CHECK(report.overall() == ConsistencyStatus::Invalid);

    REQUIRE(application.simulation().start(300, 5, 2).has_value());
    auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds{10};
    while (application.simulation().snapshot().status == controllers::SimulationRunStatus::Running &&
           std::chrono::steady_clock::now() < deadline) {
        std::this_thread::sleep_for(std::chrono::milliseconds{2});
    }
    report = application.validation().consistencyReport();
    CHECK(find(report, "Four-momentum conservation").status == ConsistencyStatus::Valid);
    CHECK_THAT(find(report, "Invariant-mass recovery").explanation, ContainsSubstring("17.5 MeV"));

    const auto options = application.validation().suiteOptions(3);
    CHECK(options.parentMassMeV == 17.5);
    CHECK(options.spinParity == physics::BosonSpinParity::AxialVector);
    CHECK(options.randomSeed == 17);

    REQUIRE(application.validation().startValidationSuite(2).has_value());
    deadline = std::chrono::steady_clock::now() + std::chrono::seconds{120};
    auto snapshot = application.validation().validationSnapshot();
    while (snapshot.status == services::JobStatus::Running && std::chrono::steady_clock::now() < deadline) {
        std::this_thread::sleep_for(std::chrono::milliseconds{5});
        snapshot = application.validation().validationSnapshot();
    }
    REQUIRE(snapshot.status == services::JobStatus::Completed);
    REQUIRE(snapshot.result != nullptr);
    REQUIRE(snapshot.result->size() == diagnostics::validationKindCount);
    CHECK(snapshot.completed == diagnostics::validationKindCount);
    const auto text = controllers::formatValidationResult(snapshot.result->front());
    CHECK(text.status == "PASS");
    CHECK(text.name == "EnergyMomentumConservation");
    CHECK_THAT(text.measurement, ContainsSubstring("(PASS <= 1.000e-12, FAIL > 1.000e-09)"));
    CHECK_THAT(text.details, ContainsSubstring("m_X = 17.5 MeV/c^2"));
}

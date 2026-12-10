#include "physics/Constants.h"
#include "simulation/DetectorModel.h"
#include "simulation/EventObservables.h"
#include "simulation/Experiment.h"
#include "simulation/MonteCarloEngine.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <algorithm>
#include <cmath>
#include <memory>
#include <numbers>

using Catch::Matchers::WithinAbs;
using Catch::Matchers::WithinRel;
using namespace x17;
using physics::BosonSpinParity;
using physics::FourVector;
using physics::PhysicsError;
using physics::PolarizationState;
using simulation::AngularSampling;
using simulation::DetectorModel;
using simulation::DetectorOutcome;
using simulation::DetectorParameters;
using simulation::MonteCarloEngine;
using simulation::MonteCarloOptions;
using simulation::MonteCarloResult;
using simulation::MonteCarloStatus;

namespace {

constexpr double kMass = 16.9;
constexpr double kPi = std::numbers::pi;

FourVector parent(double kineticEnergy) {
    const auto value = simulation::parentFourMomentum(core::Mass{kMass}, core::Energy{kineticEnergy});
    REQUIRE(value.has_value());
    return *value;
}

MonteCarloOptions spinOptions(BosonSpinParity spin, PolarizationState polarization, std::size_t events,
                              double kineticEnergy = 0.0) {
    MonteCarloOptions options;
    options.parent = parent(kineticEnergy);
    options.numberOfEvents = events;
    options.randomSeed = 2024;
    options.threadCount = 4;
    options.angularSampling = AngularSampling::SpinPolarizationModel;
    options.spinParity = spin;
    options.polarization = polarization;
    return options;
}

MonteCarloResult runOk(const MonteCarloOptions& options) {
    auto result = MonteCarloEngine::run(options);
    REQUIRE(result.has_value());
    REQUIRE(result->status == MonteCarloStatus::Completed);
    REQUIRE(result->events.size() == options.numberOfEvents);
    return std::move(*result);
}

double meanCos2(const MonteCarloResult& result) {
    double sum = 0.0;
    for (const auto& event : result.events) {
        sum += event.restFrameCosTheta * event.restFrameCosTheta;
    }
    return sum / static_cast<double>(result.events.size());
}

std::shared_ptr<const DetectorModel> detector(const DetectorParameters& parameters) {
    auto created = DetectorModel::create(parameters);
    REQUIRE(created.has_value());
    return std::make_shared<const DetectorModel>(std::move(*created));
}

} // namespace

TEST_CASE("Spin-polarized sampling reproduces analytic <cos^2 theta>", "[simulation][montecarlo][spin]") {
    constexpr std::size_t n = 20000;
    const double beta = std::sqrt(1.0 - 4.0 * std::pow(physics::constants::electronMass.value() / kMass, 2));
    const double b2 = beta * beta;

    struct Case {
        BosonSpinParity spin;
        PolarizationState polarization;
        double expected;
        double variance;
    };
    // <c^2> and Var(c^2) for W(c): axial m=0 sin^2 -> 1/5, 8/175; axial m=+-1 (1+c^2)/2 -> 2/5;
    // vector m=0 1 - b^2 c^2; vector m=+-1 1 - b^2 (1-c^2)/2; spin-0: isotropic 1/3, 4/45.
    const double vectorL = (2.0 / 3.0 - b2 * 2.0 / 5.0) / (2.0 - b2 * 2.0 / 3.0);
    const double a = 1.0 - b2 / 2.0;
    const double vectorT = (a * 2.0 / 3.0 + (b2 / 2.0) * 2.0 / 5.0) / (a * 2.0 + (b2 / 2.0) * 2.0 / 3.0);
    const Case cases[] = {
        {BosonSpinParity::AxialVector, PolarizationState::Longitudinal, 1.0 / 5.0, 8.0 / 175.0},
        {BosonSpinParity::AxialVector, PolarizationState::Transverse, 2.0 / 5.0, 0.1},
        {BosonSpinParity::Vector, PolarizationState::Longitudinal, vectorL, 0.1},
        {BosonSpinParity::Vector, PolarizationState::Transverse, vectorT, 0.1},
        {BosonSpinParity::Vector, PolarizationState::Unpolarized, 1.0 / 3.0, 4.0 / 45.0},
        {BosonSpinParity::Pseudoscalar, PolarizationState::Unpolarized, 1.0 / 3.0, 4.0 / 45.0},
    };
    for (const auto& testCase : cases) {
        const auto result = runOk(spinOptions(testCase.spin, testCase.polarization, n));
        const double sigma = std::sqrt(testCase.variance / static_cast<double>(n));
        INFO(physics::displayName(testCase.spin) << " / " << physics::displayName(testCase.polarization));
        CHECK_THAT(meanCos2(result), WithinAbs(testCase.expected, 5.0 * sigma));
        CHECK(result.candidateDirections >= result.completedEvents);
        CHECK_THAT(result.electronRestFrameBeta, WithinRel(beta, 1e-14));
    }
}

TEST_CASE("Isotropic default sampling is unchanged by the spin options", "[simulation][montecarlo][spin]") {
    auto isotropic = spinOptions(BosonSpinParity::AxialVector, PolarizationState::Longitudinal, 128);
    isotropic.angularSampling = AngularSampling::IsotropicPhaseSpaceApproximation;
    auto reference = isotropic;
    reference.spinParity = BosonSpinParity::Scalar;
    reference.polarization = PolarizationState::Unpolarized;
    const auto first = runOk(isotropic);
    const auto second = runOk(reference);
    for (std::size_t i = 0; i < first.events.size(); ++i) {
        CHECK(first.events[i].electron == second.events[i].electron);
    }
    CHECK(first.candidateDirections == first.completedEvents);

    auto scalarPolarized = spinOptions(BosonSpinParity::Scalar, PolarizationState::Transverse, 8);
    CHECK(MonteCarloEngine::run(scalarPolarized).error() == PhysicsError::PolarizationNotApplicable);
}

TEST_CASE("Boosted decays conserve four-momentum and keep the helicity-axis angle", "[simulation][montecarlo][boost]") {
    const auto result = runOk(spinOptions(BosonSpinParity::Vector, PolarizationState::Transverse, 512, 50.0));
    for (const auto& event : result.events) {
        const FourVector sum = event.electron + event.positron;
        const double scale = event.parent.energy().value();
        CHECK_THAT(sum.energy().value(), WithinAbs(event.parent.energy().value(), 1e-12 * scale));
        CHECK_THAT(sum.pz().value(), WithinAbs(event.parent.pz().value(), 1e-12 * scale));
        CHECK_THAT(sum.px().value(), WithinAbs(0.0, 1e-12 * scale));
        CHECK_THAT(event.reconstructedMass.value(), WithinRel(kMass, 1e-9));

        const auto boost = event.parent.boostVector();
        REQUIRE(boost.has_value());
        const FourVector rest = event.electron.boosted(boost->inverse());
        CHECK_THAT(rest.pz().value() / rest.momentum().value(), WithinAbs(event.restFrameCosTheta, 1e-9));

        const auto observables = simulation::computePairObservables(event.electron, event.positron, event.parent);
        REQUIRE(observables.has_value());
        CHECK_THAT(observables->energySum.value(), WithinRel(kMass + 50.0, 1e-12));
        CHECK(observables->momentumImbalance.value() < 1e-9);
        CHECK(observables->openingAngleRad < kPi);
    }

    auto isotropicParent = spinOptions(BosonSpinParity::AxialVector, PolarizationState::Longitudinal, 4000, 20.0);
    isotropicParent.parentDirection = simulation::ParentDirectionMode::IsotropicInLab;
    const auto spread = runOk(isotropicParent);
    double meanParentZ = 0.0;
    for (const auto& event : spread.events) {
        CHECK_THAT(event.parent.momentum().value(), WithinRel(parent(20.0).momentum().value(), 1e-12));
        meanParentZ += event.parent.pz().value() / event.parent.momentum().value();
        const auto boost = event.parent.boostVector();
        REQUIRE(boost.has_value());
        const FourVector rest = event.electron.boosted(boost->inverse());
        const double axisCos = rest.momentumVector().dot(event.parent.momentumVector()) /
                               (rest.momentum().value() * event.parent.momentum().value());
        CHECK_THAT(axisCos, WithinAbs(event.restFrameCosTheta, 1e-9));
    }
    meanParentZ /= static_cast<double>(spread.events.size());
    CHECK_THAT(meanParentZ, WithinAbs(0.0, 5.0 * std::sqrt(1.0 / 3.0 / 4000.0)));
}

TEST_CASE("Pair observables for a decay at rest", "[simulation][observables]") {
    const auto result = runOk(spinOptions(BosonSpinParity::Vector, PolarizationState::Unpolarized, 16));
    for (const auto& event : result.events) {
        const auto observables = simulation::computePairObservables(event.electron, event.positron, event.parent);
        REQUIRE(observables.has_value());
        CHECK_THAT(observables->invariantMass.value(), WithinRel(kMass, 1e-12));
        CHECK_THAT(observables->openingAngleRad, WithinAbs(kPi, 1e-7));
        CHECK_THAT(observables->energySum.value(), WithinRel(kMass, 1e-14));
        CHECK_THAT(observables->energyAsymmetry, WithinAbs(0.0, 1e-14));
        CHECK_THAT(observables->electronEnergy.value(), WithinRel(kMass / 2.0, 1e-14));
    }
}

TEST_CASE("Detector parameters are validated", "[simulation][detector][errors]") {
    DetectorParameters parameters;
    parameters.efficiency = 1.5;
    CHECK(DetectorModel::create(parameters).error() == PhysicsError::InvalidDetectorModel);
    parameters = {};
    parameters.acceptanceMinPolarRad = 2.0;
    parameters.acceptanceMaxPolarRad = 1.0;
    CHECK(DetectorModel::create(parameters).error() == PhysicsError::InvalidDetectorModel);
    parameters = {};
    parameters.angularResolutionRad = -0.1;
    CHECK(DetectorModel::create(parameters).error() == PhysicsError::InvalidDetectorModel);
    parameters = {};
    parameters.deadRegions.push_back({1.0, 0.5, -1.0, 1.0});
    CHECK(DetectorModel::create(parameters).error() == PhysicsError::InvalidDetectorModel);
    parameters = {};
    parameters.kineticEnergyThreshold = core::Energy{-1.0};
    CHECK(DetectorModel::create(parameters).error() == PhysicsError::InvalidDetectorModel);
    CHECK(DetectorModel::create(DetectorParameters{}).has_value());
}

TEST_CASE("Ideal detector reconstructs truth and never perturbs the truth stream", "[simulation][detector]") {
    auto withDetector = spinOptions(BosonSpinParity::AxialVector, PolarizationState::Transverse, 300, 5.0);
    withDetector.detector = detector(DetectorParameters{});
    const auto truthOnly = runOk(spinOptions(BosonSpinParity::AxialVector, PolarizationState::Transverse, 300, 5.0));
    const auto ideal = runOk(withDetector);
    CHECK(ideal.detectorApplied);
    CHECK(ideal.reconstructedEvents() == 300);
    for (std::size_t i = 0; i < ideal.events.size(); ++i) {
        CHECK(ideal.events[i].electron == truthOnly.events[i].electron);
        CHECK(ideal.events[i].isReconstructed());
        CHECK(ideal.events[i].detectedElectron == ideal.events[i].electron);
        CHECK(ideal.events[i].detectedPositron == ideal.events[i].positron);
    }
}

TEST_CASE("Detector response is reproducible across thread counts", "[simulation][detector][reproducibility]") {
    DetectorParameters parameters;
    parameters.angularResolutionRad = 0.01;
    parameters.relativeEnergyResolution = 0.05;
    parameters.efficiency = 0.9;
    auto options = spinOptions(BosonSpinParity::Vector, PolarizationState::Longitudinal, 400, 10.0);
    options.detector = detector(parameters);
    options.threadCount = 1;
    const auto single = runOk(options);
    options.threadCount = 6;
    const auto multiple = runOk(options);
    CHECK(single.detectorOutcomeCounts == multiple.detectorOutcomeCounts);
    for (std::size_t i = 0; i < single.events.size(); ++i) {
        CHECK(single.events[i].detectorOutcome == multiple.events[i].detectorOutcome);
        CHECK(single.events[i].detectedElectron == multiple.events[i].detectedElectron);
    }
}

TEST_CASE("Energy smearing broadens the reconstructed mass by sigma_E / sqrt(2)", "[simulation][detector][smearing]") {
    constexpr std::size_t n = 20000;
    DetectorParameters parameters;
    parameters.relativeEnergyResolution = 0.05;
    auto options = spinOptions(BosonSpinParity::Vector, PolarizationState::Unpolarized, n);
    options.detector = detector(parameters);
    const auto result = runOk(options);
    REQUIRE(result.reconstructedEvents() == n);

    double sum = 0.0;
    double sumSquares = 0.0;
    double maximumImbalance = 0.0;
    for (const auto& event : result.events) {
        const auto observables = simulation::computePairObservables(event.detectedElectron, event.detectedPositron, event.parent);
        REQUIRE(observables.has_value());
        const double relative = observables->invariantMass.value() / kMass;
        sum += relative;
        sumSquares += relative * relative;
        maximumImbalance = std::max(maximumImbalance, observables->momentumImbalance.value());
    }
    constexpr double count = static_cast<double>(n);
    const double mean = sum / count;
    const double sigma = std::sqrt(sumSquares / count - mean * mean);
    // For back-to-back ultra-relativistic leptons m_rec ~= m sqrt((1 + d1)(1 + d2)).
    CHECK_THAT(sigma, WithinRel(0.05 / std::sqrt(2.0), 0.1));
    CHECK_THAT(mean, WithinAbs(1.0, 0.005));
    CHECK(maximumImbalance > 0.0);
}

TEST_CASE("Acceptance, dead regions, threshold and efficiency remove events", "[simulation][detector][acceptance]") {
    constexpr std::size_t n = 20000;
    auto options = spinOptions(BosonSpinParity::Vector, PolarizationState::Unpolarized, n);

    DetectorParameters window;
    window.acceptanceMinPolarRad = kPi / 3.0;
    window.acceptanceMaxPolarRad = 2.0 * kPi / 3.0;
    options.detector = detector(window);
    const auto windowed = runOk(options);
    // Back-to-back at rest: both leptons accepted iff |cos theta| <= 1/2, probability 1/2.
    constexpr double count = static_cast<double>(n);
    const double accepted = static_cast<double>(windowed.reconstructedEvents()) / count;
    CHECK_THAT(accepted, WithinAbs(0.5, 5.0 * std::sqrt(0.25 / count)));
    for (const auto& event : windowed.events) {
        if (event.isReconstructed()) {
            const double cosTheta = event.detectedElectron.pz().value() / event.detectedElectron.momentum().value();
            CHECK(std::abs(cosTheta) <= 0.5 + 1e-12);
        }
    }
    std::size_t total = 0;
    for (const auto outcomeCount : windowed.detectorOutcomeCounts) {
        total += outcomeCount;
    }
    CHECK(total == n);

    DetectorParameters dead;
    dead.deadRegions.push_back({0.0, kPi / 2.0, -kPi, kPi});
    options.detector = detector(dead);
    const auto upperHemisphereDead = runOk(options);
    CHECK(upperHemisphereDead.reconstructedEvents() == 0);
    CHECK(upperHemisphereDead.detectorOutcomeCounts[static_cast<std::size_t>(DetectorOutcome::DeadRegion)] == n);

    DetectorParameters threshold;
    threshold.kineticEnergyThreshold = core::Energy{kMass};
    options.detector = detector(threshold);
    const auto belowThreshold = runOk(options);
    CHECK(belowThreshold.detectorOutcomeCounts[static_cast<std::size_t>(DetectorOutcome::BelowEnergyThreshold)] == n);

    DetectorParameters halfEfficient;
    halfEfficient.efficiency = 0.5;
    options.detector = detector(halfEfficient);
    const auto efficiency = runOk(options);
    const double pairEfficiency = static_cast<double>(efficiency.reconstructedEvents()) / count;
    CHECK_THAT(pairEfficiency, WithinAbs(0.25, 5.0 * std::sqrt(0.25 * 0.75 / count)));
}

TEST_CASE("Event observables select truth or reconstructed detector-level events", "[simulation][observables][detector]") {
    constexpr std::size_t n = 2000;
    auto options = spinOptions(BosonSpinParity::Vector, PolarizationState::Unpolarized, n);
    DetectorParameters window;
    window.acceptanceMinPolarRad = kPi / 3.0;
    window.acceptanceMaxPolarRad = 2.0 * kPi / 3.0;
    options.detector = detector(window);
    const auto result = runOk(options);
    REQUIRE(result.reconstructedEvents() > 0);
    REQUIRE(result.reconstructedEvents() < n);

    using simulation::EventLevel;
    using simulation::EventObservable;
    const auto truthOpening = simulation::eventObservableValues(result, EventObservable::OpeningAngleDeg, EventLevel::Truth);
    const auto truthEnergy = simulation::eventObservableValues(result, EventObservable::ElectronEnergy, EventLevel::Truth);
    const auto truthMass = simulation::eventObservableValues(result, EventObservable::InvariantMass, EventLevel::Truth);
    const auto detectedCosine = simulation::eventObservableValues(result, EventObservable::ElectronPolarCosine, EventLevel::Detector);
    const auto reconstructedRestFrame = simulation::eventObservableValues(result, EventObservable::RestFrameCosTheta, EventLevel::Detector);
    REQUIRE(truthOpening.has_value());
    REQUIRE(truthEnergy.has_value());
    REQUIRE(truthMass.has_value());
    REQUIRE(detectedCosine.has_value());
    REQUIRE(reconstructedRestFrame.has_value());
    CHECK(truthOpening->size() == n);
    CHECK(detectedCosine->size() == result.reconstructedEvents());
    CHECK(reconstructedRestFrame->size() == result.reconstructedEvents());
    for (std::size_t i = 0; i < n; ++i) {
        // Decay at rest: back-to-back leptons sharing the parent mass equally.
        CHECK_THAT((*truthOpening)[i], WithinAbs(180.0, 1e-5));
        CHECK_THAT((*truthEnergy)[i], WithinRel(kMass / 2.0, 1e-12));
        CHECK((*truthMass)[i] == result.events[i].reconstructedMass.value());
    }
    for (const double cosine : *detectedCosine) {
        CHECK(std::abs(cosine) <= 0.5 + 1e-12);
    }

    auto truthOnlyOptions = spinOptions(BosonSpinParity::Vector, PolarizationState::Unpolarized, 10);
    const auto truthOnly = runOk(truthOnlyOptions);
    const auto noDetector = simulation::eventObservableValues(truthOnly, EventObservable::EnergySum, EventLevel::Detector);
    REQUIRE(noDetector.has_value());
    CHECK(noDetector->empty());
}

TEST_CASE("Experiment converts reaction, model and detector into Monte Carlo options", "[simulation][experiment]") {
    physics::BosonParameters parameters;
    parameters.mass = core::Mass{kMass};
    auto model = physics::X17Model::create(BosonSpinParity::AxialVector, parameters);
    REQUIRE(model.has_value());

    simulation::Experiment experiment;
    experiment.name = "test";
    experiment.model = std::shared_ptr<const physics::BosonModel>(std::move(*model));
    experiment.reaction.parentKineticEnergy = core::Energy{3.0};
    experiment.polarization = PolarizationState::Longitudinal;
    experiment.numberOfEvents = 10;
    experiment.randomSeed = 5;
    const auto options = simulation::toMonteCarloOptions(experiment, 2);
    REQUIRE(options.has_value());
    CHECK(options->spinParity == BosonSpinParity::AxialVector);
    CHECK(options->polarization == PolarizationState::Longitudinal);
    CHECK_THAT(options->parent.energy().value(), WithinRel(kMass + 3.0, 1e-15));
    const auto mass = options->parent.invariantMass();
    REQUIRE(mass.has_value());
    CHECK_THAT(mass->value(), WithinRel(kMass, 1e-12));
    CHECK(runOk(*options).events.size() == 10);

    CHECK(simulation::parentFourMomentum(core::Mass{kMass}, core::Energy{-1.0}).error() == PhysicsError::InvalidParameter);
    experiment.model.reset();
    CHECK(simulation::toMonteCarloOptions(experiment, 1).error() == PhysicsError::InvalidParameter);
}

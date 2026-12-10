#include "persistence/ProjectFile.h"
#include "controllers/ApplicationController.h"

#include <catch2/catch_test_macros.hpp>
#include <nlohmann/json.hpp>

#include <chrono>
#include <limits>
#include <thread>

using namespace x17;

namespace {

persistence::ProjectDocument sampleProject() {
    persistence::ProjectDocument document;
    document.theme = models::ThemePreference::Dark;
    document.hypothesis.mass = {
        core::Mass{17.25}, core::Provenance::HypotheticalParameter};
    document.hypothesis.electronCoupling = models::TaggedValue<core::Coupling>{
        core::Coupling{0.001}, core::Provenance::UserInput};
    document.experiments.push_back({
        .isotope = "user isotope",
        .transition = "user transition",
        .beamEnergyMeV = 12.0,
        .detectorResolutionMeV = 0.3,
        .angularAcceptance = 0.8,
        .eventCount = 10000,
        .expectedH0YieldPerEvent = 0.0001,
        .expectedH1YieldPerEvent = 0.0002,
        .predictionBasis = "user-supplied assumptions"});
    document.datasetReferences.push_back("C:\\data\\nuclear.json");
    document.completedMonteCarloEvents = 500;
    document.lastSimulation = persistence::SimulationRunMetadata{
        .status = "Cancelled",
        .randomSeed = 17,
        .requestedEvents = 1000,
        .completedEvents = 500,
        .parentMassMeV = 17.25};
    return document;
}

} // namespace

TEST_CASE("Project JSON round-trips settings, tagged model parameters, experiments and metadata",
          "[persistence][project]") {
    const auto document = sampleProject();
    const auto text = persistence::ProjectFile::serialize(document);
    REQUIRE(text.has_value());
    const auto json = nlohmann::json::parse(*text);
    CHECK(json.at("formatVersion") == "1.0");
    CHECK(json.at("models").at("x17").at("mass").at("provenance") == "HYPOTHETICAL");
    CHECK(json.at("layoutPreferences").at("theme") == "Dark");
    CHECK(json.at("experiments").size() == 1);
    CHECK(json.at("resultsMetadata").at("lastSimulation").at("status") == "Cancelled");

    const auto parsed = persistence::ProjectFile::parse(*text);
    REQUIRE(parsed.has_value());
    CHECK(parsed->theme == document.theme);
    CHECK(parsed->hypothesis.spinParity == document.hypothesis.spinParity);
    CHECK(parsed->hypothesis.mass.value.value() == 17.25);
    CHECK(parsed->hypothesis.mass.provenance == core::Provenance::HypotheticalParameter);
    REQUIRE(parsed->hypothesis.electronCoupling.has_value());
    CHECK(parsed->hypothesis.electronCoupling->value.value() == 0.001);
    CHECK(parsed->hypothesis.electronCoupling->provenance == core::Provenance::UserInput);
    CHECK(parsed->experiments == document.experiments);
    CHECK(parsed->datasetReferences == document.datasetReferences);
    REQUIRE(parsed->lastSimulation.has_value());
    CHECK(parsed->lastSimulation->status == "Cancelled");
    CHECK(parsed->lastSimulation->completedEvents == 500);
}

TEST_CASE("Project parser rejects malformed, oversized, unsupported and invalid project data",
          "[persistence][project][validation]") {
    CHECK(persistence::ProjectFile::parse("").error() == persistence::ProjectFileError::EmptyInput);
    CHECK(persistence::ProjectFile::parse("{").error() == persistence::ProjectFileError::InvalidJson);
    CHECK(persistence::ProjectFile::parse(std::string(persistence::ProjectFile::MaximumFileBytes + 1, ' ')).error() ==
        persistence::ProjectFileError::FileTooLarge);
    CHECK(persistence::ProjectFile::serialize(persistence::ProjectDocument{
        .hypothesis = models::X17Hypothesis{.mass = {core::Mass{0.0}, core::Provenance::HypotheticalParameter}}})
        .error() == persistence::ProjectFileError::InvalidField);

    auto text = *persistence::ProjectFile::serialize(sampleProject());
    auto json = nlohmann::json::parse(text);
    json["formatVersion"] = "2.0";
    CHECK(persistence::ProjectFile::parse(json.dump()).error() ==
        persistence::ProjectFileError::UnsupportedFormatVersion);

    json = nlohmann::json::parse(text);
    json["models"]["x17"]["mass"]["unit"] = "MeV";
    CHECK(persistence::ProjectFile::parse(json.dump()).error() == persistence::ProjectFileError::InvalidField);

    json = nlohmann::json::parse(text);
    json["experiments"][0]["expectedH1YieldPerEvent"] = std::numeric_limits<double>::quiet_NaN();
    CHECK(persistence::ProjectFile::parse(json.dump()).error() == persistence::ProjectFileError::InvalidField);

    json = nlohmann::json::parse(text);
    json["experiments"][0]["eventCount"] = 10.5;
    CHECK(persistence::ProjectFile::parse(json.dump()).error() == persistence::ProjectFileError::InvalidField);
}

TEST_CASE("Reports preserve unavailable analysis status and simulation manifest records incomplete status",
          "[persistence][reports][manifest]") {
    auto document = sampleProject();
    const auto report = nlohmann::json::parse(persistence::ProjectFile::reportJson(document));
    CHECK(report.at("fitQuality") == "Not run");
    CHECK(report.at("significance") == "Not calculated");
    CHECK(report.at("modelTested").at("status") == "HYPOTHETICAL");
    CHECK(report.at("simulationMetadata").at("status") == "Cancelled");

    const auto csv = persistence::ProjectFile::reportCsv(document);
    CHECK(csv.starts_with("section,field,value,unit,provenance\r\n"));
    CHECK(csv.find("\"Not calculated\"") != std::string::npos);
    CHECK(csv.find("USER INPUT; predicted yields") != std::string::npos);

    const auto manifest = persistence::ProjectFile::simulationManifestJson(
        document, core::buildInfo(), "2026-12-09T00:00:00Z");
    REQUIRE(manifest.has_value());
    const auto manifestJson = nlohmann::json::parse(*manifest);
    CHECK(manifestJson.at("simulation").at("status") == "Cancelled");
    CHECK(manifestJson.at("simulation").at("completedEvents") == 500);
    CHECK(manifestJson.at("software").at("gitCommit").is_null());

    document.lastSimulation.reset();
    CHECK(persistence::ProjectFile::simulationManifestJson(
        document, core::buildInfo(), "2026-12-09T00:00:00Z").error() ==
        persistence::ProjectFileError::NoSimulationMetadata);
}

TEST_CASE("Project restore is validated and restores configuration without restoring result payloads",
          "[persistence][project][restore]") {
    controllers::ApplicationController application;
    REQUIRE(application.simulation().start(64, 17, 1).has_value());
    const auto runDeadline = std::chrono::steady_clock::now() + std::chrono::seconds{5};
    while (application.simulation().snapshot().status == controllers::SimulationRunStatus::Running &&
        std::chrono::steady_clock::now() < runDeadline) {
        std::this_thread::sleep_for(std::chrono::milliseconds{1});
    }
    REQUIRE(application.simulation().snapshot().result != nullptr);

    auto document = sampleProject();
    const auto restored = application.restoreProject(document);
    REQUIRE(restored.has_value());
    CHECK(application.workspace().x17.mass.value.value() == 17.25);
    CHECK(application.settings().theme() == models::ThemePreference::Dark);
    CHECK(application.experimentDesigner().candidates() == document.experiments);
    CHECK(application.workspace().completedMonteCarloEvents.load() == 0);
    CHECK(application.simulation().snapshot().status == controllers::SimulationRunStatus::Idle);
    CHECK(application.simulation().snapshot().result == nullptr);

    const auto savedAgain = application.projectDocument();
    CHECK(savedAgain.completedMonteCarloEvents == 500);
    REQUIRE(savedAgain.lastSimulation.has_value());
    CHECK(savedAgain.lastSimulation->status == "Cancelled");
    CHECK_FALSE(savedAgain.lastSimulation->resultPayloadAvailable);
    CHECK(savedAgain.datasetReferences == document.datasetReferences);

    auto invalid = document;
    invalid.hypothesis.mass.value = core::Mass{0.0};
    const auto rejected = application.restoreProject(invalid);
    REQUIRE_FALSE(rejected.has_value());
    CHECK(application.workspace().x17.mass.value.value() == 17.25);
    CHECK(application.experimentDesigner().candidates() == document.experiments);
}

TEST_CASE("Project files persist simulation settings and read files written before they existed",
          "[persistence][project][simulation]") {
    auto document = sampleProject();
    document.hypothesis.spinParity = models::SpinParity::AxialVector;
    auto& settings = document.simulationSettings;
    settings.angularSampling = simulation::AngularSampling::SpinPolarizationModel;
    settings.polarization = physics::PolarizationState::Transverse;
    settings.parentKineticEnergyMeV = 4.5;
    settings.parentDirection = simulation::ParentDirectionMode::IsotropicInLab;
    simulation::DetectorParameters detector;
    detector.angularResolutionRad = 0.004;
    detector.relativeEnergyResolution = 0.03;
    detector.acceptanceMinPolarRad = 0.2;
    detector.acceptanceMaxPolarRad = 2.9;
    detector.efficiency = 0.85;
    detector.deadRegions.push_back({1.0, 1.2, -0.5, 0.5});
    detector.kineticEnergyThreshold = core::Energy{0.5};
    settings.detector = detector;
    document.lastSimulation->settings = settings;
    document.lastSimulation->spinParity = models::SpinParity::AxialVector;

    const auto text = persistence::ProjectFile::serialize(document);
    REQUIRE(text.has_value());
    const auto parsed = persistence::ProjectFile::parse(*text);
    REQUIRE(parsed.has_value());
    const auto& restored = parsed->simulationSettings;
    CHECK(restored.angularSampling == simulation::AngularSampling::SpinPolarizationModel);
    CHECK(restored.polarization == physics::PolarizationState::Transverse);
    CHECK(restored.parentKineticEnergyMeV == 4.5);
    CHECK(restored.parentDirection == simulation::ParentDirectionMode::IsotropicInLab);
    REQUIRE(restored.detector.has_value());
    CHECK(restored.detector->angularResolutionRad == 0.004);
    CHECK(restored.detector->relativeEnergyResolution == 0.03);
    CHECK(restored.detector->acceptanceMinPolarRad == 0.2);
    CHECK(restored.detector->acceptanceMaxPolarRad == 2.9);
    CHECK(restored.detector->efficiency == 0.85);
    CHECK(restored.detector->kineticEnergyThreshold.value() == 0.5);
    REQUIRE(restored.detector->deadRegions.size() == 1);
    CHECK(restored.detector->deadRegions.front().thetaMaxRad == 1.2);
    CHECK(restored.detector->deadRegions.front().phiMinRad == -0.5);
    REQUIRE(parsed->lastSimulation.has_value());
    REQUIRE(parsed->lastSimulation->settings.has_value());
    CHECK(parsed->lastSimulation->settings->polarization == physics::PolarizationState::Transverse);
    CHECK(parsed->lastSimulation->spinParity == models::SpinParity::AxialVector);

    const auto manifest = persistence::ProjectFile::simulationManifestJson(
        document, core::buildInfo(), "2026-12-09T00:00:00Z");
    REQUIRE(manifest.has_value());
    const auto manifestJson = nlohmann::json::parse(*manifest);
    CHECK(manifestJson.at("simulation").at("angularSampling") == "SpinPolarizationModel");
    CHECK(manifestJson.at("simulation").at("polarization") == "Transverse");
    CHECK(manifestJson.at("physicsParameters").at("parentKinematics").at("kineticEnergyMeV") == 4.5);
    CHECK(manifestJson.at("detectorParameters").at("model") == "ParametricSimplified");
    CHECK(manifestJson.at("detectorParameters").at("provenance") == "USER INPUT");

    auto json = nlohmann::json::parse(*text);
    json["simulationSettings"] = {{"angularSampling", "IsotropicPhaseSpaceApproximation"}};
    json["resultsMetadata"]["lastSimulation"].erase("settings");
    json["resultsMetadata"]["lastSimulation"].erase("spinParity");
    const auto older = persistence::ProjectFile::parse(json.dump());
    REQUIRE(older.has_value());
    CHECK(older->simulationSettings.angularSampling == simulation::AngularSampling::IsotropicPhaseSpaceApproximation);
    CHECK(older->simulationSettings.parentKineticEnergyMeV == 0.0);
    CHECK_FALSE(older->simulationSettings.detector.has_value());
    REQUIRE(older->lastSimulation.has_value());
    CHECK_FALSE(older->lastSimulation->settings.has_value());

    auto spinZero = document;
    spinZero.hypothesis.spinParity = models::SpinParity::Scalar;
    CHECK(persistence::ProjectFile::serialize(spinZero).error() == persistence::ProjectFileError::InvalidField);
    json = nlohmann::json::parse(*text);
    json["models"]["x17"]["spinParity"] = nlohmann::json::parse(*persistence::ProjectFile::serialize(sampleProject()))
        .at("models").at("x17").at("spinParity");
    json["simulationSettings"]["detector"]["acceptanceMinPolarRad"] = 3.0;
    CHECK(persistence::ProjectFile::parse(json.dump()).error() == persistence::ProjectFileError::InvalidField);
}

TEST_CASE("Simulation controller validates settings and runs with a detector", "[controllers][simulation][detector]") {
    controllers::ApplicationController application;
    auto scalar = application.x17Parameters().current();
    scalar.spinParity = models::SpinParity::Scalar;
    REQUIRE(application.x17Parameters().apply(scalar).applied);
    models::SimulationSettings settings;
    settings.angularSampling = simulation::AngularSampling::SpinPolarizationModel;
    settings.polarization = physics::PolarizationState::Longitudinal;
    CHECK(application.simulation().start(16, 17, 1, settings).error() ==
          controllers::SimulationControllerError::PolarizationNotApplicable);
    settings.polarization = physics::PolarizationState::Unpolarized;
    settings.parentKineticEnergyMeV = -1.0;
    CHECK(application.simulation().start(16, 17, 1, settings).error() ==
          controllers::SimulationControllerError::InvalidParentKinematics);
    settings.parentKineticEnergyMeV = 2.0;
    simulation::DetectorParameters invalid;
    invalid.acceptanceMinPolarRad = 2.0;
    invalid.acceptanceMaxPolarRad = 1.0;
    settings.detector = invalid;
    CHECK(application.simulation().start(16, 17, 1, settings).error() ==
          controllers::SimulationControllerError::InvalidDetectorSettings);
    CHECK(application.simulation().settings().angularSampling ==
          simulation::AngularSampling::IsotropicPhaseSpaceApproximation);

    simulation::DetectorParameters detector;
    detector.relativeEnergyResolution = 0.02;
    detector.efficiency = 0.9;
    settings.detector = detector;
    REQUIRE(application.simulation().start(200, 17, 2, settings).has_value());
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds{10};
    auto snapshot = application.simulation().snapshot();
    while (snapshot.status == controllers::SimulationRunStatus::Running && std::chrono::steady_clock::now() < deadline) {
        std::this_thread::sleep_for(std::chrono::milliseconds{2});
        snapshot = application.simulation().snapshot();
    }
    REQUIRE(snapshot.status == controllers::SimulationRunStatus::Completed);
    REQUIRE(snapshot.result != nullptr);
    CHECK(snapshot.result->detectorApplied);
    CHECK(snapshot.result->angularSampling == simulation::AngularSampling::SpinPolarizationModel);
    CHECK(snapshot.result->reconstructedEvents() < 200);
    CHECK(snapshot.spinParity == models::SpinParity::Scalar);
    CHECK(snapshot.settings.parentKineticEnergyMeV == 2.0);
    for (const auto& event : snapshot.result->events) {
        CHECK(event.parent.momentumVector().norm() > 0.0);
    }

    const auto saved = application.projectDocument();
    REQUIRE(saved.simulationSettings.detector.has_value());
    CHECK(saved.simulationSettings.detector->efficiency == 0.9);
    REQUIRE(saved.lastSimulation.has_value());
    REQUIRE(saved.lastSimulation->settings.has_value());
    CHECK(saved.lastSimulation->spinParity == models::SpinParity::Scalar);
}
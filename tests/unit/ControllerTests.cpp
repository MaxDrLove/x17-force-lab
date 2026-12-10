#include "controllers/ApplicationController.h"
#include "controllers/FifthForceController.h"
#include "controllers/DataExplorerController.h"
#include "physics/Constants.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <format>
#include <numbers>
#include <set>
#include <string>
#include <thread>
#include <variant>
#include <nlohmann/json.hpp>

using namespace x17;
using controllers::PageId;
using core::ValidationSeverity;

namespace {

bool hasSeverity(const std::vector<core::ValidationMessage>& msgs, std::string_view field, ValidationSeverity s) {
    return std::ranges::any_of(msgs, [&](const auto& m) { return m.field == field && m.severity == s; });
}

} // namespace

TEST_CASE("Observed count comparison preserves its inputs and rejects fitted or missing counts",
          "[controllers][control-region]") {
    using controllers::StatisticalController;
    const auto report = StatisticalController::observedOnOffReport(6, 2, .5, 20);
    REQUIRE(report);
    CHECK(report->contains("observed on/off: 6/2"));
    CHECK(report->contains("p (nominal): 0.019661637 | p at upper transfer: 0.036021531"));
    CHECK_FALSE(StatisticalController::observedOnOffReport(1.5, 2, .5, 20));
    CHECK_FALSE(StatisticalController::observedOnOffReport(1, -1, .5, 20));
    CHECK_FALSE(StatisticalController::observedOnOffReport(1, 1, .5, -1));
}

TEST_CASE("Navigation catalogue contains the 13 application pages", "[controllers][navigation]") {
    const controllers::NavigationController nav;
    REQUIRE(nav.pages().size() == 13);

    std::set<std::string_view> tags;
    for (const auto& p : nav.pages()) {
        CHECK_FALSE(p.title.empty());
        CHECK_FALSE(p.glyph.empty());
        CHECK(nav.descriptor(p.id).tag == p.tag);
        CHECK(nav.findByTag(p.tag) == p.id);
        tags.insert(p.tag);
    }
    CHECK(tags.size() == 13);
    CHECK_FALSE(nav.findByTag("does-not-exist").has_value());
}

TEST_CASE("Data explorer pages preserve provenance, missing values and exact event selection", "[controllers][data-explorer]") {
    using Explorer = controllers::DataExplorerController;
    using View = controllers::DataView;
    const auto published = Explorer::page(View::PublishedMasses, 0, nullptr, nullptr);
    REQUIRE(published);
    CHECK(published->rows.size() == 3);
    CHECK(published->provenance == core::Provenance::PublishedParameter);
    CHECK(published->rows[2][0] == "2209.10795v2");
    const auto exported = nlohmann::json::parse(Explorer::json(*published));
    CHECK(exported["rows"][2][2] == "17.03");
    CHECK(exported["provenance"] == "PUBLISHED PARAMETER");
    CHECK_FALSE(Explorer::page(View::PublishedMasses, 3, nullptr, nullptr));
    const auto evidence = Explorer::page(View::EvidenceCatalogue, 0, nullptr, nullptr);
    REQUIRE(evidence);
    CHECK(evidence->rows.size() == data::evidenceCatalogue().size());
    CHECK(Explorer::text(*evidence).find("MEG II") != std::string::npos);
    CHECK(Explorer::text(*evidence).find("THEORY") != std::string::npos);
    const auto empty = Explorer::page(View::NuclearTransitions, 0, nullptr, nullptr);
    REQUIRE(empty);
    CHECK(empty->rows.empty());
    data::NuclearDataset dataset;
    dataset.name = "Unit-test fixture";
    dataset.source = "User input with \"quotes\"";
    dataset.provenance = core::Provenance::UserInput;
    dataset.version = "test-1";
    dataset.transitions.push_back({.isotope = "He-4", .protonNumber = 2, .neutronNumber = 2});
    const auto nuclear = Explorer::page(View::NuclearTransitions, 0, &dataset, nullptr);
    REQUIRE(nuclear);
    CHECK(nuclear->rows[0][3] == "Not provided");
    CHECK(nuclear->rows[0][4] == "Not provided");
    CHECK(nlohmann::json::parse(Explorer::json(*nuclear))["source"] == dataset.source);
    const auto parent = physics::FourVector::atRest(core::Mass{17.0});
    REQUIRE(parent);
    const auto run = simulation::MonteCarloEngine::run({.parent = *parent, .numberOfEvents = 250, .randomSeed = 17});
    REQUIRE(run);
    const auto first = Explorer::page(View::SimulatedEvents, 0, nullptr, &*run);
    const auto last = Explorer::page(View::SimulatedEvents, 200, nullptr, &*run);
    REQUIRE(first);
    REQUIRE(last);
    CHECK(first->rows.size() == 100);
    CHECK(last->rows.size() == 50);
    CHECK(last->rows.front()[0] == "200");
    CHECK(last->rows.back()[0] == "249");
    CHECK(last->rows.front()[4] == "Not applied");
    CHECK(last->rows.front()[5] == "Not available");
    CHECK(last->provenance == core::Provenance::SimulatedData);
    CHECK(last->source.find("seed 17") != std::string::npos);
    CHECK_FALSE(Explorer::page(View::SimulatedEvents, 250, nullptr, &*run));
}

TEST_CASE("Session research reaches reports without changing the configured hypothesis", "[controllers][research][persistence]") {
    controllers::ApplicationController app;
    CHECK(app.sessionAnalyses().empty());
    CHECK_FALSE(app.simulationFigureSvg());
    REQUIRE(app.statistics().startResearch({}));
    auto snapshot = app.statistics().researchSnapshot();
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds{30};
    while (snapshot.status == services::JobStatus::Running && std::chrono::steady_clock::now() < deadline) {
        std::this_thread::sleep_for(std::chrono::milliseconds{5});
        snapshot = app.statistics().researchSnapshot();
    }
    REQUIRE(snapshot.status == services::JobStatus::Completed);
    const auto sections = app.sessionAnalyses();
    REQUIRE(sections.size() == 1);
    CHECK(sections[0].status == "Completed");
    CHECK(sections[0].details.find("1504.01527v1") != std::string::npos);
    CHECK(app.workspace().x17.mass.value.value() == 16.9);
    CHECK(app.workspace().fitStatus == models::FitStatus::NotRun);
    const auto json = nlohmann::json::parse(persistence::ProjectFile::reportJson(app.projectDocument(), sections));
    CHECK(json["sessionAnalyses"][0]["details"] == snapshot.result->report);
    CHECK(persistence::ProjectFile::reportCsv(app.projectDocument(), sections).find("Published-mass research") != std::string::npos);
    CHECK(app.summaryText().find("X17 remains hypothetical") != std::string::npos);
    REQUIRE(app.simulation().start(64, 17, 1));
    const auto simulationDeadline = std::chrono::steady_clock::now() + std::chrono::seconds{5};
    auto simulation = app.simulation().snapshot();
    while (simulation.status == controllers::SimulationRunStatus::Running &&
           std::chrono::steady_clock::now() < simulationDeadline) {
        std::this_thread::sleep_for(std::chrono::milliseconds{5});
        simulation = app.simulation().snapshot();
    }
    REQUIRE(simulation.status == controllers::SimulationRunStatus::Completed);
    const auto figure = app.simulationFigureSvg();
    REQUIRE(figure);
    CHECK(figure->find("<svg") != std::string::npos);
    CHECK(figure->find("64 recorded events of 64; seed 17") != std::string::npos);
    CHECK(figure->find("SIMULATION") != std::string::npos);
}

TEST_CASE("Research controller runs published-data search and physics tests with cancellable jobs", "[controllers][research]") {
    controllers::StatisticalController controller;
    REQUIRE(controller.startResearch({}));
    auto snapshot = controller.researchSnapshot();
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds{30};
    while (snapshot.status == services::JobStatus::Running && std::chrono::steady_clock::now() < deadline) {
        std::this_thread::sleep_for(std::chrono::milliseconds{5});
        snapshot = controller.researchSnapshot();
    }
    REQUIRE(snapshot.status == services::JobStatus::Completed);
    REQUIRE(snapshot.result);
    CHECK(snapshot.completed == 100);
    CHECK(snapshot.result->research.converged);
    CHECK(snapshot.result->research.sensitivity.size() == 6);
    CHECK(snapshot.result->exploration.audit.size() == data::evidenceCatalogue().size());
    CHECK(snapshot.result->exploration.familyFits.size() == 36);
    REQUIRE(snapshot.result->exploration.couplingScans.size() == 2);
    CHECK(snapshot.result->exploration.couplingScans[0].points.size() == 121);
    REQUIRE(snapshot.result->validations.size() == 5);
    for (const auto& check : snapshot.result->validations) {
        CHECK(check.status == diagnostics::ValidationStatus::Pass);
    }
    CHECK(snapshot.result->report.contains("5 physics checks executed: 5 PASS, 0 WARNING, 0 FAIL"));
    for (const auto question : {"Standard Model backgrounds versus a new particle", "Spin/parity and branching fractions",
                               "Independent replication and global significance", "A fifth force"}) {
        CHECK(snapshot.result->report.contains(std::format("EXPERIMENTAL DATA REQUIRED - {}", question)));
    }
    CHECK(snapshot.result->report.find("NOT the existence of X17") != std::string::npos);
    CHECK(snapshot.result->report.find("seed 17") != std::string::npos);
    CHECK_FALSE(controllers::StatisticalController::runResearch({.maximumDepth = 2.5}));
    CHECK(controllers::StatisticalController::runResearch({.couplingPoints = 2.5}).error() ==
        statistics::ResearchError::InvalidExplorationOptions);
    std::stop_source source;
    const auto cancelled = controllers::StatisticalController::runResearch({}, source.get_token(),
        [&source](std::size_t completed, std::size_t) {
            if (completed >= 50) {
                source.request_stop();
            }
        });
    CHECK_FALSE(cancelled);
    CHECK(cancelled.error() == statistics::ResearchError::Cancelled);
    REQUIRE(controller.startResearch({.maximumDepth = 0}));
    const auto failureDeadline = std::chrono::steady_clock::now() + std::chrono::seconds{5};
    do {
        std::this_thread::sleep_for(std::chrono::milliseconds{5});
        snapshot = controller.researchSnapshot();
    } while (snapshot.status == services::JobStatus::Running && std::chrono::steady_clock::now() < failureDeadline);
    CHECK(snapshot.status == services::JobStatus::Failed);
    CHECK_FALSE(snapshot.result);
    CHECK(snapshot.error == statistics::ResearchError::InvalidOptions);
}

TEST_CASE("Navigation search is case-insensitive and requires all terms", "[controllers][navigation]") {
    const controllers::NavigationController nav;
    CHECK(nav.search("").empty());
    CHECK(nav.search("   ").empty());

    const auto mc = nav.search("MONTE carlo");
    REQUIRE(mc.size() == 1);
    CHECK(mc.front() == PageId::EventSimulator);

    const auto yukawa = nav.search("yukawa");
    CHECK(std::ranges::find(yukawa, PageId::X17Explorer) != yukawa.end());
    CHECK(std::ranges::find(yukawa, PageId::FifthForce) != yukawa.end());

    CHECK(nav.search("yukawa xyzzy").empty());
}

TEST_CASE("Dashboard initial state reports no fabricated results", "[controllers][dashboard]") {
    const controllers::ApplicationController app;
    const auto s = app.dashboard().snapshot();

    CHECK(s.x17Mass.text == "16.9 MeV/c\u00B2");
    CHECK(s.x17Mass.provenance == "HYPOTHETICAL");
    CHECK(s.interactionRange.text == "11.68 fm");
    CHECK(s.interactionRange.provenance == "COMPUTED");
    CHECK(s.electronCoupling.text == "Not configured");
    CHECK(s.protonCoupling.text == "Not configured");
    CHECK(s.neutronCoupling.text == "Not configured");
    CHECK(s.monteCarloEvents.text == "0");
    CHECK(s.fitStatus.text == "Not run");

    REQUIRE(s.hypotheses.size() == 5);
    CHECK(s.hypotheses.front().hypothesis == "STANDARD MODEL");
    for (const auto& h : s.hypotheses) {
        CHECK(h.status == "Not evaluated");
        CHECK_FALSE(h.evaluated);
    }
}

TEST_CASE("Simulation controller completes a run and records its result", "[controllers][simulation]") {
    models::Workspace workspace;
    controllers::SimulationController simulation{workspace};

    const auto started = simulation.start(64, 23, 2);
    REQUIRE(started.has_value());

    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds{5};
    auto snapshot = simulation.snapshot();
    while (snapshot.status == controllers::SimulationRunStatus::Running &&
           std::chrono::steady_clock::now() < deadline) {
        std::this_thread::sleep_for(std::chrono::milliseconds{5});
        snapshot = simulation.snapshot();
    }

    REQUIRE(snapshot.status == controllers::SimulationRunStatus::Completed);
    REQUIRE(snapshot.result != nullptr);
    CHECK(snapshot.requestedEvents == 64);
    CHECK(snapshot.completedEvents == 64);
    CHECK(snapshot.randomSeed == 23);
    CHECK(snapshot.result->events.size() == 64);
    CHECK(snapshot.result->provenance == core::Provenance::SimulatedData);
    CHECK(workspace.completedMonteCarloEvents.load() == 64);
}

TEST_CASE("IPC controller returns an explicitly approximate spectrum", "[controllers][ipc]") {
    const controllers::ApplicationController app;
    const auto result = app.ipc().calculate(controllers::IpcInput{
        .multipolarity = physics::IpcMultipolarity::E1,
        .transitionEnergyMeV = 17.0,
        .finalNucleusMassMeVc2 = 12000.0,
        .chargeRadiusFm = 3.0,
        .reducedTransitionAmplitude = 1.0,
        .detectorAcceptance = 0.75,
        .binCount = 64});
    REQUIRE(result.has_value());
    CHECK(result->spectrum.size() == 64);
    CHECK(result->acceptedRelativeYield < result->producedRelativeYield);
}

TEST_CASE("Statistical controller evaluates a fixed-background Poisson count", "[controllers][statistics]") {
    const controllers::ApplicationController app;
    const auto result = app.statistics().analyzePoisson({12.0, 9.0, 3.0});
    REQUIRE(result.has_value());
    CHECK(result->observedCount == 12);
    CHECK(result->backgroundMean == 9.0);
    CHECK(result->signalMean == 3.0);
    CHECK(result->twiceLogLikelihoodRatio > 0.0);
    CHECK(result->localUpperTailPValue > 0.0);
    CHECK(result->localUpperTailPValue < 1.0);

    CHECK(app.statistics().analyzePoisson({2.5, 1.0, 1.0}).error() ==
          statistics::StatisticsError::InvalidObservedCount);
    CHECK(app.statistics().analyzePoisson({2.0, -1.0, 1.0}).error() ==
          statistics::StatisticsError::InvalidExpectedCount);

    const auto power = app.statistics().estimatePoissonPower({9.0, 3.0, 0.05, 1'000.0, 17.0});
    REQUIRE(power.has_value());
    CHECK(power->experimentCount == 1'000);
    CHECK(power->randomSeed == 17);
    CHECK(power->empiricalPower >= power->empiricalFalsePositiveRate);
    CHECK(app.statistics().estimatePoissonPower({9.0, 3.0, 0.05, 100.5, 17.0}).error() ==
          statistics::StatisticsError::InvalidExperimentCount);
    CHECK(app.statistics().estimatePoissonPower({9.0, 3.0, 0.05, 100.0, 1.5}).error() ==
          statistics::StatisticsError::InvalidRandomSeed);
}

TEST_CASE("Simulation controller cancellation is surfaced in its snapshot", "[controllers][simulation]") {
    models::Workspace workspace;
    controllers::SimulationController simulation{workspace};

    const auto started = simulation.start(300'000, 17, 1);
    REQUIRE(started.has_value());
    simulation.cancel();

    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds{5};
    auto snapshot = simulation.snapshot();
    while (snapshot.status == controllers::SimulationRunStatus::Running &&
           std::chrono::steady_clock::now() < deadline) {
        std::this_thread::sleep_for(std::chrono::milliseconds{5});
        snapshot = simulation.snapshot();
    }

    REQUIRE(snapshot.status == controllers::SimulationRunStatus::Cancelled);
    REQUIRE(snapshot.result != nullptr);
    CHECK(snapshot.cancellationRequested);
    CHECK(snapshot.completedEvents < snapshot.requestedEvents);
    CHECK(workspace.completedMonteCarloEvents.load() == 0);
}

TEST_CASE("Statistical worker completes and cancels without publishing partial results",
          "[controllers][statistics]") {
    controllers::StatisticalController controller;
    REQUIRE(controller.startPoissonPower({9.0, 3.0, 0.05, 2000.0, 17.0}).has_value());
    auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds{5};
    auto snapshot = controller.pseudoExperimentSnapshot();
    while (snapshot.status == services::JobStatus::Running &&
           std::chrono::steady_clock::now() < deadline) {
        std::this_thread::sleep_for(std::chrono::milliseconds{5});
        snapshot = controller.pseudoExperimentSnapshot();
    }
    REQUIRE(snapshot.status == services::JobStatus::Completed);
    REQUIRE(snapshot.result != nullptr);
    CHECK(snapshot.completed == 2000);
    REQUIRE(controller.startPoissonPower({9.0, 3.0, 0.05, 10'000'000.0, 17.0}).has_value());
    controller.cancelPoissonPower();
    deadline = std::chrono::steady_clock::now() + std::chrono::seconds{5};
    snapshot = controller.pseudoExperimentSnapshot();
    while (snapshot.status == services::JobStatus::Running &&
           std::chrono::steady_clock::now() < deadline) {
        std::this_thread::sleep_for(std::chrono::milliseconds{5});
        snapshot = controller.pseudoExperimentSnapshot();
    }
    REQUIRE(snapshot.status == services::JobStatus::Cancelled);
    CHECK(snapshot.result == nullptr);
    CHECK(snapshot.completed < snapshot.requested);
}

TEST_CASE("Peak-search controller validates inputs, parses counts and runs cancellable jobs",
          "[controllers][statistics][systematics]") {
    using controllers::StatisticalController;
    using statistics::SystematicsError;
    using Catch::Matchers::WithinAbs;
    const controllers::PeakSearchInput input{.minimumMass = 10.0, .maximumMass = 30.0, .binCount = 40.0,
        .peakMass = 17.0, .peakResolution = 0.5, .openingAngleDegrees = 140.0, .expectedSignal = 30.0,
        .expectedBackground = 400.0, .backgroundSlope = 0.05, .uncertaintyPercent = {1.0, 0.0, 5.0, 5.0, 3.0}};
    const auto model = StatisticalController::peakSearchModel(input);
    REQUIRE(model.has_value());
    REQUIRE(model->binEdges.size() == 41);
    CHECK(model->binEdges.front() == 10.0);
    CHECK(model->binEdges.back() == 30.0);
    CHECK_THAT(model->binEdges[1], WithinAbs(10.5, 1e-12));
    CHECK_THAT(model->relativeUncertainty[2], WithinAbs(0.05, 1e-15));
    auto invalid = input;
    invalid.binCount = 2.5;
    CHECK(StatisticalController::peakSearchModel(invalid).error() == SystematicsError::InvalidBinning);
    invalid = input;
    invalid.uncertaintyPercent[4] = 120.0;
    CHECK(StatisticalController::peakSearchModel(invalid).error() == SystematicsError::InvalidUncertainty);

    const auto parsed = StatisticalController::parseCounts("1, 2;3\n4\t 5 ");
    REQUIRE(parsed.has_value());
    CHECK(*parsed == std::vector<std::uint64_t>{1, 2, 3, 4, 5});
    CHECK(StatisticalController::formatCounts(*parsed) == "1, 2, 3, 4, 5");
    CHECK(StatisticalController::parseCounts("").value().empty());
    CHECK(StatisticalController::parseCounts("1, -2").error() == SystematicsError::InvalidObservedCount);
    CHECK(StatisticalController::parseCounts("1, 2.5").error() == SystematicsError::InvalidObservedCount);
    CHECK(StatisticalController::parseCounts("9007199254740992").error() == SystematicsError::InvalidObservedCount);

    const auto data = StatisticalController::generatePeakSearchData(input, 1.0, 7.0);
    REQUIRE(data.has_value());
    CHECK(*data == statistics::generatePseudoData(*model, 1.0, 7).value());
    CHECK(StatisticalController::generatePeakSearchData(input, 1.0, 0.5).error() == SystematicsError::InvalidRandomSeed);
    const auto fit = StatisticalController::analyzePeakSearch(input, *data);
    REQUIRE(fit.has_value());
    CHECK(fit->bestFit.signalStrength == statistics::analyzeSignalStrength(*model, *data)->bestFit.signalStrength);
    CHECK(StatisticalController::scanPeakSearch(input, *data, {3.0, 1.5, 3.0}).error() == SystematicsError::InvalidScan);
    CHECK(StatisticalController::scanPeakSearch(input, *data, {3.0, 31.0, 1.0}).error() ==
          SystematicsError::InvalidQuadratureOrder);
    CHECK(StatisticalController::peakSearchPseudoExperiments(input, *data, {0.0, 1.0}).error() ==
          SystematicsError::InvalidToyCount);
    CHECK(StatisticalController::peakSearchLookElsewhere(input, *data, {12.0, 28.0, 9.0, 20.0, -1.0}).error() ==
          SystematicsError::InvalidRandomSeed);

    StatisticalController controller;
    const auto finish = [&controller] {
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds{60};
        auto snapshot = controller.peakSearchSnapshot();
        while (snapshot.status == services::JobStatus::Running && std::chrono::steady_clock::now() < deadline) {
            std::this_thread::sleep_for(std::chrono::milliseconds{5});
            snapshot = controller.peakSearchSnapshot();
        }
        return snapshot;
    };
    REQUIRE(controller.startPeakSearchScan(input, *data, {3.0, 31.0, 3.0}).has_value());
    auto snapshot = finish();
    REQUIRE(snapshot.status == services::JobStatus::Completed);
    REQUIRE(snapshot.result != nullptr);
    const auto* scan = std::get_if<statistics::LikelihoodScan>(snapshot.result.get());
    REQUIRE(scan != nullptr);
    CHECK(scan->points.size() == 31);
    CHECK(snapshot.completed == snapshot.requested);
    const auto scanChart = StatisticalController::likelihoodScanChart(*scan);
    REQUIRE(scanChart.has_value());
    REQUIRE(scanChart->series.size() == 3);
    CHECK(scanChart->series[0].provenance == core::Provenance::StatisticalResult);

    REQUIRE(controller.startPeakSearchPseudoExperiments(input, *data, {200.0, 5.0}).has_value());
    snapshot = finish();
    REQUIRE(snapshot.status == services::JobStatus::Completed);
    const auto* toys = std::get_if<statistics::TestStatisticDistribution>(snapshot.result.get());
    REQUIRE(toys != nullptr);
    CHECK(toys->nullStatistics.size() + toys->failedFits == 200);
    const auto toyChart = StatisticalController::testStatisticChart(*toys);
    REQUIRE(toyChart.has_value());
    REQUIRE(toyChart->series.size() == 1);
    CHECK(toyChart->series[0].provenance == core::Provenance::SimulatedData);
    CHECK(toyChart->description.find("SIMULATION") != std::string::npos);

    const auto lee = StatisticalController::peakSearchLookElsewhere(input, *data, {12.0, 28.0, 9.0, 20.0, 3.0});
    REQUIRE(lee.has_value());
    const auto leeChart = StatisticalController::lookElsewhereChart(*lee);
    REQUIRE(leeChart.has_value());
    CHECK(leeChart->yAxis.scale == visualization::AxisScale::Logarithmic);
    CHECK(leeChart->series[0].points.size() == 9);

    REQUIRE(controller.startPeakSearchScan(input, *data, {3.0, 31.0, 25.0}).has_value());
    snapshot = finish();
    CHECK(snapshot.status == services::JobStatus::Failed);
    CHECK(snapshot.error == SystematicsError::InvalidQuadratureOrder);
    CHECK(snapshot.result == nullptr);

    REQUIRE(controller.startPeakSearchPseudoExperiments(input, *data, {1'000'000.0, 1.0}).has_value());
    controller.cancelPeakSearchJob();
    snapshot = finish();
    REQUIRE(snapshot.status == services::JobStatus::Cancelled);
    CHECK(snapshot.error == SystematicsError::Cancelled);
    CHECK(snapshot.result == nullptr);
}

TEST_CASE("Simulation controller rejects empty event and worker counts", "[controllers][simulation][validation]") {
    models::Workspace workspace;
    controllers::SimulationController simulation{workspace};

    CHECK(simulation.start(0, 17, 1).error() == controllers::SimulationControllerError::InvalidEventCount);
    CHECK(simulation.start(1, 17, 0).error() == controllers::SimulationControllerError::InvalidThreadCount);
    CHECK(simulation.snapshot().status == controllers::SimulationRunStatus::Idle);
}

TEST_CASE("X17 parameter validation", "[controllers][x17]") {
    models::Workspace ws;
    controllers::X17ParametersController ctl{ws};

    SECTION("defaults are valid") {
        CHECK(ctl.validate(ctl.current()).empty());
    }
    SECTION("mass must be finite and strictly positive") {
        auto in = ctl.current();
        in.massMeV = 0.0;
        CHECK(hasSeverity(ctl.validate(in), "mass", ValidationSeverity::Invalid));
        in.massMeV = -5.0;
        CHECK(hasSeverity(ctl.validate(in), "mass", ValidationSeverity::Invalid));
        in.massMeV = std::nan("");
        CHECK(hasSeverity(ctl.validate(in), "mass", ValidationSeverity::Invalid));
    }
    SECTION("mass below the e+e- threshold is a warning, not an error") {
        auto in = ctl.current();
        in.massMeV = 1.0;  // < 2 m_e = 1.02199790138 MeV
        const auto msgs = ctl.validate(in);
        CHECK(hasSeverity(msgs, "mass", ValidationSeverity::Warning));
        CHECK(core::overallSeverity(msgs) == ValidationSeverity::Warning);
    }
    SECTION("width must be non-negative") {
        auto in = ctl.current();
        in.widthMeV = -1e-6;
        CHECK(hasSeverity(ctl.validate(in), "width", ValidationSeverity::Invalid));
        in.widthMeV = 0.0;
        CHECK(ctl.validate(in).empty());
    }
    SECTION("couplings may be negative; large couplings warn about perturbativity") {
        auto in = ctl.current();
        in.electronCoupling = -1e-3;
        CHECK(ctl.validate(in).empty());
        in.neutronCoupling = 5.0;  // g^2/4pi = 1.99 > 1
        CHECK(hasSeverity(ctl.validate(in), "neutronCoupling", ValidationSeverity::Warning));
    }
    SECTION("branching ratio must lie in [0, 1]") {
        auto in = ctl.current();
        in.branchingRatioToElectrons = 1.5;
        CHECK(hasSeverity(ctl.validate(in), "branchingRatio", ValidationSeverity::Invalid));
        in.branchingRatioToElectrons = -0.1;
        CHECK(hasSeverity(ctl.validate(in), "branchingRatio", ValidationSeverity::Invalid));
        in.branchingRatioToElectrons = 1.0;
        CHECK(ctl.validate(in).empty());
    }
}

TEST_CASE("Applying X17 parameters updates the workspace and invalidates results", "[controllers][x17]") {
    models::Workspace ws;
    controllers::X17ParametersController ctl{ws};

    SECTION("invalid input is not applied") {
        auto in = ctl.current();
        in.massMeV = -1.0;
        const auto r = ctl.apply(in);
        CHECK_FALSE(r.applied);
        CHECK(ws.x17.mass.value.value() == 16.9);
    }
    SECTION("valid input is applied with HYPOTHETICAL provenance") {
        auto in = ctl.current();
        in.massMeV = 17.01;
        in.electronCoupling = 4e-4;
        const auto r = ctl.apply(in);
        CHECK(r.applied);
        CHECK(ws.x17.mass.value.value() == 17.01);
        CHECK(ws.x17.mass.provenance == core::Provenance::HypotheticalParameter);
        REQUIRE(ws.x17.electronCoupling.has_value());
        CHECK(ws.x17.electronCoupling->value.value() == 4e-4);
        CHECK(ws.x17.electronCoupling->provenance == core::Provenance::HypotheticalParameter);
        CHECK(ctl.current() == in);
    }
    SECTION("changing parameters resets earlier evaluations") {
        ws.fitStatus = models::FitStatus::Compatible;
        ws.hypothesisStatus[models::HypothesisKind::X17Vector] = models::EvaluationStatus::Compatible;
        auto in = ctl.current();
        in.massMeV = 16.94;
        const auto r = ctl.apply(in);
        CHECK(r.applied);
        CHECK(r.resultsInvalidated);
        CHECK(ws.fitStatus == models::FitStatus::NotRun);
        CHECK(ws.hypothesisStatus.at(models::HypothesisKind::X17Vector) == models::EvaluationStatus::NotEvaluated);
    }
    SECTION("re-applying identical parameters keeps results") {
        ws.fitStatus = models::FitStatus::Disfavored;
        const auto r = ctl.apply(ctl.current());
        CHECK(r.applied);
        CHECK_FALSE(r.resultsInvalidated);
        CHECK(ws.fitStatus == models::FitStatus::Disfavored);
    }
    SECTION("reset restores the specification defaults") {
        auto in = ctl.current();
        in.massMeV = 20.0;
        in.protonCoupling = 1e-3;
        REQUIRE(ctl.apply(in).applied);
        REQUIRE(ctl.resetToDefaults().applied);
        CHECK(ws.x17.mass.value.value() == 16.9);
        CHECK_FALSE(ws.x17.protonCoupling.has_value());
    }
}

TEST_CASE("Interaction range preview text", "[controllers][x17]") {
    models::Workspace ws;
    const controllers::X17ParametersController ctl{ws};
    const auto valid = ctl.rangePreview(16.9);
    CHECK(valid.computed);
    CHECK(valid.text == "11.68 fm");
    const auto invalid = ctl.rangePreview(0.0);
    CHECK_FALSE(invalid.computed);
    CHECK(invalid.text == "Mass must be strictly positive.");
}

TEST_CASE("Build information is populated", "[core][version]") {
    const controllers::ApplicationController app;
    const auto& info = app.buildInfo();
    CHECK(info.softwareVersion == "0.1.0");
    CHECK(info.cppStandard.starts_with("C++23"));
    CHECK(info.compiler.starts_with("MSVC "));
}

TEST_CASE("Fifth-force controller samples V_ee, V_pp, V_pn and V_nn on a geometric separation grid",
          "[controllers][fifth-force]") {
    using Catch::Matchers::WithinRel;
    using controllers::PotentialCharacter;
    const controllers::FifthForceController ctl;
    // m c^2 = hbar c gives lambda = 1 fm; the default range is then 0.01 fm to 10 fm.
    const controllers::PotentialCurveInput input{
        .mediator = physics::MediatorKind::Vector,
        .massMeV = physics::constants::hbarC_MeV_fm,
        .electronCoupling = 1e-3,
        .protonCoupling = 2e-3,
        .neutronCoupling = -1e-3};
    const auto set = ctl.potentialCurves(input);
    REQUIRE(set.has_value());
    CHECK_THAT(set->range.value(), WithinRel(1.0, 1e-14));
    CHECK(set->rangeDerivedFromLambda);
    CHECK_THAT(set->minimumSeparationFm, WithinRel(0.01, 1e-14));
    CHECK_THAT(set->maximumSeparationFm, WithinRel(10.0, 1e-14));
    REQUIRE(set->curves.size() == 4);

    const std::array<std::array<double, 2>, 4> couplings{{{1e-3, 1e-3}, {2e-3, 2e-3}, {2e-3, -1e-3}, {-1e-3, -1e-3}}};
    const std::array characters{PotentialCharacter::Repulsive, PotentialCharacter::Repulsive,
                                PotentialCharacter::Attractive, PotentialCharacter::Repulsive};
    const double ratio = std::pow(1000.0, 1.0 / 199.0);
    for (std::size_t i = 0; i < 4; ++i) {
        const auto& curve = set->curves[i];
        CHECK(curve.pair == controllers::kPotentialPairs[i]);
        CHECK_FALSE(curve.unavailableReason.has_value());
        CHECK(curve.character == characters[i]);
        REQUIRE(curve.points.size() == 200);
        CHECK(curve.points.front().x == set->minimumSeparationFm);
        CHECK(curve.points.back().x == set->maximumSeparationFm);
        double worstSpacing = 0.0;
        double worstPotential = 0.0;
        for (std::size_t k = 0; k < curve.points.size(); ++k) {
            const auto& point = curve.points[k];
            if (k > 0) {
                worstSpacing = std::max(worstSpacing, std::abs(point.x / curve.points[k - 1].x / ratio - 1.0));
            }
            // Vector exchange: V = +g_i g_j / (4 pi) hbar c exp(-r / lambda) / r with lambda = 1 fm.
            const double expected = couplings[i][0] * couplings[i][1] / (4.0 * std::numbers::pi) *
                physics::constants::hbarC_MeV_fm * std::exp(-point.x) / point.x;
            worstPotential = std::max(worstPotential, std::abs(point.y / expected - 1.0));
        }
        CHECK(worstSpacing < 1e-12);
        CHECK(worstPotential < 1e-12);
    }
}

TEST_CASE("Fifth-force curves report missing couplings and invalid inputs without substituting values",
          "[controllers][fifth-force]") {
    using controllers::PotentialCurveErrorKind;
    const controllers::FifthForceController ctl;
    controllers::PotentialCurveInput input{
        .mediator = physics::MediatorKind::Scalar,
        .massMeV = 17.0,
        .electronCoupling = 1e-3,
        .minimumSeparationFm = 0.5,
        .maximumSeparationFm = 50.0,
        .pointCount = 50};
    auto set = ctl.potentialCurves(input);
    REQUIRE(set.has_value());
    CHECK_FALSE(set->rangeDerivedFromLambda);
    CHECK(set->minimumSeparationFm == 0.5);
    CHECK(set->maximumSeparationFm == 50.0);
    CHECK(set->curves[0].character == controllers::PotentialCharacter::Attractive);
    CHECK(set->curves[0].points.size() == 50);
    CHECK(set->curves[1].unavailableReason == "proton coupling not set");
    CHECK(set->curves[2].unavailableReason == "proton and neutron couplings not set");
    CHECK(set->curves[3].unavailableReason == "neutron coupling not set");
    CHECK(set->curves[1].points.empty());

    input.neutronCoupling = 0.0;
    set = ctl.potentialCurves(input);
    REQUIRE(set.has_value());
    CHECK(set->curves[2].unavailableReason == "proton coupling not set");
    CHECK(set->curves[3].character == controllers::PotentialCharacter::Zero);
    CHECK(std::ranges::all_of(set->curves[3].points, [](const auto& point) { return point.y == 0.0; }));

    const auto failure = [&](controllers::PotentialCurveInput changed) {
        const auto result = ctl.potentialCurves(changed);
        REQUIRE_FALSE(result.has_value());
        return result.error();
    };
    const controllers::PotentialCurveInput noCoupling{.mediator = physics::MediatorKind::Vector, .massMeV = 17.0};
    CHECK(failure(noCoupling).kind == PotentialCurveErrorKind::NoPairConfigured);
    CHECK(controllers::describe(failure(noCoupling)).starts_with("No potential can be drawn"));

    for (const auto kind : {physics::MediatorKind::Pseudoscalar, physics::MediatorKind::AxialVector}) {
        auto spinDependent = input;
        spinDependent.mediator = kind;
        const auto error = failure(spinDependent);
        CHECK(error.kind == PotentialCurveErrorKind::Potential);
        CHECK(error.potential == physics::YukawaPotentialError::SpinDependentPotentialUnsupported);
    }
    auto changed = input;
    changed.massMeV = -1.0;
    CHECK(failure(changed).potential == physics::YukawaPotentialError::NonPositiveMass);
    changed = input;
    changed.maximumSeparationFm = 0.5;
    CHECK(failure(changed).kind == PotentialCurveErrorKind::InvalidSeparationRange);
    changed.minimumSeparationFm = -1.0;
    CHECK(failure(changed).kind == PotentialCurveErrorKind::InvalidSeparationRange);
    changed = input;
    changed.minimumSeparationFm = std::nan("");
    CHECK(failure(changed).kind == PotentialCurveErrorKind::InvalidSeparationRange);
    changed = input;
    changed.pointCount = 1;
    CHECK(failure(changed).kind == PotentialCurveErrorKind::InvalidPointCount);
    changed.pointCount = controllers::kMaximumPotentialPoints + 1;
    CHECK(failure(changed).kind == PotentialCurveErrorKind::InvalidPointCount);
}

TEST_CASE("Potential chart draws |V| with its sign on a logarithmic axis and notes undrawable pairs",
          "[controllers][fifth-force][visualization]") {
    using visualization::AxisScale;
    const controllers::FifthForceController ctl;
    controllers::PotentialCurveInput input{
        .mediator = physics::MediatorKind::Scalar,
        .massMeV = physics::constants::hbarC_MeV_fm,
        .electronCoupling = 1e-3,
        .protonCoupling = 0.0,
        .neutronCoupling = 2e-3};
    const auto set = ctl.potentialCurves(input);
    REQUIRE(set.has_value());

    const auto logarithmic = controllers::FifthForceController::potentialChart(*set, AxisScale::Logarithmic,
                                                                               AxisScale::Logarithmic);
    REQUIRE(logarithmic.has_value());
    const auto& chart = logarithmic->chart;
    CHECK(chart.kind == visualization::ChartKind::Line);
    CHECK(chart.title == "Scalar mediator: static Yukawa potentials");
    CHECK(chart.yAxis.label == "|V_ij(r)|");
    CHECK(chart.yAxis.scale == AxisScale::Logarithmic);
    CHECK(chart.xAxis.scale == AxisScale::Logarithmic);
    REQUIRE(chart.series.size() == 2);
    CHECK(chart.series[0].label == "|V_ee| (attractive)");
    CHECK(chart.series[1].label == "|V_nn| (attractive)");
    CHECK(chart.series[0].provenance == core::Provenance::Computed);
    CHECK(chart.series[0].points.front().y == -set->curves[0].points.front().y);
    for (const auto& series : chart.series) {
        for (const auto& point : series.points) {
            CHECK((point.y > 0.0 && point.y >= chart.yAxis.minimum && point.y <= chart.yAxis.maximum));
        }
    }
    CHECK(logarithmic->notes == std::vector<std::string>{
        "V_pp is 0 at every separation (a coupling is 0) and cannot be drawn on a logarithmic axis.",
        "V_pn is 0 at every separation (a coupling is 0) and cannot be drawn on a logarithmic axis."});

    const auto linear = controllers::FifthForceController::potentialChart(*set, AxisScale::Linear, AxisScale::Linear);
    REQUIRE(linear.has_value());
    REQUIRE(linear->chart.series.size() == 4);
    CHECK(linear->chart.series[1].label == "V_pp (zero)");
    CHECK(linear->chart.series[3].label == "V_nn (attractive)");
    CHECK(linear->chart.yAxis.minimum < set->curves[0].points.front().y);
    CHECK(linear->chart.yAxis.maximum >= 0.0);
    CHECK(linear->notes.empty());

    // exp(-r / lambda) underflows to 0 beyond about 745 lambda; those points are left out of the log axis.
    input.minimumSeparationFm = 1.0;
    input.maximumSeparationFm = 2000.0;
    const auto far = ctl.potentialCurves(input);
    REQUIRE(far.has_value());
    const auto zeros = std::ranges::count_if(far->curves[0].points, [](const auto& point) { return point.y == 0.0; });
    CHECK(zeros > 0);
    const auto farChart = controllers::FifthForceController::potentialChart(*far, AxisScale::Linear,
                                                                            AxisScale::Logarithmic);
    REQUIRE(farChart.has_value());
    CHECK(std::ranges::find(farChart->notes, std::format("V_ee: {} of 200 points underflow to 0 (r much larger "
        "than the range) and are not drawn on the logarithmic axis.", zeros)) != farChart->notes.end());
}

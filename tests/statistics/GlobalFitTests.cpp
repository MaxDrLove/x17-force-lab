#include "statistics/GlobalFit.h"
#include "controllers/ApplicationController.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <chrono>
#include <fstream>
#include <stop_token>
#include <thread>

namespace {
using Json = nlohmann::json;
namespace stats = x17::statistics;

Json input() {
    const Json model{{"peakResolution", 0.1}, {"referenceOpeningAngleDegrees", 140.0},
        {"expectedSignal", 5.0}, {"expectedBackground", 20.0}, {"backgroundSlope", 0.0},
        {"relativeUncertainty", {0.0, 0.0, 0.0, 0.0, 0.0}}};
    Json datasets = Json::array();
    for (const auto& id : {"synthetic-A", "synthetic-B"}) {
        datasets.push_back({{"id", id}, {"sampleId", id}, {"source", "Analytic test fixture; no real measurements"},
            {"version", "test-1"}, {"provenance", "SIMULATION"}, {"modelBasis", "Fixed-background counting limit"},
            {"metadata", {{"purpose", "software verification only"}}}, {"massUnit", "MeV/c^2"},
            {"countsKind", "unweighted-integer"}, {"binEdges", {10.0, 25.0}}, {"counts", {40}}, {"model", model}});
    }
    return {{"formatVersion", "1.0"}, {"independence", {{"disjointSamples", true},
        {"independentSystematics", true}, {"basis", "Separate synthetic counting channels"}}}, {"datasets", datasets}};
}

Json responseInput() {
    auto json = input();
    json["formatVersion"] = "1.1";
    for (auto& dataset : json["datasets"]) {
        dataset["binEdges"] = {14, 16, 17, 20};
        dataset["counts"] = {26, 101, 23};
        dataset["modelBasis"] = "Synthetic non-Gaussian templates and asymmetric inefficient response; no experimental calibration";
        dataset["model"] = {
            {"type", "response-folded"}, {"relativeUncertainty", {0, 0, 0, 0, 0}},
            {"calibration", {{"disjointFromObserved", true},
                {"sampleIds", {dataset["id"].get<std::string>() + "-calibration"}},
                {"basis", "Separate synthetic calibration fixtures, not authenticated independence"}}},
            {"response", {{"source", "Synthetic response fixture"}, {"version", "response-test-1"}, {"provenance", "SIMULATION"},
                {"uncertaintyTreatment", "fixed-matrix"}, {"trueBinEdges", {14, 16, 18, 20}},
                {"probabilities", {{0.5, 0.1, 0}, {0.2, 0.6, 0.1}, {0, 0.1, 0.7}}}}},
            {"background", {{"source", "Synthetic non-exponential background"}, {"version", "background-test-1"},
                {"provenance", "SIMULATION"}, {"expectedCounts", {20, 40, 10}}}},
            {"signals", {{"source", "Synthetic mass-dependent true spectra"}, {"version", "signal-test-1"}, {"provenance", "SIMULATION"},
                {"templates", {
                    {{"mass", 16}, {"expectedCounts", {60, 0, 0}}},
                    {{"mass", 17}, {"expectedCounts", {0, 60, 0}}},
                    {{"mass", 18}, {"expectedCounts", {0, 0, 60}}}}}}}};
    }
    return json;
}
}

TEST_CASE("Joint response folding preserves migration, losses and nonparametric backgrounds", "[statistics][global-fit][response]") {
    const auto data = stats::GlobalFitEngine::parseJson(responseInput().dump());
    REQUIRE(data);
    const auto result = stats::GlobalFitEngine::run(*data, {16, 18, 3, 8, 17});
    REQUIRE(result);
    CHECK(result->scan[result->bestIndex].mass == 17);
    double q = 0;
    const std::array<double, 3> signal{6, 36, 6}, background{14, 29, 11}, observed{26, 101, 23};
    for (std::size_t i = 0; i < signal.size(); ++i) {
        q += 4 * (observed[i] * std::log(observed[i] / background[i]) - observed[i] + background[i]);
    }
    CHECK_THAT(result->scan[result->bestIndex].statistic, Catch::Matchers::WithinAbs(q, 1e-7));
    REQUIRE(result->predictions.size() == 2);
    for (std::size_t d = 0; d < 2; ++d) {
        // The existing optimizer stops at EDM 1e-10; only the nominal matrix product is exact.
        CHECK_THAT(result->scan[result->bestIndex].fits[d].signalStrength, Catch::Matchers::WithinAbs(2, 1e-5));
        const auto& prediction = result->predictions[d];
        CHECK_THAT(prediction.nominal.signalFractionInRange, Catch::Matchers::WithinAbs(0.8, 1e-14));
        for (std::size_t i = 0; i < signal.size(); ++i) {
            CHECK_THAT(prediction.nominal.signal[i], Catch::Matchers::WithinAbs(signal[i], 1e-13));
            CHECK_THAT(prediction.nominal.background[i], Catch::Matchers::WithinAbs(background[i], 1e-13));
            CHECK_THAT(prediction.fittedBackground[i], Catch::Matchers::WithinAbs(background[i], 1e-13));
            CHECK_THAT(prediction.fittedTotal[i], Catch::Matchers::WithinAbs(observed[i], 1e-4));
        }
    }
    const auto report = stats::GlobalFitEngine::report(*result);
    CHECK(report.contains("accepted background 54 / true background 70"));
    CHECK(report.contains("FIXED RESPONSE WARNING"));
    CHECK(report.contains("RECONSTRUCTED BIN DIAGNOSTICS"));
    CHECK(report.contains("not a calibrated goodness-of-fit p-value"));
    CHECK(report.contains("Response: SIMULATION | Synthetic response fixture"));
    const auto start = report.find("\n{\n", report.find("INPUT SNAPSHOT"));
    REQUIRE(start != std::string::npos);
    const auto end = report.find("\n\nVERDICT:", start);
    const auto restored = stats::GlobalFitEngine::parseJson(report.substr(start, end - start));
    REQUIRE(restored);
    REQUIRE(restored->datasets[0].responseModel);
    CHECK(restored->datasets[0].responseModel->probabilities == data->datasets[0].responseModel->probabilities);
    CHECK(restored->datasets[1].responseModel->calibrationSampleIds == data->datasets[1].responseModel->calibrationSampleIds);
    CHECK(restored->datasets[0].responseModel->signalSource.version == "signal-test-1");
}

TEST_CASE("Folded backgrounds remain null and normalization toys are repeatable", "[statistics][global-fit][response]") {
    auto json = responseInput();
    for (auto& dataset : json["datasets"]) dataset["counts"] = {14, 29, 11};
    const auto data = stats::GlobalFitEngine::parseJson(json.dump());
    REQUIRE(data);
    const auto result = stats::GlobalFitEngine::run(*data, {16, 18, 3, 6, 17});
    REQUIRE(result);
    CHECK_THAT(result->scan[result->bestIndex].statistic, Catch::Matchers::WithinAbs(0, 1e-12));
    CHECK(result->globalPValue == 1);
    CHECK_FALSE(result->zeroExceedanceUpper95);

    json = responseInput();
    for (auto& dataset : json["datasets"]) dataset["model"]["relativeUncertainty"] = {0, 0, 0, 0.05, 0.1};
    const auto uncertain = stats::GlobalFitEngine::parseJson(json.dump());
    REQUIRE(uncertain);
    const auto first = stats::GlobalFitEngine::run(*uncertain, {16, 18, 3, 6, 29});
    const auto repeat = stats::GlobalFitEngine::run(*uncertain, {16, 18, 3, 6, 29});
    REQUIRE(first);
    REQUIRE(repeat);
    CHECK(first->nullMaxima == repeat->nullMaxima);
    CHECK(first->scan[first->bestIndex].mass == 17);
    CHECK_THAT(first->scan[first->bestIndex].fits[0].signalStrength, Catch::Matchers::WithinAbs(2, 1e-5));
}

TEST_CASE("Very small detector acceptance remains usable when absolute event predictions are finite", "[statistics][global-fit][response]") {
    auto json = responseInput();
    for (auto& dataset : json["datasets"]) {
        for (auto& row : dataset["model"]["response"]["probabilities"]) {
            for (auto& probability : row) probability = probability.get<double>() * 1e-10;
        }
        for (auto& count : dataset["model"]["background"]["expectedCounts"]) count = count.get<double>() * 1e10;
        for (auto& signal : dataset["model"]["signals"]["templates"]) {
            for (auto& count : signal["expectedCounts"]) count = count.get<double>() * 1e10;
        }
    }
    const auto data = stats::GlobalFitEngine::parseJson(json.dump());
    REQUIRE(data);
    const auto result = stats::GlobalFitEngine::run(*data, {16, 18, 3, 2, 17});
    REQUIRE(result);
    CHECK(result->scan[result->bestIndex].mass == 17);
    CHECK_THAT(result->predictions[0].nominal.signalFractionInRange, Catch::Matchers::WithinRel(8e-11, 1e-12));
    CHECK_THAT(result->predictions[0].nominal.signal[1], Catch::Matchers::WithinAbs(36, 1e-12));
    CHECK_THAT(result->predictions[0].nominal.background[1], Catch::Matchers::WithinAbs(29, 1e-12));
}

TEST_CASE("Rectangular responses and mixed legacy channels use the proper mass domain", "[statistics][global-fit][response]") {
    auto json = responseInput();
    for (auto& dataset : json["datasets"]) {
        dataset["binEdges"] = {20, 21, 22};
        dataset["counts"] = {26, 104};
        dataset["model"]["response"]["probabilities"] = {{0.4, 0.1, 0.2}, {0.2, 0.6, 0.4}};
    }
    const auto data = stats::GlobalFitEngine::parseJson(json.dump());
    REQUIRE(data);
    const auto result = stats::GlobalFitEngine::run(*data, {16, 18, 3, 3, 17});
    REQUIRE(result);
    CHECK(result->scan[result->bestIndex].mass == 17);
    CHECK_THAT(result->predictions[0].nominal.signalFractionInRange, Catch::Matchers::WithinAbs(0.7, 1e-14));
    CHECK_THAT(result->predictions[0].nominal.background[1], Catch::Matchers::WithinAbs(32, 1e-13));
    CHECK_THAT(result->predictions[0].fittedTotal[1], Catch::Matchers::WithinAbs(104, 1e-4));

    json["datasets"][1] = input()["datasets"][1];
    const auto mixed = stats::GlobalFitEngine::parseJson(json.dump());
    REQUIRE(mixed);
    const auto mixedResult = stats::GlobalFitEngine::run(*mixed, {16, 18, 3, 3, 17});
    REQUIRE(mixedResult);
    CHECK(mixedResult->scan[mixedResult->bestIndex].mass == 17);
    CHECK(stats::GlobalFitEngine::report(*mixedResult).contains("MODEL: Gaussian signal / exponential background (parametric)"));
}

TEST_CASE("Response input rejects invented coverage, calibration overlap and unsupported uncertainty", "[statistics][global-fit][response]") {
    const auto reject = [](const Json& json) { CHECK_FALSE(stats::GlobalFitEngine::parseJson(json.dump())); };
    auto json = responseInput(); json["formatVersion"] = "1.0"; reject(json);
    json = responseInput(); json["datasets"][0]["model"]["response"]["probabilities"][0][0] = 0.95; reject(json);
    json = responseInput(); json["datasets"][0]["model"]["response"]["probabilities"][0][0] = -0.1; reject(json);
    json = responseInput(); json["datasets"][0]["model"]["response"]["probabilities"][0] = {0.5, 0.1}; reject(json);
    json = responseInput(); json["datasets"][0]["model"]["response"]["probabilities"][0] = {0, 0, 0}; reject(json);
    json = responseInput(); json["datasets"][0]["model"]["response"]["uncertaintyTreatment"] = "gaussian"; reject(json);
    json = responseInput(); json["datasets"][0]["model"]["response"]["source"] = ""; reject(json);
    json = responseInput(); json["datasets"][0]["model"]["relativeUncertainty"][0] = 0.01; reject(json);
    json = responseInput(); json["datasets"][0]["model"]["relativeUncertainty"][2] = nullptr; reject(json);
    json = responseInput(); json["datasets"][0]["model"]["calibration"]["disjointFromObserved"] = false; reject(json);
    json = responseInput(); json["datasets"][0]["model"]["calibration"]["sampleIds"] = {"synthetic-B"}; reject(json);
    json = responseInput(); json["datasets"][1]["model"]["calibration"]["sampleIds"] = {"synthetic-A-calibration"}; reject(json);
    json = responseInput(); json["datasets"][0]["model"]["signals"]["templates"][1]["mass"] = 16; reject(json);
    json = responseInput(); json["datasets"][0]["model"]["signals"]["templates"][1]["expectedCounts"] = {0, 0, 0}; reject(json);
    json = responseInput(); json["datasets"][0]["model"]["background"]["expectedCounts"] = {1, -1, 1}; reject(json);
    json = responseInput(); json["datasets"][0]["model"]["background"]["covariance"] = {}; reject(json);
    const auto data = stats::GlobalFitEngine::parseJson(responseInput().dump());
    REQUIRE(data);
    const auto missing = stats::GlobalFitEngine::run(*data, {16, 18, 5, 2, 17});
    REQUIRE_FALSE(missing);
    CHECK(missing.error().message.contains("no signal template at requested mass 16.5"));
    std::stop_source stop;
    stop.request_stop();
    CHECK_FALSE(stats::GlobalFitEngine::run(*data, {16, 18, 3, 2, 17}, stop.get_token()));
}

TEST_CASE("Response work budget bounds the combined matrix rather than just individual channels", "[statistics][global-fit][response]") {
    auto json = responseInput();
    auto& first = json["datasets"][0];
    std::vector<double> trueEdges, recoEdges;
    for (std::size_t i = 0; i <= 1000; ++i) trueEdges.push_back(14 + 0.006 * static_cast<double>(i));
    for (std::size_t i = 0; i <= 200; ++i) recoEdges.push_back(10 + 0.1 * static_cast<double>(i));
    first["binEdges"] = recoEdges;
    first["counts"] = std::vector<int>(200, 1);
    auto& model = first["model"];
    model["response"]["trueBinEdges"] = trueEdges;
    model["response"]["probabilities"] = std::vector<std::vector<double>>(200, std::vector<double>(1000, 0.001));
    model["background"]["expectedCounts"] = std::vector<double>(1000, 1);
    for (auto& signal : model["signals"]["templates"]) signal["expectedCounts"] = std::vector<double>(1000, 1);
    json["datasets"][1] = input()["datasets"][1];
    REQUIRE(json.dump().size() < stats::GlobalFitEngine::MaximumFileBytes);
    REQUIRE(stats::GlobalFitEngine::parseJson(json.dump()));

    json["datasets"][1] = responseInput()["datasets"][1];
    const auto combined = stats::GlobalFitEngine::parseJson(json.dump());
    REQUIRE_FALSE(combined);
    CHECK(combined.error().message == "The combined response matrices exceed 200000 cells.");

    json["datasets"][0]["binEdges"].push_back(30.1);
    json["datasets"][0]["counts"].push_back(1);
    json["datasets"][0]["model"]["response"]["probabilities"].push_back(std::vector<double>(1000, 0.001));
    const auto single = stats::GlobalFitEngine::parseJson(json.dump());
    REQUIRE_FALSE(single);
    CHECK(single.error().message.contains("at most 200000 matrix cells"));
}

TEST_CASE("Joint likelihood adds channel log likelihoods, not significances", "[statistics][global-fit]") {
    auto json = input();
    json["datasets"][1]["counts"] = {10};
    const auto data = stats::GlobalFitEngine::parseJson(json.dump());
    REQUIRE(data);
    const auto result = stats::GlobalFitEngine::run(*data, {16, 18, 3, 5, 17});
    REQUIRE(result);
    const double analytic = 2.0 * (40.0 * std::log(2.0) - 20.0);
    for (const auto& point : result->scan) {
        CHECK_THAT(point.statistic, Catch::Matchers::WithinAbs(analytic, 1e-7));
        CHECK_THAT(point.fits[0].signalStrength, Catch::Matchers::WithinAbs(4.0, 1e-6));
        CHECK_THAT(point.fits[1].signalStrength, Catch::Matchers::WithinAbs(0.0, 1e-8));
    }
    const auto report = stats::GlobalFitEngine::report(*result);
    CHECK(report.find("GRID BOUNDARY") != std::string::npos);
    CHECK(report.find("SIMULATION") != std::string::npos);
    CHECK(report.find("software verification only") != std::string::npos);
    CHECK(report.find("confirmation NOT ESTABLISHED") != std::string::npos);
    const auto marker = report.find("\n{\n", report.find("INPUT SNAPSHOT"));
    REQUIRE(marker != std::string::npos);
    const auto end = report.find("\n\nVERDICT:", marker);
    const auto restored = stats::GlobalFitEngine::parseJson(report.substr(marker, end - marker));
    REQUIRE(restored);
    CHECK(restored->datasets[1].counts == data->datasets[1].counts);
    CHECK(restored->datasets[0].metadata == data->datasets[0].metadata);
}

TEST_CASE("Joint common-mass scan recovers a planted peak without declaring a discovery", "[statistics][global-fit]") {
    auto json = input();
    for (auto& dataset : json["datasets"]) {
        dataset["binEdges"] = {14, 15, 16, 17, 18, 19, 20};
        dataset["counts"] = {10, 10, 40, 40, 10, 10};
        dataset["model"]["expectedBackground"] = 60;
        dataset["model"]["peakResolution"] = 0.4;
        dataset["model"]["expectedSignal"] = 60;
    }
    const auto data = stats::GlobalFitEngine::parseJson(json.dump());
    REQUIRE(data);
    const auto result = stats::GlobalFitEngine::run(*data, {16, 18, 5, 8, 29});
    REQUIRE(result);
    CHECK(result->scan[result->bestIndex].mass == 17.0);
    CHECK(result->scan[result->bestIndex].statistic > 80.0);
    CHECK(result->nullMaxima.size() == 8);
    REQUIRE(result->exceeding == 0);
    REQUIRE(result->zeroExceedanceUpper95);
    CHECK_THAT(*result->zeroExceedanceUpper95, Catch::Matchers::WithinAbs(1 - std::pow(0.05, 1.0 / 8.0), 1e-14));
    CHECK(*result->zeroExceedanceUpper95 > 0.3);
    const auto repeated = stats::GlobalFitEngine::run(*data, {16, 18, 5, 8, 29});
    REQUIRE(repeated);
    CHECK(result->nullMaxima == repeated->nullMaxima);
    CHECK(stats::GlobalFitEngine::report(*result).find("not infinite significance") != std::string::npos);

    json["datasets"][0]["counts"] = {10, 40, 40, 10, 10, 10};
    json["datasets"][1]["counts"] = {10, 10, 10, 40, 40, 10};
    const auto misaligned = stats::GlobalFitEngine::parseJson(json.dump());
    REQUIRE(misaligned);
    const auto common = stats::GlobalFitEngine::run(*misaligned, {16, 18, 5, 2, 29});
    REQUIRE(common);
    double sumOfSeparateMaxima = 0.0;
    for (std::size_t d = 0; d < 2; ++d) {
        double maximum = 0.0;
        std::size_t index = 0;
        for (std::size_t j = 0; j < common->scan.size(); ++j) {
            const double q = 2 * (common->scan[j].fits[d].logLikelihood - common->backgroundFits[d].logLikelihood);
            if (q > maximum) { maximum = q; index = j; }
        }
        CHECK(common->scan[index].mass == (d == 0 ? 16.0 : 18.0));
        sumOfSeparateMaxima += maximum;
    }
    CHECK(common->scan[common->bestIndex].statistic < sumOfSeparateMaxima - 20.0);
}

TEST_CASE("Joint null data remain null and toys use independent streams and auxiliary constraints", "[statistics][global-fit]") {
    auto json = input();
    for (auto& dataset : json["datasets"]) dataset["counts"] = {20};
    const auto data = stats::GlobalFitEngine::parseJson(json.dump());
    REQUIRE(data);
    const auto result = stats::GlobalFitEngine::run(*data, {16, 18, 3, 12, 17});
    REQUIRE(result);
    CHECK_THAT(result->scan[result->bestIndex].statistic, Catch::Matchers::WithinAbs(0, 1e-12));
    CHECK(result->globalPValue == 1.0);
    CHECK_FALSE(result->zeroExceedanceUpper95);
    auto model = data->datasets[0].model;
    model.relativeUncertainty = {0.01, 0.01, 0.1, 0.1, 0.1};
    const auto first = stats::generateBackgroundToy(model, {}, 17, 0);
    const auto second = stats::generateBackgroundToy(model, {}, 17, 1);
    const auto repeat = stats::generateBackgroundToy(model, {}, 17, 0);
    REQUIRE(first);
    REQUIRE(second);
    REQUIRE(repeat);
    CHECK(first->globalObservables != second->globalObservables);
    CHECK(first->globalObservables == repeat->globalObservables);
    CHECK(first->counts == repeat->counts);
    auto uncertain = *data;
    for (auto& dataset : uncertain.datasets) dataset.model.relativeUncertainty = model.relativeUncertainty;
    const auto withNuisances = stats::GlobalFitEngine::run(uncertain, {16, 18, 3, 4, 17});
    REQUIRE(withNuisances);
    CHECK(withNuisances->nullMaxima.size() == 4);
}

TEST_CASE("Joint input rejects unsupported, missing and overlapping evidence rather than inventing it", "[statistics][global-fit]") {
    const auto reject = [](Json json) { CHECK_FALSE(stats::GlobalFitEngine::parseJson(json.dump())); };
    auto json = input();
    json["datasets"][1]["sampleId"] = json["datasets"][0]["sampleId"]; reject(json);
    json = input(); json["independence"]["independentSystematics"] = false; reject(json);
    json = input(); json["independence"]["disjointSamples"] = false; reject(json);
    json = input(); json["datasets"][0]["counts"] = {1.5}; reject(json);
    json = input(); json["datasets"][0]["counts"] = {-1}; reject(json);
    json = input(); json["datasets"][0]["counts"] = {9007199254740992ULL}; reject(json);
    json = input(); json["datasets"][0]["counts"] = {20, 20}; reject(json);
    json = input(); json["datasets"][0]["source"] = "  "; reject(json);
    json = input(); json["datasets"][0]["provenance"] = "THEORY"; reject(json);
    json = input(); json["datasets"][0]["massUnit"] = "keV"; reject(json);
    json = input(); json["datasets"][0]["model"]["relativeUncertainty"] = {0, 0}; reject(json);
    json = input(); json["datasets"][0]["model"]["relativeUncertainty"][0] = nullptr; reject(json);
    json = input(); json["datasets"][0]["model"]["covariance"] = {}; reject(json);
    json = input(); json["formatVersion"] = "2.0"; reject(json);
    CHECK_FALSE(stats::GlobalFitEngine::parseJson("{"));
    CHECK_FALSE(stats::GlobalFitEngine::parseJson(std::string(stats::GlobalFitEngine::MaximumFileBytes + 1, ' ')));
}

TEST_CASE("Joint scans enforce work bounds and never publish cancellation as success", "[statistics][global-fit]") {
    const auto data = stats::GlobalFitEngine::parseJson(input().dump());
    REQUIRE(data);
    CHECK_FALSE(stats::GlobalFitEngine::run(*data, {18, 16, 3, 1, 17}));
    CHECK_FALSE(stats::GlobalFitEngine::run(*data, {9, 18, 3, 1, 17}));
    CHECK_FALSE(stats::GlobalFitEngine::run(*data, {16, 18, 3, 0, 17}));
    CHECK_FALSE(stats::GlobalFitEngine::run(*data, {16, 18, 101, 10000, 17}));
    for (const std::size_t cutoff : {0U, 3U, 10U}) {
        std::stop_source stop;
        const auto cancelled = stats::GlobalFitEngine::run(*data, {16, 18, 3, 4, 17}, stop.get_token(),
            [&](std::size_t done, std::size_t) { if (done >= cutoff) stop.request_stop(); });
        REQUIRE_FALSE(cancelled);
        CHECK(cancelled.error().message.find("cancelled") != std::string::npos);
    }
}

TEST_CASE("Joint workflow loads sourced inputs and retains completed or failed state in session reports",
          "[controllers][persistence][global-fit]") {
    struct Fixture {
        std::filesystem::path path = std::filesystem::temp_directory_path() /
            ("x17-joint-unit-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + ".json");
        ~Fixture() {
            std::error_code error;
            std::filesystem::remove(path, error);
            CHECK_FALSE(error);
        }
    } fixture;
    {
        std::ofstream file{fixture.path};
        file << input().dump();
        REQUIRE(file.good());
    }
    x17::controllers::ApplicationController app;
    auto& controller = app.statistics();
    const auto wait = [&] {
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds{10};
        auto snapshot = controller.globalFitSnapshot();
        while (snapshot.status == x17::services::JobStatus::Running && std::chrono::steady_clock::now() < deadline) {
            std::this_thread::sleep_for(std::chrono::milliseconds{2});
            snapshot = controller.globalFitSnapshot();
        }
        return snapshot;
    };
    REQUIRE(controller.startGlobalFit({fixture.path, 16, 18, 3, 5, 17}));
    auto snapshot = wait();
    REQUIRE(snapshot.status == x17::services::JobStatus::Completed);
    REQUIRE(snapshot.result);
    CHECK(snapshot.completed == snapshot.requested);
    CHECK(app.workspace().fitStatus == x17::models::FitStatus::NotRun);
    CHECK(app.workspace().x17.mass.value.value() == 16.9);
    const auto sections = app.sessionAnalyses();
    REQUIRE(sections.size() == 1);
    CHECK(sections[0].name == "Joint spectrum search");
    const auto exported = Json::parse(x17::persistence::ProjectFile::reportJson(app.projectDocument(), sections));
    CHECK(exported["sessionAnalyses"][0]["details"] == snapshot.result->report);
    CHECK(app.summaryText().find("SIMULATION") != std::string::npos);
    REQUIRE(controller.startGlobalFit({fixture.path, 16, 18, 2.5, 5, 17}));
    snapshot = wait();
    CHECK(snapshot.status == x17::services::JobStatus::Failed);
    CHECK_FALSE(snapshot.result);
    REQUIRE(snapshot.error);
    CHECK(snapshot.error->message.find("integer mass points") != std::string::npos);
    CHECK(app.sessionAnalyses()[0].status == "Failed");
    REQUIRE(controller.startGlobalFit({fixture.path, 16, 18, 7, 10000, 17}));
    controller.cancelGlobalFit();
    snapshot = wait();
    CHECK(snapshot.status == x17::services::JobStatus::Cancelled);
    CHECK_FALSE(snapshot.result);
    CHECK_FALSE(x17::controllers::StatisticalController::runGlobalFit({fixture.path.wstring() + L".missing"}));
}

#include "statistics/ReplicationTest.h"
#include "controllers/ApplicationController.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <fstream>
#include <limits>

namespace {

using Json = nlohmann::json;
using Test = x17::statistics::ReplicationTest;

Json planJson() {
    return {{"formatVersion", "1.0"}, {"protocolId", "synthetic-replication-1"},
        {"hypothesis", "Synthetic minimum excess, not an X17 prediction"},
        {"predictionSource", "Analytic software fixture, no experimental data"},
        {"developmentSampleIds", {"synthetic-development"}}, {"familyAlpha", 0.05},
        {"channels", {{{"id", "channel-A"}, {"sampleId", "synthetic-holdout"}, {"selectionId", "selection-1"},
            {"selection", "Two disjoint synthetic counting regions"}, {"exposure", 100.0}, {"exposureUnit", "arbitrary-unit"},
            {"modelBasis", "Independent Poisson counts; no signal in the control; fixed transfer bounds"},
            {"lowerTransfer", 1.0}, {"upperTransfer", 1.0}, {"minimumSignalFraction", 3.0}}}}};
}

Json dataJson(std::uint64_t on = 2, std::uint64_t off = 6) {
    return {{"formatVersion", "1.0"}, {"protocolId", "synthetic-replication-1"},
        {"independence", {{"disjointFromDevelopment", true}, {"independentOnOff", true},
            {"fixedExposure", true}, {"basis", "Constructed software fixture; not authenticated experimental independence"}}},
        {"channels", {{{"id", "channel-A"}, {"sampleId", "synthetic-holdout"}, {"selectionId", "selection-1"},
            {"exposure", 100.0}, {"exposureUnit", "arbitrary-unit"}, {"source", "Synthetic counts"},
            {"version", "test-1"}, {"provenance", "SIMULATION"}, {"countsKind", "unweighted-integer"},
            {"on", on}, {"off", off}}}}};
}

struct Files {
    std::filesystem::path plan = std::filesystem::temp_directory_path() /
        (L"x17-replication-" + std::to_wstring(std::chrono::steady_clock::now().time_since_epoch().count()) + L"-\u00e9.json");
    std::filesystem::path data = plan.wstring() + L".counts.json";
    std::filesystem::path saved = plan.wstring() + L".frozen.json";
    ~Files() {
        for (const auto& path : {plan, data, saved}) {
            std::error_code error;
            std::filesystem::remove(path, error);
            CHECK_FALSE(error);
        }
    }
    static void write(const std::filesystem::path& path, const std::string& text) {
        std::ofstream file{path, std::ios::binary};
        file << text;
        REQUIRE(file.good());
    }
};

} // namespace

TEST_CASE("Frozen replication tests both an excess and a falsifiable minimum prediction", "[statistics][replication]") {
    const auto plan = Test::parsePlan(planJson().dump());
    const auto data = Test::parseData(dataJson().dump());
    REQUIRE(plan);
    REQUIRE(data);
    const auto result = Test::evaluate(*plan, *data);
    REQUIRE(result);
    CHECK(result->perTestAlpha == 0.025);
    CHECK_THAT(result->channels[0].excessP, Catch::Matchers::WithinAbs(247.0 / 256.0, 1e-14));
    CHECK_THAT(result->channels[0].deficitP, Catch::Matchers::WithinAbs(481.0 / 390625.0, 1e-14));
    CHECK_THAT(result->channels[0].adjustedDeficitP, Catch::Matchers::WithinAbs(962.0 / 390625.0, 1e-14));
    CHECK_FALSE(result->channels[0].backgroundRejected);
    CHECK(result->channels[0].minimumPredictionRejected);

    auto excess = *data;
    excess.channels[0].on = 8;
    excess.channels[0].off = 0;
    const auto excessResult = Test::evaluate(*plan, excess);
    REQUIRE(excessResult);
    CHECK_THAT(excessResult->channels[0].excessP, Catch::Matchers::WithinAbs(1.0 / 256.0, 1e-14));
    CHECK(excessResult->channels[0].backgroundRejected);
    CHECK_FALSE(excessResult->channels[0].minimumPredictionRejected);

    auto tooStrong = *plan;
    tooStrong.channels[0].minimumSignalFraction = 99;
    auto intermediate = *data;
    intermediate.channels[0].on = 12;
    intermediate.channels[0].off = 2;
    const auto both = Test::evaluate(tooStrong, intermediate);
    REQUIRE(both);
    CHECK(both->channels[0].backgroundRejected);
    CHECK(both->channels[0].minimumPredictionRejected);

    auto empty = *data;
    empty.channels[0].on = empty.channels[0].off = 0;
    const auto emptyResult = Test::evaluate(*plan, empty);
    REQUIRE(emptyResult);
    CHECK(emptyResult->channels[0].excessP == 1);
    CHECK(emptyResult->channels[0].deficitP == 1);
    CHECK_FALSE(emptyResult->channels[0].backgroundRejected);
    CHECK_FALSE(emptyResult->channels[0].minimumPredictionRejected);

    auto boundary = *plan;
    boundary.familyAlpha = 2.0 / 256.0;
    const auto at = Test::evaluate(boundary, excess);
    REQUIRE(at);
    CHECK(at->channels[0].backgroundRejected);
    boundary.familyAlpha = std::nextafter(boundary.familyAlpha, 0.0);
    const auto below = Test::evaluate(boundary, excess);
    REQUIRE(below);
    CHECK_FALSE(below->channels[0].backgroundRejected);
}

TEST_CASE("Replication keeps every channel, matches identifiers and adjusts both directions", "[statistics][replication]") {
    auto json = planJson();
    json["channels"].push_back(json["channels"][0]);
    json["channels"][1]["id"] = "channel-B";
    json["channels"][1]["sampleId"] = "synthetic-holdout-B";
    auto observations = dataJson();
    observations["channels"].push_back(observations["channels"][0]);
    observations["channels"][1]["id"] = "channel-B";
    observations["channels"][1]["sampleId"] = "synthetic-holdout-B";
    observations["channels"][1]["on"] = 0;
    observations["channels"][1]["off"] = 0;
    std::swap(observations["channels"][0], observations["channels"][1]);
    const auto plan = Test::parsePlan(json.dump());
    const auto data = Test::parseData(observations.dump());
    REQUIRE(plan);
    REQUIRE(data);
    const auto result = Test::evaluate(*plan, *data);
    REQUIRE(result);
    CHECK(result->perTestAlpha == 0.0125);
    CHECK_THAT(result->channels[0].adjustedDeficitP, Catch::Matchers::WithinAbs(4.0 * 481.0 / 390625.0, 1e-14));
    CHECK(result->channels[1].adjustedExcessP == 1);
    CHECK(result->channels[1].adjustedDeficitP == 1);
    const auto report = Test::report(*plan, *result);
    CHECK(report.find("channel-A | SIMULATION") < report.find("channel-B | SIMULATION"));
    CHECK(report.contains("Observed on/off 0/0"));
    CHECK(report.contains("MINIMUM SIGNAL PREDICTION REJECTED"));
    CHECK(report.contains("confirmation NOT ESTABLISHED"));
    CHECK(report.contains("NOT validation"));
    const auto restored = Test::parsePlan(Test::planJson(*plan));
    REQUIRE(restored);
    CHECK(restored->channels[1].sampleId == plan->channels[1].sampleId);
    const auto marker = report.find("OBSERVATION SNAPSHOT JSON\n") + std::string_view{"OBSERVATION SNAPSHOT JSON\n"}.size();
    const auto dataRestored = Test::parseData(report.substr(marker, report.find("\n\nVERDICT:", marker) - marker));
    REQUIRE(dataRestored);
    CHECK(dataRestored->channels[0].on == 0);
    CHECK(dataRestored->channels[1].on == 2);

    auto incomplete = *data;
    incomplete.channels.pop_back();
    CHECK_FALSE(Test::evaluate(*plan, incomplete));
}

TEST_CASE("Hard transfer bounds make both replication tails conservative", "[statistics][replication]") {
    auto plan = *Test::parsePlan(planJson().dump());
    auto data = *Test::parseData(dataJson().dump());
    plan.channels[0].lowerTransfer = 0.5;
    plan.channels[0].upperTransfer = 1.5;
    const auto wider = Test::evaluate(plan, data);
    REQUIRE(wider);
    CHECK(wider->channels[0].excessP > 247.0 / 256.0);
    CHECK(wider->channels[0].deficitP > 481.0 / 390625.0);

    for (const double transfer : {0.5, 1.0, 1.5}) {
        double falseExcess = 0, falseDeficit = 0;
        for (std::uint64_t on = 0; on <= 20; ++on) {
            data.channels[0].on = on;
            data.channels[0].off = 20 - on;
            const auto result = Test::evaluate(plan, data);
            REQUIRE(result);
            const double k = static_cast<double>(on);
            const auto mass = [k](double odds) {
                const double p = odds / (1 + odds);
                return std::exp(std::lgamma(21.0) - std::lgamma(k + 1) - std::lgamma(21 - k) +
                    k * std::log(p) + (20 - k) * std::log1p(-p));
            };
            if (result->channels[0].backgroundRejected) falseExcess += mass(transfer);
            if (result->channels[0].minimumPredictionRejected) falseDeficit += mass(transfer * 4.0);
        }
        CHECK(falseExcess <= plan.familyAlpha / 2 + 1e-13);
        CHECK(falseDeficit <= plan.familyAlpha / 2 + 1e-13);
    }
}

TEST_CASE("Replication rejects observed plans, ambiguous schemas and unsupported inputs", "[statistics][replication]") {
    auto plan = planJson();
    plan["channels"][0]["on"] = 2;
    CHECK_FALSE(Test::parsePlan(plan.dump()));
    plan = planJson(); plan["channels"][0]["sampleId"] = "synthetic-development";
    CHECK_FALSE(Test::parsePlan(plan.dump()));
    plan = planJson(); plan["channels"][0]["lowerTransfer"] = 2;
    CHECK_FALSE(Test::parsePlan(plan.dump()));
    plan = planJson(); plan["channels"][0]["minimumSignalFraction"] = nullptr;
    CHECK_FALSE(Test::parsePlan(plan.dump()));
    plan = planJson(); plan["familyAlpha"] = 1;
    CHECK_FALSE(Test::parsePlan(plan.dump()));
    plan = planJson(); plan["channels"].push_back(plan["channels"][0]);
    CHECK_FALSE(Test::parsePlan(plan.dump()));
    plan = planJson(); plan["channels"][0]["sampleId"] = " synthetic-holdout ";
    CHECK_FALSE(Test::parsePlan(plan.dump()));
    auto duplicate = planJson().dump();
    duplicate.insert(1, "\"familyAlpha\":0.9,");
    CHECK_FALSE(Test::parsePlan(duplicate));
    CHECK_FALSE(Test::parsePlan("{"));
    CHECK_FALSE(Test::parsePlan(std::string(Test::MaximumFileBytes + 1, ' ')));
    CHECK_FALSE(Test::parseData(std::string(Test::MaximumFileBytes + 1, ' ')));

    for (const Json count : {Json(-1), Json(1.5), Json(2.0), Json(1025), Json("2"), Json(true)}) {
        auto data = dataJson();
        data["channels"][0]["on"] = count;
        CHECK_FALSE(Test::parseData(data.dump()));
    }
    for (const auto flag : {"disjointFromDevelopment", "independentOnOff", "fixedExposure"}) {
        auto data = dataJson();
        data["independence"][flag] = false;
        CHECK_FALSE(Test::parseData(data.dump()));
    }
    auto data = dataJson(); data["channels"][0]["provenance"] = "THEORY";
    CHECK_FALSE(Test::parseData(data.dump()));
    data = dataJson(); data["channels"][0]["countsKind"] = "fitted-yield";
    CHECK_FALSE(Test::parseData(data.dump()));
    data = dataJson(); data["channels"][0]["source"] = " ";
    CHECK_FALSE(Test::parseData(data.dump()));
    data = dataJson(); data["channels"][0]["covariance"] = {};
    CHECK_FALSE(Test::parseData(data.dump()));
}

TEST_CASE("Replication rejects post-freeze sample selection and numerical failures", "[statistics][replication]") {
    auto plan = *Test::parsePlan(planJson().dump());
    const auto data = *Test::parseData(dataJson().dump());
    for (const auto& field : {"protocolId", "sampleId", "selectionId", "exposure", "exposureUnit", "id"}) {
        auto json = dataJson();
        if (std::string_view{field} == "protocolId") json[field] = "other";
        else if (std::string_view{field} == "exposure") json["channels"][0][field] = 101.0;
        else json["channels"][0][field] = "other";
        const auto changed = Test::parseData(json.dump());
        REQUIRE(changed);
        CHECK_FALSE(Test::evaluate(plan, *changed));
    }
    auto invalid = data;
    invalid.channels[0].off = std::numeric_limits<std::uint64_t>::max();
    CHECK_FALSE(Test::evaluate(plan, invalid));
    plan.familyAlpha = std::numeric_limits<double>::quiet_NaN();
    CHECK_FALSE(Test::evaluate(plan, data));
    plan.familyAlpha = 0.05;
    plan.channels[0].lowerTransfer = plan.channels[0].upperTransfer = 1e-6;
    invalid = data;
    invalid.channels[0].on = 1024;
    invalid.channels[0].off = 0;
    const auto underflow = Test::evaluate(plan, invalid);
    REQUIRE_FALSE(underflow);
    CHECK(underflow.error().message.contains("numerically"));
}

TEST_CASE("Replication session freezes, exports, gates unblinding and preserves its one result", "[controllers][persistence][replication]") {
    Files files;
    Files::write(files.plan, planJson().dump());
    Files::write(files.data, dataJson().dump());
    x17::controllers::ApplicationController app;
    auto& controller = app.statistics();
    CHECK_FALSE(controller.evaluateReplication(files.data));
    CHECK_FALSE(controller.markReplicationProtocolExported());
    CHECK_FALSE(controller.freezeReplication(files.plan, false));
    CHECK_FALSE(controller.replication());
    REQUIRE(controller.freezeReplication(files.plan, true));
    REQUIRE(controller.replication());
    CHECK_FALSE(controller.evaluateReplication(files.data));
    CHECK(app.sessionAnalyses()[0].status == "Frozen / export required");
    const auto frozen = controller.replication()->protocolJson;
    auto changed = planJson();
    changed["channels"][0]["minimumSignalFraction"] = 0.01;
    Files::write(files.plan, changed.dump());
    CHECK_FALSE(controller.freezeReplication(files.plan, true));
    CHECK(controller.replication()->protocolJson == frozen);

    Files::write(files.saved, frozen);
    REQUIRE(Test::loadPlan(files.saved));
    REQUIRE(controller.markReplicationProtocolExported());
    CHECK_FALSE(controller.evaluateReplication(files.plan.wstring() + L".missing"));
    CHECK_FALSE(controller.replication()->result);
    CHECK(controller.replication()->error);
    CHECK(app.sessionAnalyses()[0].status == "Input rejected");
    REQUIRE(controller.evaluateReplication(files.data));
    REQUIRE(controller.replication()->result);
    CHECK_FALSE(controller.replication()->error);
    CHECK(controller.replication()->result->channels[0].minimumPredictionRejected);
    CHECK(app.workspace().fitStatus == x17::models::FitStatus::NotRun);
    const auto original = controller.replication()->report;
    Files::write(files.data, dataJson(8, 0).dump());
    CHECK_FALSE(controller.evaluateReplication(files.data));
    CHECK(controller.replication()->report == original);
    CHECK(app.sessionAnalyses()[0].status == "Completed");
    CHECK(app.summaryText().contains(original));
    const auto exported = Json::parse(x17::persistence::ProjectFile::reportJson(app.projectDocument(), app.sessionAnalyses()));
    CHECK(exported["sessionAnalyses"][0]["details"] == original);
    CHECK(original.contains("SIMULATION"));
}

#include "statistics/MassResearch.h"
#include "statistics/EvidenceResearch.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <array>
#include <algorithm>
#include <cmath>
#include <limits>
#include <set>
#include <stop_token>
#include <nlohmann/json.hpp>

using namespace x17::statistics;
using Catch::Matchers::WithinAbs;

namespace {
auto syntheticMeasurements(double systematic = 0.0) {
    return std::array{
        MassMeasurement{"synthetic-a", "test", 10.0, 1.0, systematic, "unit-test fixture", x17::core::Provenance::SimulatedData},
        MassMeasurement{"synthetic-b", "test", 12.0, 1.0, systematic, "unit-test fixture", x17::core::Provenance::SimulatedData},
        MassMeasurement{"synthetic-c", "test", 14.0, 1.0, systematic, "unit-test fixture", x17::core::Provenance::SimulatedData}};
}
}

TEST_CASE("Recursive refinement recovers an independently known Gaussian fit", "[statistics][research]") {
    const auto data = syntheticMeasurements();
    const auto result = researchMass(data, {.minimumMass = 8.0, .maximumMass = 16.0});
    REQUIRE(result);
    CHECK(result->converged);
    CHECK_FALSE(result->boundaryLimited);
    CHECK_THAT(result->fit.mass, WithinAbs(12.0, 0.0001));
    CHECK_THAT(result->fit.standardError, WithinAbs(1.0 / std::sqrt(3.0), 1e-12));
    CHECK_THAT(result->fit.chiSquare, WithinAbs(8.0, 1e-7));
    REQUIRE(result->fit.compatibilityPValue);
    CHECK_THAT(*result->fit.compatibilityPValue, WithinAbs(std::exp(-4.0), 1e-8));
    CHECK(result->analyticDifference <= result->options.tolerance);
    CHECK(result->finalUpper - result->finalLower <= result->options.tolerance);
    REQUIRE_FALSE(result->steps.empty());
    CHECK(result->steps.size() <= result->options.maximumDepth);
    for (const auto& step : result->steps) {
        CHECK(step.lower <= 12.0);
        CHECK(step.upper >= 12.0);
    }
    REQUIRE(result->sensitivity.size() == 6);
    CHECK_THAT(result->sensitivity[3].fit.mass, WithinAbs(13.0, 1e-12));
    CHECK_THAT(result->sensitivity[4].fit.mass, WithinAbs(12.0, 1e-12));
    CHECK_THAT(result->sensitivity[5].fit.mass, WithinAbs(11.0, 1e-12));
}

TEST_CASE("Common systematics do not shrink like independent errors", "[statistics][research]") {
    const auto data = syntheticMeasurements(0.5);
    const auto result = researchMass(data, {.minimumMass = 8, .maximumMass = 16, .systematicCorrelation = 1.0});
    REQUIRE(result);
    CHECK_THAT(result->fit.standardError, WithinAbs(std::sqrt(1.0 / 3.0 + 0.25), 1e-12));
    CHECK_THAT(result->fit.chiSquare, WithinAbs(8.0, 1e-7));
    CHECK_THAT(result->sensitivity[0].fit.standardError, WithinAbs(std::sqrt(1.25 / 3.0), 1e-12));
    CHECK(result->sensitivity[0].fit.standardError < result->sensitivity[2].fit.standardError);
}

TEST_CASE("Mass contrasts retain signs and cancel only the shared systematic component", "[statistics][research]") {
    auto data = syntheticMeasurements(2.0);
    data[2].systematic = 3.0;
    for (const double rho : {0.0, 0.5, 1.0}) {
        const auto result = researchMass(data, {.minimumMass = 8, .maximumMass = 16, .systematicCorrelation = rho});
        REQUIRE(result);
        std::set<std::pair<std::size_t, std::size_t>> pairs;
        for (const auto& pair : result->contrasts) {
            REQUIRE(pair.first < pair.second);
            REQUIRE(pair.second < data.size());
            REQUIRE(pairs.emplace(pair.first, pair.second).second);
            const auto& a = data[pair.first];
            const auto& b = data[pair.second];
            CHECK(pair.difference == a.mass - b.mass);
            const double expected = 2.0 + a.systematic * a.systematic + b.systematic * b.systematic
                - 2.0 * rho * a.systematic * b.systematic;
            CHECK_THAT(pair.standardError, WithinAbs(std::sqrt(expected), 1e-12));
        }
        CHECK(pairs.size() == 3);
    }
}

TEST_CASE("Incompatible measurements are reported rather than tuned away", "[statistics][research]") {
    auto data = syntheticMeasurements();
    data[2].mass = 100.0;
    const auto result = researchMass(data, {.minimumMass = 1, .maximumMass = 150});
    REQUIRE(result);
    REQUIRE(result->fit.compatibilityPValue);
    CHECK(*result->fit.compatibilityPValue < 1e-100);
    CHECK(result->measurements.size() == 3);
    CHECK(result->sensitivity.size() == 6);
    CHECK(result->measurements[2].mass == 100.0);
}

TEST_CASE("Depth and boundary limits never publish a calibrated compatibility probability", "[statistics][research]") {
    const auto data = syntheticMeasurements();
    const auto shallow = researchMass(data, {.minimumMass = 8, .maximumMass = 16, .maximumDepth = 1});
    REQUIRE(shallow);
    CHECK_FALSE(shallow->converged);
    CHECK_FALSE(shallow->boundaryLimited);
    CHECK_FALSE(shallow->fit.compatibilityPValue);
    CHECK(massResearchReport(*shallow).find("DEPTH LIMIT - NOT CONVERGED") != std::string::npos);
    const auto boundary = researchMass(data, {.minimumMass = 15, .maximumMass = 16});
    REQUIRE(boundary);
    CHECK(boundary->converged);
    CHECK(boundary->boundaryLimited);
    CHECK_FALSE(boundary->fit.compatibilityPValue);
    CHECK_THAT(boundary->fit.mass, WithinAbs(15.0, 0.0001));
}

TEST_CASE("Published research preserves versioned source data and all sensitivity scenarios", "[statistics][research]") {
    const auto result = researchMass(publishedMassMeasurements(), {});
    REQUIRE(result);
    REQUIRE(result->fit.compatibilityPValue);
    double numerator = 0.0;
    double denominator = 0.0;
    for (const auto& datum : publishedMassMeasurements()) {
        const double weight = 1.0 / (datum.statistical * datum.statistical + datum.systematic * datum.systematic);
        numerator += datum.mass * weight;
        denominator += weight;
    }
    CHECK_THAT(result->fit.mass, WithinAbs(numerator / denominator, 0.0001));
    const auto report = massResearchReport(*result);
    CHECK(report.find("2209.10795v2 | C-12 | 17.03, 0.11, 0.2") != std::string::npos);
    CHECK(report.find("https://arxiv.org/abs/1912.11389v2") != std::string::npos);
    CHECK(report.find("No discovery p-value") != std::string::npos);
    CHECK(report.find("rho = 1.0") != std::string::npos);
    CHECK(report.find("Leave-one-out: omit 1504.01527v1") != std::string::npos);
    const auto repeated = researchMass(publishedMassMeasurements(), {});
    REQUIRE(repeated);
    CHECK(massResearchReport(*repeated) == report);
    INFO(report.substr(0, report.find("Input records used")));
    CHECK(result->converged);
}

TEST_CASE("Research rejects invalid data, duplicate sources and unbounded settings", "[statistics][research]") {
    const auto data = syntheticMeasurements();
    auto bad = data;
    bad[1].id = bad[0].id;
    CHECK(researchMass(bad, {}).error() == ResearchError::InvalidData);
    bad = data;
    bad[0].statistical = 0;
    CHECK(researchMass(bad, {}).error() == ResearchError::InvalidData);
    bad = data;
    bad[0].source.clear();
    CHECK(researchMass(bad, {}).error() == ResearchError::InvalidData);
    bad = data;
    bad[0].mass = std::numeric_limits<double>::quiet_NaN();
    CHECK(researchMass(bad, {}).error() == ResearchError::InvalidData);
    CHECK(researchMass({}, {}).error() == ResearchError::InvalidData);
    CHECK(researchMass(data, {.minimumMass = 19, .maximumMass = 15}).error() == ResearchError::InvalidOptions);
    CHECK(researchMass(data, {.tolerance = 0}).error() == ResearchError::InvalidOptions);
    CHECK(researchMass(data, {.maximumDepth = 97}).error() == ResearchError::InvalidOptions);
    CHECK(researchMass(data, {.systematicCorrelation = 1.1}).error() == ResearchError::InvalidOptions);
}

TEST_CASE("Research cancellation works within recursion and sensitivity tests", "[statistics][research]") {
    const auto data = syntheticMeasurements();
    for (const std::size_t stopAt : {std::size_t{2}, std::size_t{65}}) {
        std::stop_source source;
        std::size_t last = 0;
        const auto result = researchMass(data, {}, source.get_token(),
            [&](std::size_t completed, std::size_t total) {
                CHECK(completed >= last);
                CHECK(completed <= total);
                last = completed;
                if (completed >= stopAt) {
                    source.request_stop();
                }
            });
        CHECK_FALSE(result);
        CHECK(result.error() == ResearchError::Cancelled);
    }
    std::stop_source source;
    source.request_stop();
    CHECK(researchMass(data, {}, source.get_token()).error() == ResearchError::Cancelled);
}

TEST_CASE("Chi-square survival uses the correct distribution and validates inputs", "[statistics][research]") {
    REQUIRE(ChiSquare::survival(4.0, 1));
    CHECK_THAT(*ChiSquare::survival(4.0, 1), WithinAbs(std::erfc(std::sqrt(2.0)), 1e-12));
    CHECK_THAT(*ChiSquare::survival(4.0, 2), WithinAbs(std::exp(-2.0), 1e-12));
    CHECK(*ChiSquare::survival(0.0, 3) == 1.0);
    CHECK_FALSE(ChiSquare::survival(-1.0, 2));
    CHECK_FALSE(ChiSquare::survival(1.0, 0));
    CHECK_FALSE(ChiSquare::survival(std::numeric_limits<double>::infinity(), 2));
}

TEST_CASE("Offline evidence export preserves missing uncertainties, table rows and contrary results",
          "[statistics][research][evidence]") {
    const auto json = nlohmann::json::parse(x17::data::evidenceCatalogueJson());
    CHECK_FALSE(json.at("exhaustive").get<bool>());
    REQUIRE(json.at("records").size() == x17::data::evidenceCatalogue().size());
    std::set<std::string> ids;
    std::size_t directCaptureRows = 0;
    bool missingSystematic = false;
    bool nullLimit = false;
    bool weakExcess = false;
    bool theory = false;
    for (const auto& record : json.at("records")) {
        const auto id = record.at("id").get<std::string>();
        REQUIRE(ids.insert(id).second);
        CHECK(record.at("source").get<std::string>().starts_with("https://arxiv.org/"));
        CHECK_FALSE(record.at("locator").get<std::string>().empty());
        CHECK_FALSE(record.at("rawEventsBundled").get<bool>());
        if (id.starts_with("2205.07744v1-")) {
            ++directCaptureRows;
            REQUIRE(record.at("values").size() == 5);
            CHECK(record.at("mass").at("systematic") == 0.2);
            if (id.ends_with("-450")) {
                CHECK(record.at("values")[1].at("value") == 43);
                CHECK(record.at("values")[1].at("uncertainty") == 49);
            }
        } else if (id == "2308.06473v1") {
            missingSystematic = record.at("mass").at("systematic").is_null();
        } else if (id == "2411.07994v1-17.6") {
            nullLimit = record.at("mass").is_null() && record.at("values")[0].at("value") == 1.8e-6;
        } else if (id == "2505.24797v2") {
            weakExcess = record.at("mass").is_null() && record.at("values")[1].at("value") == 0.039;
        } else if (id == "2102.01127v2") {
            theory = record.at("provenance") == "THEORY";
        }
    }
    CHECK(directCaptureRows == 4);
    CHECK(missingSystematic);
    CHECK(nullLimit);
    CHECK(weakExcess);
    CHECK(theory);
}

TEST_CASE("Evidence exploration audits every record without stacking correlated mass alternatives",
          "[statistics][research][evidence]") {
    const auto result = exploreEvidence({}, {.couplingPoints = 5});
    REQUIRE(result);
    CHECK(result->audit.size() == x17::data::evidenceCatalogue().size());
    REQUIRE(result->familyFits.size() == 36);
    std::set<std::string> used;
    for (const auto& fit : result->familyFits) {
        REQUIRE(fit.records.size() == 3);
        std::set<std::string> families;
        std::vector<MassMeasurement> input;
        for (const auto& id : fit.records) {
            used.insert(id);
            const auto found = std::ranges::find(x17::data::evidenceCatalogue(), id, &x17::data::EvidenceRecord::id);
            REQUIRE(found != x17::data::evidenceCatalogue().end());
            REQUIRE(found->mass);
            REQUIRE(found->mass->systematic);
            CHECK(families.insert(found->massFamily).second);
            input.push_back({id, found->massFamily, found->mass->value, found->mass->statistical,
                *found->mass->systematic, found->source});
        }
        const auto expected = researchMass(input, {.systematicCorrelation = fit.correlation});
        REQUIRE(expected);
        CHECK(fit.fit.mass == expected->fit.mass);
        CHECK(fit.fit.compatibilityPValue == expected->fit.compatibilityPValue);
        CHECK(fit.converged);
        CHECK(fit.hypotheticalRangeFm > 11.0);
        CHECK(fit.hypotheticalRangeFm < 12.5);
    }
    for (const auto& record : x17::data::evidenceCatalogue()) {
        CHECK(used.contains(record.id) == (record.mass && record.mass->systematic));
    }
    const auto report = evidenceExplorationReport(*result);
    for (const auto& record : x17::data::evidenceCatalogue()) CHECK(report.find(record.id) != std::string::npos);
    CHECK(report.find("confirmation NOT ESTABLISHED") != std::string::npos);
    CHECK(report.find("NOT FITTED: systematic uncertainty not provided") != std::string::npos);
    const auto bounded = exploreEvidence({.minimumMass = 18, .maximumMass = 19}, {.couplingPoints = 2});
    REQUIRE(bounded);
    for (const auto& fit : bounded->familyFits) {
        CHECK(fit.boundaryLimited);
        CHECK_FALSE(fit.fit.compatibilityPValue);
    }
    const auto shallow = exploreEvidence({.maximumDepth = 1}, {.couplingPoints = 2});
    REQUIRE(shallow);
    for (const auto& fit : shallow->familyFits) {
        CHECK_FALSE(fit.converged);
        CHECK_FALSE(fit.fit.compatibilityPValue);
    }
}

TEST_CASE("Published coupling sweeps distinguish exclusions, boundaries and uncovered hypotheses",
          "[statistics][research][evidence]") {
    for (const auto& record : x17::data::evidenceCatalogue()) {
        if (!record.couplingExclusion) continue;
        const auto& bound = *record.couplingExclusion;
        const auto result = exploreEvidence({}, {bound.lower, bound.upper, 3});
        REQUIRE(result);
        const auto found = std::ranges::find(result->couplingScans, record.id, &CouplingScan::recordId);
        REQUIRE(found != result->couplingScans.end());
        CHECK(found->points.front().epsilon == bound.lower);
        CHECK(found->points.back().epsilon == bound.upper);
        CHECK(found->points.front().assessment == BoundAssessment::Boundary);
        CHECK(found->points.back().assessment == BoundAssessment::Boundary);
        CHECK(found->points[1].assessment == BoundAssessment::ExcludedUnderAssumptions);
        CHECK(found->excludedPoints == 1);
        CHECK_THAT(found->points[1].epsilon, WithinAbs(std::sqrt(bound.lower * bound.upper), 1e-14));
    }
    const auto outside = exploreEvidence({}, {0.01, 0.1, 2});
    REQUIRE(outside);
    for (const auto& scan : outside->couplingScans) {
        CHECK(scan.excludedPoints == 0);
        for (const auto& point : scan.points) CHECK(point.assessment == BoundAssessment::NotCovered);
    }
}

TEST_CASE("FASER reference retains integer counts and reproduces the reported rounded background agreement",
          "[statistics][research][evidence]") {
    const auto result = exploreEvidence({}, {.couplingPoints = 2});
    REQUIRE(result);
    REQUIRE(result->countingChecks.size() == 1);
    const auto& check = result->countingChecks.front();
    CHECK_THAT(check.sqrtQ0, WithinAbs(.611809178932698, 1e-12));
    CHECK(std::round(10 * check.sqrtQ0) / 10 == .6);
    const auto report = evidenceExplorationReport(*result);
    CHECK(report.contains("Preshower | 15 | 18.7 +/- 5.4 | -3.7"));
    CHECK(report.contains("Calorimeter | 74 | 62.9 +/- 19.7 | 11.1"));
    CHECK(report.contains("Magnet | 34 | 43.6 +/- 18.3 | -9.6"));
    CHECK(report.contains("Other | 17 | 21.9 +/- 7 | -4.9"));
    const auto records = nlohmann::json::parse(x17::data::evidenceCatalogueJson()).at("records");
    const auto it = std::ranges::find_if(records, [](const auto& r) { return r.contains("countingReference"); });
    REQUIRE(it != records.end());
    const auto& ref = it->at("countingReference");
    CHECK(ref.at("source") == check.input.source);
    CHECK(ref.at("signal").at("observed").is_number_unsigned());
    CHECK(ref.at("signal").at("observed") == 1);
    CHECK(ref.at("controls").size() == 4);
}

TEST_CASE("Published lifetime maps to total width and proper length without symmetric width errors",
          "[statistics][research][evidence]") {
    const auto result = exploreEvidence({}, {.couplingPoints = 2});
    REQUIRE(result);
    REQUIRE(result->lifetimes.size() == 1);
    const auto& lifetime = result->lifetimes.front();
    CHECK(lifetime.recordId == "2612.11335v1");
    CHECK(lifetime.lifetimePs == 4.9);
    REQUIRE(lifetime.endpoints);
    const auto checkScales = [](const DecayScales& scales, double ps) {
        CHECK_THAT(scales.totalWidthEV, WithinAbs(6.582119569e-16 / (ps * 1e-12), 1e-13));
        CHECK_THAT(scales.properLengthMm, WithinAbs(299792458.0 * (ps * 1e-12) * 1000.0, 1e-12));
    };
    checkScales(lifetime.central, 4.9);
    checkScales(lifetime.endpoints->atShortLifetime, 3.7);
    checkScales(lifetime.endpoints->atLongLifetime, 6.1);
    std::set<x17::physics::BosonSpinParity> spins;
    for (const auto& ceiling : lifetime.ceilings) {
        REQUIRE(spins.insert(ceiling.spin).second);
        REQUIRE(ceiling.endpointRange);
        const auto checkSaturation = [&](double coupling, double tauPs) {
            const auto width = x17::physics::electronPairWidth(ceiling.spin, x17::core::Mass{17.0},
                                                               x17::core::Coupling{coupling});
            REQUIRE(width);
            CHECK_THAT(width->value() * 1e6, WithinAbs(6.582119569e-4 / tauPs, 1e-13));
        };
        checkSaturation(ceiling.central, 4.9);
        checkSaturation(ceiling.endpointRange->first, 6.1);
        checkSaturation(ceiling.endpointRange->second, 3.7);
    }
    CHECK(spins.size() == 4);
}

TEST_CASE("Evidence exploration rejects unbounded grids and cancels inside each phase",
          "[statistics][research][evidence]") {
    CHECK(exploreEvidence({}, {0, 0.1, 10}).error() == ResearchError::InvalidExplorationOptions);
    CHECK(exploreEvidence({}, {0.1, 0.01, 10}).error() == ResearchError::InvalidExplorationOptions);
    CHECK(exploreEvidence({}, {1e-5, 0.01, 1002}).error() == ResearchError::InvalidExplorationOptions);
    CHECK(exploreEvidence({}, {1e-5, std::numeric_limits<double>::quiet_NaN(), 10}).error() == ResearchError::InvalidExplorationOptions);
    for (const std::size_t stopAt : {std::size_t{2}, std::size_t{38}}) {
        std::stop_source stop;
        std::size_t previous = 0;
        const auto result = exploreEvidence({}, {}, stop.get_token(), [&](std::size_t completed, std::size_t total) {
            CHECK(completed >= previous);
            CHECK(completed <= total);
            previous = completed;
            if (completed >= stopAt) stop.request_stop();
        });
        CHECK_FALSE(result);
        CHECK(result.error() == ResearchError::Cancelled);
    }
}

#include "data/NuclearAtlas.h"

#include <catch2/catch_test_macros.hpp>

#include <chrono>
#include <filesystem>
#include <fstream>
#include <string>

using namespace x17::data;

namespace {

constexpr std::string_view validDataset = R"json({
  "formatVersion": "1.0",
  "dataset": {
    "name": "Test fixture only",
    "version": "fixture-1",
    "provenance": "PUBLISHED PARAMETER",
    "source": "Test fixture; contains no scientific data"
  },
  "transitions": [
    {
      "isotope": "2H",
      "protonNumber": 1,
      "neutronNumber": 1,
      "excitationEnergy": { "value": 0.125, "unit": "MeV", "uncertainty": 0.001 },
      "initialSpinParity": "1+",
      "finalSpinParity": "0+",
      "transitionType": "M1"
    }
  ]
})json";

} // namespace

TEST_CASE("Nuclear atlas parses versioned dataset metadata and transition values",
          "[data][nuclear-atlas]") {
    const auto result = NuclearAtlas::parseJson(validDataset);
    REQUIRE(result.has_value());
    CHECK(result->formatVersion == "1.0");
    CHECK(result->name == "Test fixture only");
    CHECK(result->version == "fixture-1");
    CHECK(result->provenance == x17::core::Provenance::PublishedParameter);
    CHECK(result->source == "Test fixture; contains no scientific data");
    REQUIRE(result->transitions.size() == 1);
    const auto& transition = result->transitions.front();
    CHECK(transition.isotope == "2H");
    CHECK(transition.protonNumber == 1);
    CHECK(transition.neutronNumber == 1);
    REQUIRE(transition.excitationEnergy.has_value());
    CHECK(transition.excitationEnergy->value() == 0.125);
    REQUIRE(transition.excitationEnergyUncertainty.has_value());
    CHECK(transition.excitationEnergyUncertainty->value() == 0.001);
    CHECK(transition.initialSpinParity == "1+");
    CHECK(transition.finalSpinParity == "0+");
    CHECK(transition.transitionType == "M1");
}

TEST_CASE("User-input nuclear datasets are not relabelled as published measurements", "[data][nuclear-atlas]") {
    std::string input{validDataset};
    input.replace(input.find("PUBLISHED PARAMETER"), std::string{"PUBLISHED PARAMETER"}.size(), "USER INPUT");
    const auto parsed = NuclearAtlas::parseJson(input);
    REQUIRE(parsed);
    CHECK(parsed->provenance == x17::core::Provenance::UserInput);
    CHECK(parsed->source == "Test fixture; contains no scientific data");
}

TEST_CASE("Nuclear atlas preserves missing physical values as empty optionals", "[data][nuclear-atlas]") {
    std::string json{validDataset};
    const auto transitionStart = json.find("\"excitationEnergy\"");
    const auto transitionEnd = json.find("\n    }", transitionStart);
    REQUIRE(transitionStart != std::string::npos);
    REQUIRE(transitionEnd != std::string::npos);
    json.replace(transitionStart, transitionEnd - transitionStart,
        "\"excitationEnergy\": { \"value\": null, \"unit\": \"MeV\", \"uncertainty\": null },\n"
        "      \"initialSpinParity\": null,\n"
        "      \"finalSpinParity\": null,\n"
        "      \"transitionType\": null");

    const auto result = NuclearAtlas::parseJson(json);
    REQUIRE(result.has_value());
    const auto& transition = result->transitions.front();
    CHECK_FALSE(transition.excitationEnergy.has_value());
    CHECK_FALSE(transition.excitationEnergyUncertainty.has_value());
    CHECK_FALSE(transition.initialSpinParity.has_value());
    CHECK_FALSE(transition.finalSpinParity.has_value());
    CHECK_FALSE(transition.transitionType.has_value());
}

TEST_CASE("Nuclear atlas rejects malformed, unsupported and empty datasets", "[data][nuclear-atlas][errors]") {
    CHECK(NuclearAtlas::parseJson("{").error() == NuclearAtlasError::InvalidJson);

    std::string unsupported{validDataset};
    const auto versionStart = unsupported.find("\"1.0\"");
    REQUIRE(versionStart != std::string::npos);
    unsupported.replace(versionStart, 5, "\"2.0\"");
    CHECK(NuclearAtlas::parseJson(unsupported).error() == NuclearAtlasError::UnsupportedFormatVersion);

    std::string empty{validDataset};
    const auto transitionsStart = empty.find("\"transitions\"");
    REQUIRE(transitionsStart != std::string::npos);
    const auto arrayStart = empty.find('[', transitionsStart);
    const auto arrayEnd = empty.find(']', arrayStart);
    REQUIRE(arrayStart != std::string::npos);
    REQUIRE(arrayEnd != std::string::npos);
    empty.replace(arrayStart, arrayEnd - arrayStart + 1, "[]");
    CHECK(NuclearAtlas::parseJson(empty).error() == NuclearAtlasError::EmptyDataset);
}

TEST_CASE("Nuclear atlas requires provenance, MeV units and consistent nucleon counts",
          "[data][nuclear-atlas][validation]") {
    std::string missingSource{validDataset};
    const auto sourceStart = missingSource.find("    \"source\": \"Test fixture; contains no scientific data\"\n");
    REQUIRE(sourceStart != std::string::npos);
    missingSource.erase(sourceStart, std::string{
        "    \"source\": \"Test fixture; contains no scientific data\"\n"}.size());
    const auto provenanceComma = missingSource.find("\"provenance\": \"PUBLISHED PARAMETER\",");
    REQUIRE(provenanceComma != std::string::npos);
    missingSource.replace(provenanceComma, std::string{
        "\"provenance\": \"PUBLISHED PARAMETER\","}.size(),
        "\"provenance\": \"PUBLISHED PARAMETER\"");
    CHECK(NuclearAtlas::parseJson(missingSource).error() == NuclearAtlasError::MissingField);

    std::string wrongUnit{validDataset};
    const auto unitStart = wrongUnit.find("\"MeV\"");
    REQUIRE(unitStart != std::string::npos);
    wrongUnit.replace(unitStart, 5, "\"fm\"");
    CHECK(NuclearAtlas::parseJson(wrongUnit).error() == NuclearAtlasError::InvalidField);

    std::string mismatch{validDataset};
    const auto protonStart = mismatch.find("\"protonNumber\": 1");
    REQUIRE(protonStart != std::string::npos);
    mismatch.replace(protonStart, std::string{"\"protonNumber\": 1"}.size(), "\"protonNumber\": 2");
    CHECK(NuclearAtlas::parseJson(mismatch).error() == NuclearAtlasError::InconsistentNucleonCount);
}

TEST_CASE("Nuclear atlas loads JSON files and reports missing paths", "[data][nuclear-atlas][files]") {
    const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    const auto path = std::filesystem::temp_directory_path() /
        ("x17-nuclear-atlas-test-" + std::to_string(stamp) + ".json");
    {
        std::ofstream output{path, std::ios::binary};
        REQUIRE(output.good());
        output << validDataset;
        REQUIRE(output.good());
    }

    const auto loaded = NuclearAtlas::loadFile(path);
    std::error_code removeError;
    std::filesystem::remove(path, removeError);
    REQUIRE_FALSE(removeError);
    REQUIRE(loaded.has_value());
    CHECK(loaded->transitions.size() == 1);

    const auto missing = NuclearAtlas::loadFile(path);
    REQUIRE_FALSE(missing.has_value());
    CHECK(missing.error() == NuclearAtlasError::FileOpenFailed);
}

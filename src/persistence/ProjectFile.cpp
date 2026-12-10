#include "persistence/ProjectFile.h"

#include "core/Provenance.h"
#include "optimization/ExperimentDesigner.h"

#include <nlohmann/json.hpp>

#include <array>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <limits>
#include <ranges>
#include <format>
#include <string>
#include <utility>

namespace x17::persistence {

namespace {

using Json = nlohmann::json;

[[nodiscard]] std::string_view spinParityName(models::SpinParity value) noexcept {
    switch (value) {
    case models::SpinParity::Vector: return "Vector";
    case models::SpinParity::AxialVector: return "AxialVector";
    case models::SpinParity::Scalar: return "Scalar";
    case models::SpinParity::Pseudoscalar: return "Pseudoscalar";
    }
    return "Unknown";
}

[[nodiscard]] std::optional<models::SpinParity> parseSpinParity(std::string_view value) noexcept {
    if (value == "Vector") return models::SpinParity::Vector;
    if (value == "AxialVector") return models::SpinParity::AxialVector;
    if (value == "Scalar") return models::SpinParity::Scalar;
    if (value == "Pseudoscalar") return models::SpinParity::Pseudoscalar;
    return std::nullopt;
}

[[nodiscard]] std::string_view themeName(models::ThemePreference value) noexcept {
    switch (value) {
    case models::ThemePreference::System: return "System";
    case models::ThemePreference::Light: return "Light";
    case models::ThemePreference::Dark: return "Dark";
    }
    return "Unknown";
}

[[nodiscard]] std::optional<models::ThemePreference> parseTheme(std::string_view value) noexcept {
    if (value == "System") return models::ThemePreference::System;
    if (value == "Light") return models::ThemePreference::Light;
    if (value == "Dark") return models::ThemePreference::Dark;
    return std::nullopt;
}

[[nodiscard]] std::string_view samplingName(simulation::AngularSampling value) noexcept {
    switch (value) {
    case simulation::AngularSampling::IsotropicPhaseSpaceApproximation: return "IsotropicPhaseSpaceApproximation";
    case simulation::AngularSampling::SpinPolarizationModel: return "SpinPolarizationModel";
    }
    return "Unknown";
}

[[nodiscard]] std::optional<simulation::AngularSampling> parseSampling(std::string_view value) noexcept {
    if (value == "IsotropicPhaseSpaceApproximation") return simulation::AngularSampling::IsotropicPhaseSpaceApproximation;
    if (value == "SpinPolarizationModel") return simulation::AngularSampling::SpinPolarizationModel;
    return std::nullopt;
}

[[nodiscard]] std::string_view polarizationName(physics::PolarizationState value) noexcept {
    switch (value) {
    case physics::PolarizationState::Unpolarized: return "Unpolarized";
    case physics::PolarizationState::Longitudinal: return "Longitudinal";
    case physics::PolarizationState::Transverse: return "Transverse";
    }
    return "Unknown";
}

[[nodiscard]] std::optional<physics::PolarizationState> parsePolarization(std::string_view value) noexcept {
    if (value == "Unpolarized") return physics::PolarizationState::Unpolarized;
    if (value == "Longitudinal") return physics::PolarizationState::Longitudinal;
    if (value == "Transverse") return physics::PolarizationState::Transverse;
    return std::nullopt;
}

[[nodiscard]] std::string_view directionName(simulation::ParentDirectionMode value) noexcept {
    switch (value) {
    case simulation::ParentDirectionMode::AsGiven: return "AlongLabZ";
    case simulation::ParentDirectionMode::IsotropicInLab: return "IsotropicInLab";
    }
    return "Unknown";
}

[[nodiscard]] std::optional<simulation::ParentDirectionMode> parseDirection(std::string_view value) noexcept {
    if (value == "AlongLabZ") return simulation::ParentDirectionMode::AsGiven;
    if (value == "IsotropicInLab") return simulation::ParentDirectionMode::IsotropicInLab;
    return std::nullopt;
}

[[nodiscard]] bool validSettings(const models::SimulationSettings& settings, models::SpinParity spin) {
    if (samplingName(settings.angularSampling) == "Unknown" ||
        polarizationName(settings.polarization) == "Unknown" ||
        directionName(settings.parentDirection) == "Unknown" ||
        !std::isfinite(settings.parentKineticEnergyMeV) || settings.parentKineticEnergyMeV < 0.0) {
        return false;
    }
    if (settings.angularSampling == simulation::AngularSampling::SpinPolarizationModel &&
        !physics::DecayAngularModel::create(models::toPhysics(spin), settings.polarization)) {
        return false;
    }
    return !settings.detector || simulation::DetectorModel::create(*settings.detector).has_value();
}

[[nodiscard]] Json detectorJson(const std::optional<simulation::DetectorParameters>& detector) {
    if (!detector) return nullptr;
    Json deadRegions = Json::array();
    for (const auto& region : detector->deadRegions) {
        deadRegions.push_back({
            {"thetaMinRad", region.thetaMinRad}, {"thetaMaxRad", region.thetaMaxRad},
            {"phiMinRad", region.phiMinRad}, {"phiMaxRad", region.phiMaxRad}});
    }
    return Json{
        {"model", "ParametricSimplified"},
        {"angularResolutionRad", detector->angularResolutionRad},
        {"relativeEnergyResolution", detector->relativeEnergyResolution},
        {"acceptanceMinPolarRad", detector->acceptanceMinPolarRad},
        {"acceptanceMaxPolarRad", detector->acceptanceMaxPolarRad},
        {"efficiency", detector->efficiency},
        {"kineticEnergyThresholdMeV", detector->kineticEnergyThreshold.value()},
        {"deadRegions", std::move(deadRegions)},
        {"provenance", "USER INPUT"}};
}

[[nodiscard]] Json settingsJson(const models::SimulationSettings& settings) {
    return Json{
        {"angularSampling", samplingName(settings.angularSampling)},
        {"polarization", polarizationName(settings.polarization)},
        {"parentKineticEnergyMeV", settings.parentKineticEnergyMeV},
        {"parentDirection", directionName(settings.parentDirection)},
        {"detector", detectorJson(settings.detector)}};
}

struct NonNumericField {};

[[nodiscard]] double readNumber(const Json& object, std::string_view key) {
    const auto& value = object.at(key);
    if (!value.is_number()) throw NonNumericField{};
    return value.get<double>();
}

/// Fields other than angularSampling are optional so that version 1.0 files written
/// before spin and detector support still load with their original meaning.
[[nodiscard]] std::optional<models::SimulationSettings> parseSettings(const Json& input) try {
    if (!input.is_object() || !input.contains("angularSampling") || !input.at("angularSampling").is_string()) {
        return std::nullopt;
    }
    models::SimulationSettings settings;
    const auto sampling = parseSampling(input.at("angularSampling").get<std::string>());
    if (!sampling) return std::nullopt;
    settings.angularSampling = *sampling;
    if (input.contains("polarization")) {
        const auto polarization = parsePolarization(input.at("polarization").get<std::string>());
        if (!polarization) return std::nullopt;
        settings.polarization = *polarization;
    }
    if (input.contains("parentKineticEnergyMeV")) {
        settings.parentKineticEnergyMeV = readNumber(input, "parentKineticEnergyMeV");
    }
    if (input.contains("parentDirection")) {
        const auto direction = parseDirection(input.at("parentDirection").get<std::string>());
        if (!direction) return std::nullopt;
        settings.parentDirection = *direction;
    }
    if (input.contains("detector") && !input.at("detector").is_null()) {
        const auto& detector = input.at("detector");
        if (!detector.is_object() || detector.at("model").get<std::string>() != "ParametricSimplified") {
            return std::nullopt;
        }
        simulation::DetectorParameters parameters;
        parameters.angularResolutionRad = readNumber(detector, "angularResolutionRad");
        parameters.relativeEnergyResolution = readNumber(detector, "relativeEnergyResolution");
        parameters.acceptanceMinPolarRad = readNumber(detector, "acceptanceMinPolarRad");
        parameters.acceptanceMaxPolarRad = readNumber(detector, "acceptanceMaxPolarRad");
        parameters.efficiency = readNumber(detector, "efficiency");
        parameters.kineticEnergyThreshold = core::Energy{readNumber(detector, "kineticEnergyThresholdMeV")};
        const auto& regions = detector.at("deadRegions");
        if (!regions.is_array() || regions.size() > 64) return std::nullopt;
        for (const auto& region : regions) {
            parameters.deadRegions.push_back({
                readNumber(region, "thetaMinRad"), readNumber(region, "thetaMaxRad"),
                readNumber(region, "phiMinRad"), readNumber(region, "phiMaxRad")});
        }
        settings.detector = std::move(parameters);
    }
    return settings;
} catch (const NonNumericField&) {
    return std::nullopt;
}

[[nodiscard]] bool validProvenance(core::Provenance value) noexcept {
    return core::label(value) != "UNKNOWN";
}

[[nodiscard]] Json tagged(double value, std::string_view unit, core::Provenance provenance) {
    return Json{{"value", value}, {"unit", unit}, {"provenance", core::label(provenance)}};
}

[[nodiscard]] Json optionalTagged(const std::optional<models::TaggedValue<double>>& value,
    std::string_view unit) {
    if (!value) return nullptr;
    return tagged(value->value, unit, value->provenance);
}

[[nodiscard]] std::optional<core::Provenance> parseProvenance(std::string_view value) noexcept {
    constexpr std::array values{
        core::Provenance::ExperimentalData, core::Provenance::PublishedParameter,
        core::Provenance::HypotheticalParameter, core::Provenance::SimulatedData,
        core::Provenance::StatisticalResult, core::Provenance::TheoreticalInterpretation,
        core::Provenance::PhysicalConstant, core::Provenance::UserInput, core::Provenance::Computed};
    for (const auto provenance : values) {
        if (core::label(provenance) == value) return provenance;
    }
    return std::nullopt;
}

[[nodiscard]] bool hasText(std::string_view text) noexcept {
    return std::ranges::any_of(text, [](unsigned char ch) { return !std::isspace(ch); });
}

[[nodiscard]] bool validDocument(const ProjectDocument& document) {
    const auto& hypothesis = document.hypothesis;
    if (spinParityName(hypothesis.spinParity) == "Unknown" ||
        !hypothesis.mass.value.isFinite() || hypothesis.mass.value.value() <= 0.0 ||
        !validProvenance(hypothesis.mass.provenance)) {
        return false;
    }
    if (hypothesis.width &&
        (!hypothesis.width->value.isFinite() || hypothesis.width->value.value() < 0.0 ||
            !validProvenance(hypothesis.width->provenance))) {
        return false;
    }
    for (const auto* coupling : {&hypothesis.electronCoupling, &hypothesis.protonCoupling, &hypothesis.neutronCoupling}) {
        if (*coupling && (!(*coupling)->value.isFinite() || !validProvenance((*coupling)->provenance))) {
            return false;
        }
    }
    if (hypothesis.branchingRatioToElectrons &&
        (!std::isfinite(hypothesis.branchingRatioToElectrons->value) ||
            hypothesis.branchingRatioToElectrons->value < 0.0 ||
            hypothesis.branchingRatioToElectrons->value > 1.0 ||
            !validProvenance(hypothesis.branchingRatioToElectrons->provenance))) {
        return false;
    }
    if (themeName(document.theme) == "Unknown" ||
        document.experiments.size() > optimization::ExperimentDesigner::MaximumCandidates ||
        document.datasetReferences.size() > ProjectFile::MaximumDatasetReferences) {
        return false;
    }
    if (!document.experiments.empty() && !optimization::ExperimentDesigner::rank(document.experiments)) {
        return false;
    }
    if (std::ranges::any_of(document.datasetReferences, [](const auto& reference) { return !hasText(reference); })) {
        return false;
    }
    if (!validSettings(document.simulationSettings, document.hypothesis.spinParity)) {
        return false;
    }
    if (document.lastSimulation) {
        const auto& run = *document.lastSimulation;
        constexpr std::array knownStatuses{"Idle", "Running", "Completed", "Cancelled", "Failed", "Interrupted"};
        if (std::ranges::find(knownStatuses, run.status) == knownStatuses.end() ||
            !std::isfinite(run.parentMassMeV) ||
            run.parentMassMeV <= 0.0 || run.completedEvents > run.requestedEvents) {
            return false;
        }
        if (run.settings && (samplingName(run.settings->angularSampling) == "Unknown" ||
            polarizationName(run.settings->polarization) == "Unknown" ||
            directionName(run.settings->parentDirection) == "Unknown" ||
            !std::isfinite(run.settings->parentKineticEnergyMeV) ||
            run.settings->parentKineticEnergyMeV < 0.0 ||
            (run.settings->detector && !simulation::DetectorModel::create(*run.settings->detector)))) {
            return false;
        }
    }
    return true;
}

[[nodiscard]] Json candidateJson(const optimization::ExperimentCandidate& candidate) {
    return {
        {"isotope", candidate.isotope},
        {"transition", candidate.transition},
        {"beamEnergyMeV", candidate.beamEnergyMeV},
        {"detectorResolutionMeV", candidate.detectorResolutionMeV},
        {"angularAcceptance", candidate.angularAcceptance},
        {"eventCount", candidate.eventCount},
        {"expectedH0YieldPerEvent", candidate.expectedH0YieldPerEvent},
        {"expectedH1YieldPerEvent", candidate.expectedH1YieldPerEvent},
        {"predictionBasis", candidate.predictionBasis}};
}

[[nodiscard]] Json hypothesisJson(const models::X17Hypothesis& hypothesis) {
    return {
        {"spinParity", spinParityName(hypothesis.spinParity)},
        {"mass", tagged(hypothesis.mass.value.value(), "MeV/c^2", hypothesis.mass.provenance)},
        {"width", hypothesis.width
            ? tagged(hypothesis.width->value.value(), "MeV", hypothesis.width->provenance)
            : Json(nullptr)},
        {"couplings", {
            {"electron", hypothesis.electronCoupling
                ? tagged(hypothesis.electronCoupling->value.value(), "dimensionless", hypothesis.electronCoupling->provenance)
                : Json(nullptr)},
            {"proton", hypothesis.protonCoupling
                ? tagged(hypothesis.protonCoupling->value.value(), "dimensionless", hypothesis.protonCoupling->provenance)
                : Json(nullptr)},
            {"neutron", hypothesis.neutronCoupling
                ? tagged(hypothesis.neutronCoupling->value.value(), "dimensionless", hypothesis.neutronCoupling->provenance)
                : Json(nullptr)} }},
        {"branchingRatioToElectrons", optionalTagged(hypothesis.branchingRatioToElectrons, "ratio")}};
}

[[nodiscard]] std::string csvEscape(std::string_view value) {
    std::string result{"\""};
    for (const char ch : value) {
        if (ch == '"') result += "\"\"";
        else result += ch;
    }
    result += '"';
    return result;
}

[[nodiscard]] bool isInteger(const Json& value) noexcept {
    return value.is_number_integer() || value.is_number_unsigned();
}

} // namespace

std::expected<std::string, ProjectFileError> ProjectFile::serialize(const ProjectDocument& document) {
    if (!validDocument(document)) {
        return std::unexpected(ProjectFileError::InvalidField);
    }
    Json lastSimulation = nullptr;
    if (document.lastSimulation) {
        const auto& run = *document.lastSimulation;
        lastSimulation = Json{
            {"status", run.status},
            {"randomSeed", run.randomSeed},
            {"requestedEvents", run.requestedEvents},
            {"completedEvents", run.completedEvents},
            {"parentMassMeV", run.parentMassMeV},
            {"resultPayloadAvailable", run.resultPayloadAvailable},
            {"settings", run.settings ? settingsJson(*run.settings) : Json(nullptr)},
            {"spinParity", run.spinParity ? Json(spinParityName(*run.spinParity)) : Json(nullptr)},
            {"provenance", "SIMULATION"}};
    }
    Json experiments = Json::array();
    for (const auto& candidate : document.experiments) experiments.push_back(candidateJson(candidate));
    Json output{
        {"formatVersion", "1.0"},
        {"models", {{"x17", hypothesisJson(document.hypothesis)}}},
        {"simulationSettings", settingsJson(document.simulationSettings)},
        {"experiments", std::move(experiments)},
        {"datasetReferences", document.datasetReferences},
        {"layoutPreferences", {{"theme", themeName(document.theme)}}},
        {"resultsMetadata", {
            {"completedMonteCarloEvents", document.completedMonteCarloEvents},
            {"lastSimulation", std::move(lastSimulation)}}}};
    const auto text = output.dump(2);
    if (text.size() > MaximumFileBytes) {
        return std::unexpected(ProjectFileError::FileTooLarge);
    }
    return text;
}

std::expected<ProjectDocument, ProjectFileError> ProjectFile::parse(std::string_view jsonText) {
    if (jsonText.empty()) return std::unexpected(ProjectFileError::EmptyInput);
    if (jsonText.size() > MaximumFileBytes) return std::unexpected(ProjectFileError::FileTooLarge);

    Json input;
    try {
        input = Json::parse(jsonText);
    } catch (const Json::parse_error&) {
        return std::unexpected(ProjectFileError::InvalidJson);
    }
    try {
        if (!input.is_object() || !input.contains("formatVersion") ||
            !input.at("formatVersion").is_string()) {
            return std::unexpected(ProjectFileError::MissingField);
        }
        constexpr std::array requiredFields{
            "models", "simulationSettings", "experiments", "datasetReferences",
            "layoutPreferences", "resultsMetadata"};
        if (std::ranges::any_of(requiredFields, [&input](std::string_view field) {
            return !input.contains(field);
        })) {
            return std::unexpected(ProjectFileError::MissingField);
        }
        const std::string version = input.at("formatVersion").get<std::string>();
        if (!version.starts_with("1.")) {
            return std::unexpected(ProjectFileError::UnsupportedFormatVersion);
        }
        const auto& x17 = input.at("models").at("x17");
        const auto& themeValue = input.at("layoutPreferences").at("theme");
        if (!themeValue.is_string()) return std::unexpected(ProjectFileError::InvalidField);
        const auto spin = parseSpinParity(x17.at("spinParity").get<std::string>());
        const auto theme = parseTheme(themeValue.get<std::string>());
        if (!spin || !theme) return std::unexpected(ProjectFileError::InvalidField);

        auto readTagged = [](const Json& value, std::string_view expectedUnit)
            -> std::expected<std::pair<double, core::Provenance>, ProjectFileError> {
            if (!value.is_object() || !value.contains("value") || !value.contains("unit") ||
                !value.contains("provenance") || !value.at("value").is_number() ||
                !value.at("unit").is_string() || !value.at("provenance").is_string() ||
                value.at("unit").get<std::string>() != expectedUnit) {
                return std::unexpected(ProjectFileError::InvalidField);
            }
            const double number = value.at("value").get<double>();
            const auto provenance = parseProvenance(value.at("provenance").get<std::string>());
            if (!std::isfinite(number) || !provenance) {
                return std::unexpected(ProjectFileError::InvalidField);
            }
            return std::pair{number, *provenance};
        };
        auto readOptionalTagged = [&](const Json& value, std::string_view unit)
            -> std::expected<std::optional<models::TaggedValue<double>>, ProjectFileError> {
            if (value.is_null()) return std::optional<models::TaggedValue<double>>{};
            const auto parsed = readTagged(value, unit);
            if (!parsed) return std::unexpected(parsed.error());
            return std::optional{models::TaggedValue<double>{parsed->first, parsed->second}};
        };

        const auto mass = readTagged(x17.at("mass"), "MeV/c^2");
        if (!mass) return std::unexpected(mass.error());
        ProjectDocument document;
        document.hypothesis.spinParity = *spin;
        document.hypothesis.mass = {
            core::Mass{mass->first}, mass->second};
        const auto width = readOptionalTagged(x17.at("width"), "MeV");
        const auto branching = readOptionalTagged(x17.at("branchingRatioToElectrons"), "ratio");
        if (!width || !branching) return std::unexpected(ProjectFileError::InvalidField);
        if (*width) document.hypothesis.width = models::TaggedValue<core::Energy>{
            core::Energy{(**width).value}, (**width).provenance};
        document.hypothesis.branchingRatioToElectrons = *branching;

        const auto& couplings = x17.at("couplings");
        auto parseCoupling = [&](std::string_view key)
            -> std::expected<std::optional<models::TaggedValue<core::Coupling>>, ProjectFileError> {
            const auto parsed = readOptionalTagged(couplings.at(key), "dimensionless");
            if (!parsed) return std::unexpected(parsed.error());
            if (!*parsed) return std::optional<models::TaggedValue<core::Coupling>>{};
            const auto& value = **parsed;
            return std::optional{models::TaggedValue<core::Coupling>{
                core::Coupling{value.value}, value.provenance}};
        };
        const auto electron = parseCoupling("electron");
        const auto proton = parseCoupling("proton");
        const auto neutron = parseCoupling("neutron");
        if (!electron || !proton || !neutron) return std::unexpected(ProjectFileError::InvalidField);
        document.hypothesis.electronCoupling = *electron;
        document.hypothesis.protonCoupling = *proton;
        document.hypothesis.neutronCoupling = *neutron;
        document.theme = *theme;

        const auto settings = parseSettings(input.at("simulationSettings"));
        if (!settings) {
            return std::unexpected(ProjectFileError::InvalidField);
        }
        document.simulationSettings = *settings;
        const auto& experiments = input.at("experiments");
        if (!experiments.is_array()) return std::unexpected(ProjectFileError::InvalidField);
        if (experiments.size() > optimization::ExperimentDesigner::MaximumCandidates) {
            return std::unexpected(ProjectFileError::TooManyRecords);
        }
        for (const auto& item : experiments) {
            if (!item.is_object() || !isInteger(item.at("eventCount"))) {
                return std::unexpected(ProjectFileError::InvalidField);
            }
            optimization::ExperimentCandidate candidate{
                .isotope = item.at("isotope").get<std::string>(),
                .transition = item.at("transition").get<std::string>(),
                .beamEnergyMeV = item.at("beamEnergyMeV").get<double>(),
                .detectorResolutionMeV = item.at("detectorResolutionMeV").get<double>(),
                .angularAcceptance = item.at("angularAcceptance").get<double>(),
                .eventCount = item.at("eventCount").get<std::uint64_t>(),
                .expectedH0YieldPerEvent = item.at("expectedH0YieldPerEvent").get<double>(),
                .expectedH1YieldPerEvent = item.at("expectedH1YieldPerEvent").get<double>(),
                .predictionBasis = item.at("predictionBasis").get<std::string>()};
            document.experiments.push_back(std::move(candidate));
        }

        const auto& references = input.at("datasetReferences");
        if (!references.is_array()) return std::unexpected(ProjectFileError::InvalidField);
        if (references.size() > MaximumDatasetReferences) {
            return std::unexpected(ProjectFileError::TooManyRecords);
        }
        document.datasetReferences = references.get<std::vector<std::string>>();

        const auto& results = input.at("resultsMetadata");
        if (!isInteger(results.at("completedMonteCarloEvents"))) {
            return std::unexpected(ProjectFileError::InvalidField);
        }
        document.completedMonteCarloEvents = results.at("completedMonteCarloEvents").get<std::uint64_t>();
        const auto& run = results.at("lastSimulation");
        if (!run.is_null()) {
            if (!isInteger(run.at("randomSeed")) || !isInteger(run.at("requestedEvents")) ||
                !isInteger(run.at("completedEvents"))) {
                return std::unexpected(ProjectFileError::InvalidField);
            }
            document.lastSimulation = SimulationRunMetadata{
                .status = run.at("status").get<std::string>(),
                .randomSeed = run.at("randomSeed").get<std::uint64_t>(),
                .requestedEvents = run.at("requestedEvents").get<std::size_t>(),
                .completedEvents = run.at("completedEvents").get<std::size_t>(),
                .parentMassMeV = run.at("parentMassMeV").get<double>(),
                .resultPayloadAvailable = run.at("resultPayloadAvailable").get<bool>()};
            if (run.contains("settings") && !run.at("settings").is_null()) {
                const auto runSettings = parseSettings(run.at("settings"));
                if (!runSettings) return std::unexpected(ProjectFileError::InvalidField);
                document.lastSimulation->settings = *runSettings;
            }
            if (run.contains("spinParity") && !run.at("spinParity").is_null()) {
                const auto runSpin = parseSpinParity(run.at("spinParity").get<std::string>());
                if (!runSpin) return std::unexpected(ProjectFileError::InvalidField);
                document.lastSimulation->spinParity = *runSpin;
            }
        }
        if (!validDocument(document)) return std::unexpected(ProjectFileError::InvalidField);
        return document;
    } catch (const Json::out_of_range&) {
        return std::unexpected(ProjectFileError::MissingField);
    } catch (const Json::exception&) {
        return std::unexpected(ProjectFileError::InvalidField);
    }
}

std::string ProjectFile::reportJson(const ProjectDocument& document, std::span<const ReportSection> analyses) {
    Json parameters = Json::object();
    parameters["mass"] = tagged(document.hypothesis.mass.value.value(), "MeV/c^2",
        document.hypothesis.mass.provenance);
    parameters["width"] = document.hypothesis.width
        ? tagged(document.hypothesis.width->value.value(), "MeV", document.hypothesis.width->provenance)
        : Json(nullptr);
    parameters["electronCoupling"] = document.hypothesis.electronCoupling
        ? tagged(document.hypothesis.electronCoupling->value.value(), "dimensionless",
            document.hypothesis.electronCoupling->provenance)
        : Json(nullptr);
    parameters["protonCoupling"] = document.hypothesis.protonCoupling
        ? tagged(document.hypothesis.protonCoupling->value.value(), "dimensionless",
            document.hypothesis.protonCoupling->provenance)
        : Json(nullptr);
    parameters["neutronCoupling"] = document.hypothesis.neutronCoupling
        ? tagged(document.hypothesis.neutronCoupling->value.value(), "dimensionless",
            document.hypothesis.neutronCoupling->provenance)
        : Json(nullptr);
    parameters["branchingRatioToElectrons"] = document.hypothesis.branchingRatioToElectrons
        ? tagged(document.hypothesis.branchingRatioToElectrons->value, "ratio",
            document.hypothesis.branchingRatioToElectrons->provenance)
        : Json(nullptr);
    Json candidates = Json::array();
    for (const auto& candidate : document.experiments) candidates.push_back(candidateJson(candidate));
    Json report{
        {"reportVersion", "1.0"},
        {"modelTested", {{"name", "X17"}, {"status", "HYPOTHETICAL"},
            {"spinParity", spinParityName(document.hypothesis.spinParity)}}},
        {"parameters", std::move(parameters)},
        {"dataSources", document.datasetReferences},
        {"simulationMetadata", document.lastSimulation
            ? Json{{"status", document.lastSimulation->status},
                {"requestedEvents", document.lastSimulation->requestedEvents},
                {"completedEvents", document.lastSimulation->completedEvents},
                {"randomSeed", document.lastSimulation->randomSeed},
                {"resultPayloadAvailable", document.lastSimulation->resultPayloadAvailable},
                {"angularSampling", samplingName(document.lastSimulation->settings
                    .value_or(models::SimulationSettings{}).angularSampling)},
                {"detectorApplied", document.lastSimulation->settings &&
                    document.lastSimulation->settings->detector.has_value()},
                {"eventPayloadPersisted", false},
                {"provenance", "SIMULATION"}}
            : Json{{"status", "Not run"}}},
        {"fitQuality", "Not run"},
        {"uncertainties", "Not available"},
        {"systematics", "Not modeled"},
        {"significance", "Not calculated"},
        {"constraints", "No experimental constraints loaded"},
        {"warnings", {"No experimental measurement, fit, or detector-systematic result is included."}},
        {"reproducibility", {
            {"completedMonteCarloEvents", document.completedMonteCarloEvents},
            {"simulationStatus", document.lastSimulation
                ? document.lastSimulation->status : "Not run"}}},
        {"experiments", std::move(candidates)}};
    report["sessionAnalyses"] = Json::array();
    for (const auto& analysis : analyses) {
        report["sessionAnalyses"].push_back({{"name", analysis.name}, {"status", analysis.status},
            {"details", analysis.details}, {"provenance", analysis.provenance}});
    }
    if (!analyses.empty()) {
        report["warnings"] = {"Session analyses use their own recorded inputs, not necessarily the current workspace hypothesis. "
            "They are not a workspace-wide global fit or a discovery claim. Project files do not persist these analyses."};
    }
    return report.dump(2);
}

std::string ProjectFile::reportCsv(const ProjectDocument& document, std::span<const ReportSection> analyses) {
    std::string output{"section,field,value,unit,provenance\r\n"};
    auto addRow = [&output](std::string_view section, std::string_view field,
        std::string_view value, std::string_view unit, std::string_view provenance) {
        output += csvEscape(section) + "," + csvEscape(field) + "," + csvEscape(value) + "," +
            csvEscape(unit) + "," + csvEscape(provenance) + "\r\n";
    };
    addRow("Model tested", "X17 spin/parity", spinParityName(document.hypothesis.spinParity), "", "HYPOTHETICAL");
    addRow("Parameters", "Mass", std::format("{:.17g}", document.hypothesis.mass.value.value()), "MeV/c^2",
        core::label(document.hypothesis.mass.provenance));
    if (document.hypothesis.width) {
        addRow("Parameters", "Width", std::format("{:.17g}", document.hypothesis.width->value.value()), "MeV",
            core::label(document.hypothesis.width->provenance));
    }
    if (document.hypothesis.electronCoupling) {
        addRow("Parameters", "Electron coupling",
            std::format("{:.17g}", document.hypothesis.electronCoupling->value.value()), "dimensionless",
            core::label(document.hypothesis.electronCoupling->provenance));
    }
    if (document.hypothesis.protonCoupling) {
        addRow("Parameters", "Proton coupling",
            std::format("{:.17g}", document.hypothesis.protonCoupling->value.value()), "dimensionless",
            core::label(document.hypothesis.protonCoupling->provenance));
    }
    if (document.hypothesis.neutronCoupling) {
        addRow("Parameters", "Neutron coupling",
            std::format("{:.17g}", document.hypothesis.neutronCoupling->value.value()), "dimensionless",
            core::label(document.hypothesis.neutronCoupling->provenance));
    }
    if (document.hypothesis.branchingRatioToElectrons) {
        addRow("Parameters", "Electron branching ratio",
            std::format("{:.17g}", document.hypothesis.branchingRatioToElectrons->value), "ratio",
            core::label(document.hypothesis.branchingRatioToElectrons->provenance));
    }
    addRow("Fit quality", "Status", "Not run", "", "");
    addRow("Uncertainties", "Status", "Not available", "", "");
    addRow("Systematics", "Status", "Not modeled", "", "");
    addRow("Significance", "Status", "Not calculated", "", "");
    addRow("Constraints", "Status", "No experimental constraints loaded", "", "");
    for (const auto& analysis : analyses) {
        addRow(analysis.name, "Status", analysis.status, "", analysis.provenance);
        addRow(analysis.name, "Details", analysis.details, "", analysis.provenance);
    }
    addRow("Reproducibility", "Completed Monte Carlo events",
        std::to_string(document.completedMonteCarloEvents), "events", "SIMULATION");
    if (document.lastSimulation) {
        addRow("Reproducibility", "Last simulation status", document.lastSimulation->status, "", "SIMULATION");
        addRow("Reproducibility", "Random seed",
            std::to_string(document.lastSimulation->randomSeed), "", "SIMULATION");
    }
    for (const auto& reference : document.datasetReferences) {
        addRow("Data sources", "Dataset reference", reference, "", "USER INPUT");
    }
    for (std::size_t i = 0; i < document.experiments.size(); ++i) {
        const auto& candidate = document.experiments[i];
        addRow("Experiments", "Candidate", candidate.isotope + " " + candidate.transition, "",
            "USER INPUT; predicted yields");
        addRow("Experiments", "Beam energy", std::format("{:.17g}", candidate.beamEnergyMeV), "MeV",
            "USER INPUT");
        addRow("Experiments", "Detector resolution",
            std::format("{:.17g}", candidate.detectorResolutionMeV), "MeV", "USER INPUT");
        addRow("Experiments", "Angular acceptance",
            std::format("{:.17g}", candidate.angularAcceptance), "ratio", "USER INPUT");
        addRow("Experiments", "Incident event count", std::to_string(candidate.eventCount), "events",
            "USER INPUT");
        addRow("Experiments", "H0 predicted yield per event",
            std::format("{:.17g}", candidate.expectedH0YieldPerEvent), "yield/event", "USER INPUT");
        addRow("Experiments", "H1 predicted yield per event",
            std::format("{:.17g}", candidate.expectedH1YieldPerEvent), "yield/event", "USER INPUT");
        addRow("Experiments", "Prediction basis", candidate.predictionBasis, "", "USER INPUT");
    }
    return output;
}

std::expected<std::string, ProjectFileError> ProjectFile::simulationManifestJson(
    const ProjectDocument& document, const core::BuildInfo& buildInfo, std::string_view createdUtc) {
    if (!document.lastSimulation) {
        return std::unexpected(ProjectFileError::NoSimulationMetadata);
    }
    const auto& run = *document.lastSimulation;
    Json manifest = Json::object();
    manifest["formatVersion"] = "1.0";
    manifest["software"] = {
        {"name", "X17 Force Lab"},
        {"version", buildInfo.softwareVersion},
        {"compiler", buildInfo.compiler},
        {"cppStandard", buildInfo.cppStandard},
        {"gitCommit", nullptr}};
    manifest["createdUtc"] = createdUtc;
    manifest["randomSeed"] = run.randomSeed;
    manifest["modelVersion"] = "1.0";
    manifest["datasetVersion"] = nullptr;
    const models::SimulationSettings runSettings = run.settings.value_or(models::SimulationSettings{});
    manifest["physicsParameters"]["x17"] = {
        {"mass", tagged(run.parentMassMeV, "MeV/c^2", document.hypothesis.mass.provenance)},
        {"spinParity", spinParityName(run.spinParity.value_or(document.hypothesis.spinParity))}};
    manifest["physicsParameters"]["parentKinematics"] = {
        {"kineticEnergyMeV", runSettings.parentKineticEnergyMeV},
        {"direction", directionName(runSettings.parentDirection)},
        {"provenance", "USER INPUT"}};
    manifest["detectorParameters"] = detectorJson(runSettings.detector);
    manifest["simulation"] = {
        {"status", run.status},
        {"requestedEvents", run.requestedEvents},
        {"completedEvents", run.completedEvents},
        {"resultPayloadAvailableInCurrentSession", run.resultPayloadAvailable},
        {"eventPayloadPersisted", false},
        {"angularSampling", samplingName(runSettings.angularSampling)},
        {"polarization", polarizationName(runSettings.polarization)},
        {"provenance", "SIMULATION"}};
    const auto output = manifest.dump(2);
    if (output.size() > MaximumFileBytes) return std::unexpected(ProjectFileError::FileTooLarge);
    return output;
}

} // namespace x17::persistence

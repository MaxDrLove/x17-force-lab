#pragma once

#include "core/Version.h"
#include "models/SimulationSettings.h"
#include "models/Workspace.h"
#include "models/X17Hypothesis.h"
#include "optimization/ExperimentDesigner.h"

#include <cstddef>
#include <cstdint>
#include <expected>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace x17::persistence {

struct SimulationRunMetadata {
    std::string status;
    std::uint64_t randomSeed{};
    std::size_t requestedEvents{};
    std::size_t completedEvents{};
    double parentMassMeV{};
    bool resultPayloadAvailable{};
    /// Settings of that run; absent in files written before spin and detector support,
    /// whose runs always used the isotropic truth-level configuration.
    std::optional<models::SimulationSettings> settings;
    /// J^P assumed by that run; absent in older files (the hypothesis value is then reported).
    std::optional<models::SpinParity> spinParity;
};

struct ProjectDocument {
    models::X17Hypothesis hypothesis;
    models::SimulationSettings simulationSettings;
    models::ThemePreference theme;
    std::vector<optimization::ExperimentCandidate> experiments;
    std::vector<std::string> datasetReferences;
    std::uint64_t completedMonteCarloEvents{};
    std::optional<SimulationRunMetadata> lastSimulation;
};

struct ReportSection {
    std::string name;
    std::string status;
    std::string details;
    std::string provenance;
};

enum class ProjectFileError {
    EmptyInput,
    FileTooLarge,
    InvalidJson,
    UnsupportedFormatVersion,
    MissingField,
    InvalidField,
    TooManyRecords,
    NoSimulationMetadata,
    SimulationRunning,
};

[[nodiscard]] constexpr std::string_view describe(ProjectFileError error) noexcept {
    switch (error) {
    case ProjectFileError::EmptyInput: return "Project data is empty.";
    case ProjectFileError::FileTooLarge: return "Project data exceeds the 5 MiB size limit.";
    case ProjectFileError::InvalidJson: return "Project data is not valid JSON.";
    case ProjectFileError::UnsupportedFormatVersion: return "Unsupported project format version; version 1.x is required.";
    case ProjectFileError::MissingField: return "A required project field is missing.";
    case ProjectFileError::InvalidField: return "A project field has an invalid value or type.";
    case ProjectFileError::TooManyRecords: return "The project contains too many experiment or dataset records.";
    case ProjectFileError::NoSimulationMetadata: return "No simulation metadata is available to export.";
    case ProjectFileError::SimulationRunning: return "Stop the active simulation before opening a project.";
    }
    return "Unknown project-file error.";
}

class ProjectFile {
public:
    static constexpr std::size_t MaximumFileBytes = 5 * 1024 * 1024;
    static constexpr std::size_t MaximumDatasetReferences = 1000;

    [[nodiscard]] static std::expected<std::string, ProjectFileError> serialize(
        const ProjectDocument& document);
    [[nodiscard]] static std::expected<ProjectDocument, ProjectFileError> parse(
        std::string_view jsonText);
    [[nodiscard]] static std::string reportJson(const ProjectDocument& document, std::span<const ReportSection> analyses = {});
    [[nodiscard]] static std::string reportCsv(const ProjectDocument& document, std::span<const ReportSection> analyses = {});
    [[nodiscard]] static std::expected<std::string, ProjectFileError> simulationManifestJson(
        const ProjectDocument& document, const core::BuildInfo& buildInfo, std::string_view createdUtc);
};

} // namespace x17::persistence

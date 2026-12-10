#pragma once

#include "controllers/DashboardController.h"
#include "controllers/ExperimentDesignerController.h"
#include "controllers/FifthForceController.h"
#include "controllers/IpcController.h"
#include "controllers/NavigationController.h"
#include "controllers/NuclearAtlasController.h"
#include "controllers/ParameterSpaceController.h"
#include "controllers/SimulationController.h"
#include "controllers/StatisticalController.h"
#include "controllers/ValidationController.h"
#include "controllers/X17ParametersController.h"
#include "core/Logger.h"
#include "core/Version.h"
#include "models/Workspace.h"
#include "persistence/ProjectFile.h"

namespace x17::controllers {

class SettingsController {
public:
    explicit SettingsController(models::Workspace& workspace) noexcept : workspace_(workspace) {}

    [[nodiscard]] models::ThemePreference theme() const noexcept { return workspace_.settings.theme; }
    void setTheme(models::ThemePreference theme) noexcept { workspace_.settings.theme = theme; }

private:
    models::Workspace& workspace_;
};

/// Composition root of the MVC application layer. Owns the workspace model and the
/// controllers; created once by the view layer (App) and passed to windows and pages.
/// Not copyable or movable: controllers hold references into the owned workspace.
class ApplicationController {
public:
    ApplicationController() = default;
    ApplicationController(const ApplicationController&) = delete;
    ApplicationController& operator=(const ApplicationController&) = delete;
    ApplicationController(ApplicationController&&) = delete;
    ApplicationController& operator=(ApplicationController&&) = delete;
    ~ApplicationController() = default;

    [[nodiscard]] const models::Workspace& workspace() const noexcept { return workspace_; }
    [[nodiscard]] const NavigationController& navigation() const noexcept { return navigation_; }
    [[nodiscard]] const DashboardController& dashboard() const noexcept { return dashboard_; }
    [[nodiscard]] const IpcController& ipc() const noexcept { return ipc_; }
    [[nodiscard]] const StatisticalController& statistics() const noexcept { return statistics_; }
    [[nodiscard]] StatisticalController& statistics() noexcept { return statistics_; }
    [[nodiscard]] const ParameterSpaceController& parameterSpace() const noexcept { return parameterSpace_; }
    [[nodiscard]] NuclearAtlasController& nuclearAtlas() noexcept { return nuclearAtlas_; }
    [[nodiscard]] const NuclearAtlasController& nuclearAtlas() const noexcept { return nuclearAtlas_; }
    [[nodiscard]] const FifthForceController& fifthForce() const noexcept { return fifthForce_; }
    [[nodiscard]] const ExperimentDesignerController& experimentDesigner() const noexcept {
        return experimentDesigner_;
    }
    [[nodiscard]] ExperimentDesignerController& experimentDesigner() noexcept {
        return experimentDesigner_;
    }
    [[nodiscard]] SimulationController& simulation() noexcept { return simulation_; }
    [[nodiscard]] const SimulationController& simulation() const noexcept { return simulation_; }
    [[nodiscard]] ValidationController& validation() noexcept { return validation_; }
    [[nodiscard]] const ValidationController& validation() const noexcept { return validation_; }
    [[nodiscard]] X17ParametersController& x17Parameters() noexcept { return x17Parameters_; }
    [[nodiscard]] SettingsController& settings() noexcept { return settings_; }
    [[nodiscard]] const core::BuildInfo& buildInfo() const noexcept { return buildInfo_; }
    /// Session log shown in the Diagnostic Console (in memory only, last Logger::DefaultCapacity entries).
    [[nodiscard]] core::Logger& logger() noexcept { return logger_; }
    [[nodiscard]] const core::Logger& logger() const noexcept { return logger_; }
    [[nodiscard]] persistence::ProjectDocument projectDocument() const;
    [[nodiscard]] std::vector<persistence::ReportSection> sessionAnalyses() const;
    [[nodiscard]] std::string summaryText() const;
    [[nodiscard]] std::expected<std::string, visualization::ChartError> simulationFigureSvg() const;
    [[nodiscard]] std::expected<void, persistence::ProjectFileError> restoreProject(
        const persistence::ProjectDocument& document);

private:
    [[nodiscard]] std::expected<void, persistence::ProjectFileError> applyProjectDocument(
        const persistence::ProjectDocument& document);

    // Declared first so that it outlives every controller (and their worker threads) that logs into it.
    core::Logger logger_{};
    models::Workspace workspace_{};
    SimulationController simulation_{workspace_, &logger_};
    ValidationController validation_{workspace_, simulation_, &logger_};
    IpcController ipc_{};
    StatisticalController statistics_{};
    ParameterSpaceController parameterSpace_{};
    NuclearAtlasController nuclearAtlas_{};
    FifthForceController fifthForce_{};
    ExperimentDesignerController experimentDesigner_{};
    NavigationController navigation_{};
    DashboardController dashboard_{workspace_};
    X17ParametersController x17Parameters_{workspace_, &logger_};
    SettingsController settings_{workspace_};
    core::BuildInfo buildInfo_{core::buildInfo()};
    std::vector<std::string> projectDatasetReferences_;
    std::optional<persistence::SimulationRunMetadata> projectSimulationMetadata_;
    std::uint64_t projectRecordedMonteCarloEvents_{};
};

} // namespace x17::controllers

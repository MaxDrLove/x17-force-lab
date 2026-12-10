#include "controllers/ApplicationController.h"

#include <algorithm>
#include <format>
#include <ranges>
#include <string>
#include <variant>
#include <type_traits>

namespace x17::controllers {

namespace {

[[nodiscard]] std::string utf8Path(const std::filesystem::path& path) {
    const auto value = path.u8string();
    return {reinterpret_cast<const char*>(value.data()), value.size()};
}

[[nodiscard]] std::string_view statusName(SimulationRunStatus status) noexcept {
    switch (status) {
    case SimulationRunStatus::Idle: return "Idle";
    case SimulationRunStatus::Running: return "Running";
    case SimulationRunStatus::Completed: return "Completed";
    case SimulationRunStatus::Cancelled: return "Cancelled";
    case SimulationRunStatus::Failed: return "Failed";
    }
    return "Unknown";
}

} // namespace

std::vector<persistence::ReportSection> ApplicationController::sessionAnalyses() const {
    std::vector<persistence::ReportSection> sections;
    if (const auto& replication = statistics_.replication()) {
        const auto status = replication->result ? "Completed" : replication->error ? "Input rejected"
            : replication->protocolExported ? "Frozen / awaiting observations" : "Frozen / export required";
        sections.push_back({"Independent replication", status, replication->report +
            (replication->error ? "\nInput rejected: " + replication->error->message : ""),
            "USER INPUT frozen prediction; declared count provenance retained; no discovery claim"});
    }
    const auto joint = statistics_.globalFitSnapshot();
    if (joint.status != services::JobStatus::Idle) {
        const std::string status = joint.status == services::JobStatus::Running ? "Running"
            : joint.status == services::JobStatus::Cancelled ? "Cancelled"
            : joint.status == services::JobStatus::Failed ? "Failed" : "Completed";
        const std::string details = joint.result ? joint.result->report
            : joint.error ? statistics::describe(*joint.error)
            : joint.workerError ? services::describe(*joint.workerError) : "No complete joint-fit report yet.";
        sections.push_back({"Joint spectrum search", status, details,
            "STATISTICAL RESULT; declared input provenance and model assumptions retained per dataset"});
    }
    const auto research = statistics_.researchSnapshot();
    if (research.status != services::JobStatus::Idle) {
        std::string status = research.status == services::JobStatus::Running ? "Running"
            : research.status == services::JobStatus::Cancelled ? "Cancelled"
            : research.status == services::JobStatus::Failed ? "Failed"
            : research.result && research.result->research.converged ? "Completed" : "Depth limit";
        const std::string details = research.result ? research.result->report
            : research.error ? statistics::describe(*research.error)
            : research.workerError ? services::describe(*research.workerError) : "No complete research report yet.";
        sections.push_back({"Published-mass research", std::move(status), details,
                            "STATISTICAL RESULT from PUBLISHED PARAMETER; software tests use SIMULATION"});
    }
    const auto peak = statistics_.peakSearchSnapshot();
    if (peak.result) {
        std::visit([&](const auto& result) {
            using T = std::decay_t<decltype(result)>;
            auto chart = [&]() {
                if constexpr (std::is_same_v<T, statistics::LikelihoodScan>) {
                    return StatisticalController::likelihoodScanChart(result);
                } else if constexpr (std::is_same_v<T, statistics::TestStatisticDistribution>) {
                    return StatisticalController::testStatisticChart(result);
                } else {
                    return StatisticalController::lookElsewhereChart(result);
                }
            }();
            sections.push_back({"Peak-search calculation", "Completed",
                chart ? chart->title + "\n" + chart->description
                      : std::string{"Chart unavailable: "} + visualization::describe(chart.error()),
                "STATISTICAL RESULT; user-defined model; input counts may be USER INPUT or SIMULATION"});
        }, *peak.result);
    } else if (peak.status != services::JobStatus::Idle) {
        sections.push_back({"Peak-search calculation",
            peak.status == services::JobStatus::Running ? "Running" : peak.status == services::JobStatus::Cancelled ? "Cancelled" : "Failed",
            peak.error ? statistics::describe(*peak.error) : peak.workerError ? services::describe(*peak.workerError)
                : "No complete result yet.", "USER INPUT model"});
    }
    return sections;
}

std::string ApplicationController::summaryText() const {
    std::string text = std::format("X17 Force Lab {}\nCurrent workspace: {} mass {:.8g} MeV/c^2 ({}).\n"
        "Simulation output is not experimental evidence. X17 remains hypothetical.\n",
        buildInfo_.softwareVersion, models::displayName(workspace_.x17.spinParity), workspace_.x17.mass.value.value(),
        core::label(workspace_.x17.mass.provenance));
    const auto document = projectDocument();
    if (document.lastSimulation) {
        text += std::format("Last simulation: {}, {} / {} events, seed {}.\n",
            document.lastSimulation->status, document.lastSimulation->completedEvents,
            document.lastSimulation->requestedEvents, document.lastSimulation->randomSeed);
    } else {
        text += "Simulation: not run.\n";
    }
    const auto sections = sessionAnalyses();
    if (sections.empty()) text += "No session analysis has been run.\n";
    for (const auto& section : sections) {
        text += "\n" + section.name + ": " + section.status + " | " + section.provenance + "\n" + section.details + "\n";
    }
    return text;
}

std::expected<std::string, visualization::ChartError> ApplicationController::simulationFigureSvg() const {
    const auto snapshot = simulation_.snapshot();
    if (!snapshot.result || snapshot.result->events.empty()) {
        return std::unexpected(visualization::ChartError::EmptyData);
    }
    std::vector<double> masses;
    masses.reserve(snapshot.result->events.size());
    for (const auto& event : snapshot.result->events) masses.push_back(event.reconstructedMass.value());
    const auto [low, high] = std::ranges::minmax(masses);
    const double padding = std::max(0.01, (high - low) * 0.05);
    const auto chart = visualization::makeHistogram1D("Simulated invariant mass (truth level)",
        std::format("{} recorded events of {}; seed {}; {} run. SIMULATION, not experimental data.",
            masses.size(), snapshot.requestedEvents, snapshot.randomSeed, statusName(snapshot.status)),
        masses, 60, {"Invariant mass", "MeV/c^2", low - padding, high + padding}, "Events", "",
        core::Provenance::SimulatedData);
    if (!chart) return std::unexpected(chart.error());
    return visualization::exportSvg(*chart, visualization::ChartViewport{*chart}, 1200, 750);
}

persistence::ProjectDocument ApplicationController::projectDocument() const {
    persistence::ProjectDocument document{
        .hypothesis = workspace_.x17,
        .simulationSettings = workspace_.simulation,
        .theme = workspace_.settings.theme,
        .experiments = experimentDesigner_.candidates(),
        .datasetReferences = projectDatasetReferences_,
        .completedMonteCarloEvents = projectRecordedMonteCarloEvents_ +
            workspace_.completedMonteCarloEvents.load(std::memory_order_relaxed),
        .lastSimulation = projectSimulationMetadata_};
    if (nuclearAtlas_.sourcePath()) {
        const auto reference = utf8Path(*nuclearAtlas_.sourcePath());
        if (std::ranges::find(document.datasetReferences, reference) == document.datasetReferences.end()) {
            document.datasetReferences.push_back(reference);
        }
    }

    const auto snapshot = simulation_.snapshot();
    if (snapshot.status != SimulationRunStatus::Idle) {
        document.lastSimulation = persistence::SimulationRunMetadata{
            .status = std::string(statusName(snapshot.status)),
            .randomSeed = snapshot.randomSeed,
            .requestedEvents = snapshot.requestedEvents,
            .completedEvents = snapshot.completedEvents,
            .parentMassMeV = snapshot.parentMassMeV,
            .resultPayloadAvailable = snapshot.result != nullptr,
            .settings = snapshot.settings,
            .spinParity = snapshot.spinParity};
    }
    return document;
}

std::expected<void, persistence::ProjectFileError> ApplicationController::restoreProject(
    const persistence::ProjectDocument& document) {
    auto restored = applyProjectDocument(document);
    try {
        if (restored) {
            logger_.info("project", std::format(
                "Project configuration restored: m_X = {:.6g} MeV/c^2, {}, {} experiment candidates, {} dataset references "
                "(not loaded); simulation event payloads are not restored",
                document.hypothesis.mass.value.value(), models::displayName(document.hypothesis.spinParity),
                document.experiments.size(), document.datasetReferences.size()));
        } else {
            logger_.warning("project", std::format("Project not restored: {}", persistence::describe(restored.error())));
        }
    } catch (...) {
        // Formatting failed (out of memory); the entry is skipped.
    }
    return restored;
}

std::expected<void, persistence::ProjectFileError> ApplicationController::applyProjectDocument(
    const persistence::ProjectDocument& document) {
    if (!persistence::ProjectFile::serialize(document)) {
        return std::unexpected(persistence::ProjectFileError::InvalidField);
    }

    const auto& hypothesis = document.hypothesis;
    const X17ParameterInput input{
        .spinParity = hypothesis.spinParity,
        .massMeV = hypothesis.mass.value.value(),
        .widthMeV = hypothesis.width
            ? std::optional<double>{hypothesis.width->value.value()} : std::nullopt,
        .electronCoupling = hypothesis.electronCoupling
            ? std::optional<double>{hypothesis.electronCoupling->value.value()} : std::nullopt,
        .protonCoupling = hypothesis.protonCoupling
            ? std::optional<double>{hypothesis.protonCoupling->value.value()} : std::nullopt,
        .neutronCoupling = hypothesis.neutronCoupling
            ? std::optional<double>{hypothesis.neutronCoupling->value.value()} : std::nullopt,
        .branchingRatioToElectrons = hypothesis.branchingRatioToElectrons
            ? std::optional<double>{hypothesis.branchingRatioToElectrons->value} : std::nullopt};
    const auto messages = x17Parameters_.validate(input);
    if (std::ranges::any_of(messages, [](const core::ValidationMessage& message) {
        return message.severity == core::ValidationSeverity::Invalid;
    })) {
        return std::unexpected(persistence::ProjectFileError::InvalidField);
    }
    if (!simulation_.clear()) {
        return std::unexpected(persistence::ProjectFileError::SimulationRunning);
    }
    const auto experiments = experimentDesigner_.replaceCandidates(document.experiments);
    if (!experiments) {
        return std::unexpected(persistence::ProjectFileError::InvalidField);
    }

    workspace_.x17 = document.hypothesis;
    workspace_.simulation = document.simulationSettings;
    workspace_.settings.theme = document.theme;
    workspace_.fitStatus = models::FitStatus::NotRun;
    for (auto& [kind, status] : workspace_.hypothesisStatus) {
        static_cast<void>(kind);
        status = models::EvaluationStatus::NotEvaluated;
    }
    workspace_.completedMonteCarloEvents.store(0, std::memory_order_relaxed);
    nuclearAtlas_.clear();
    projectRecordedMonteCarloEvents_ = document.completedMonteCarloEvents;
    projectDatasetReferences_ = document.datasetReferences;
    projectSimulationMetadata_ = document.lastSimulation;
    if (projectSimulationMetadata_) {
        projectSimulationMetadata_->resultPayloadAvailable = false;
        if (projectSimulationMetadata_->status == "Running") {
            projectSimulationMetadata_->status = "Interrupted";
        }
    }
    return {};
}

} // namespace x17::controllers

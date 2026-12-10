#pragma once

#include "controllers/SimulationController.h"
#include "core/Logger.h"
#include "diagnostics/PhysicsConsistencyEngine.h"
#include "diagnostics/ValidationSuite.h"
#include "models/Workspace.h"
#include "services/BackgroundJob.h"

#include <cstddef>
#include <expected>
#include <string>
#include <vector>

namespace x17::controllers {

using ValidationSuiteSnapshot = services::JobSnapshot<
    std::vector<diagnostics::ValidationResult>, diagnostics::ValidationError>;

/// Display text of one validation result; numbers are formatted, not recomputed.
struct ValidationResultText {
    std::string status;      // PASS / WARNING / FAIL
    std::string name;
    std::string measurement; // "figure = value (PASS <= a, FAIL > b)"
    std::string details;
};

[[nodiscard]] ValidationResultText formatValidationResult(const diagnostics::ValidationResult& result);

/// Physics consistency of the configured hypothesis and of the last simulation, and the
/// scientific validation suite running on a cancellable worker.
class ValidationController {
public:
    /// `logger` (optional, not owned, must outlive the controller) receives suite start and every result.
    ValidationController(const models::Workspace& workspace, const SimulationController& simulation,
                         core::Logger* logger = nullptr) noexcept
        : workspace_(workspace), simulation_(simulation), logger_(logger) {}

    /// Checks the applied X17 hypothesis and, when present, the last simulation's events.
    [[nodiscard]] diagnostics::ConsistencyReport consistencyReport() const;

    /// Suite options derived from the applied hypothesis (mass and J^P), fixed seed 17.
    [[nodiscard]] diagnostics::ValidationSuiteOptions suiteOptions(std::size_t threadCount) const;
    [[nodiscard]] std::expected<void, services::JobError> startValidationSuite(std::size_t threadCount);
    void cancelValidationSuite() { suite_.cancel(); }
    [[nodiscard]] ValidationSuiteSnapshot validationSnapshot() const { return suite_.snapshot(); }

private:
    const models::Workspace& workspace_;
    const SimulationController& simulation_;
    core::Logger* logger_{};
    services::BackgroundJob<std::vector<diagnostics::ValidationResult>, diagnostics::ValidationError> suite_;
};

} // namespace x17::controllers

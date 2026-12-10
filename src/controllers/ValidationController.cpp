#include "controllers/ValidationController.h"

#include "models/SimulationSettings.h"
#include "utils/Format.h"

#include <algorithm>
#include <format>
#include <optional>

namespace x17::controllers {

namespace {

template <typename T>
std::optional<double> raw(const std::optional<models::TaggedValue<T>>& value) {
    if (!value) {
        return std::nullopt;
    }
    if constexpr (std::is_arithmetic_v<T>) {
        return value->value;
    } else {
        return value->value.value();
    }
}

std::string scientific(double value) { return std::format("{:.3e}", value); }

std::string tolerance(double value) {
    return value >= 0.01 ? utils::formatSignificant(value, 3) : scientific(value);
}

/// Records the outcome of a suite run; never throws, so logging cannot change the outcome.
void logSuiteOutcome(core::Logger* logger,
                     const std::expected<std::vector<diagnostics::ValidationResult>, diagnostics::ValidationError>& outcome) noexcept {
    if (logger == nullptr) {
        return;
    }
    try {
        if (!outcome) {
            const auto level = outcome.error() == diagnostics::ValidationError::Cancelled
                ? core::LogLevel::Warning : core::LogLevel::Error;
            logger->log(level, "validation", std::format("Validation suite did not complete: {}",
                                                         diagnostics::describe(outcome.error())));
            return;
        }
        for (const auto& result : *outcome) {
            const auto text = formatValidationResult(result);
            const auto level = result.status == diagnostics::ValidationStatus::Pass ? core::LogLevel::Info
                : result.status == diagnostics::ValidationStatus::Warning           ? core::LogLevel::Warning
                                                                                    : core::LogLevel::Error;
            logger->log(level, "validation", std::format("{} {}: {}", text.status, text.name, text.measurement));
        }
        const auto count = [&outcome](diagnostics::ValidationStatus status) {
            return std::ranges::count(*outcome, status, &diagnostics::ValidationResult::status);
        };
        logger->info("validation", std::format("Validation suite completed: {} PASS, {} WARNING, {} FAIL",
            count(diagnostics::ValidationStatus::Pass), count(diagnostics::ValidationStatus::Warning),
            count(diagnostics::ValidationStatus::Fail)));
    } catch (...) {
        // Formatting failed (out of memory); the entries are skipped.
    }
}

} // namespace

ValidationResultText formatValidationResult(const diagnostics::ValidationResult& result) {
    return {
        std::string{diagnostics::label(result.status)},
        std::string{diagnostics::name(result.kind)},
        std::format("{} = {} (PASS <= {}, FAIL > {})", result.figureOfMerit,
                    result.measured >= 0.01 ? utils::formatSignificant(result.measured, 4) : scientific(result.measured),
                    tolerance(result.passTolerance), tolerance(result.failTolerance)),
        result.details,
    };
}

diagnostics::ConsistencyReport ValidationController::consistencyReport() const {
    const auto& x = workspace_.x17;
    const auto snapshot = simulation_.snapshot();
    diagnostics::ConsistencyInput input;
    input.massMeV = x.mass.value.value();
    input.spinParity = models::toPhysics(x.spinParity);
    input.widthMeV = raw(x.width);
    input.electronCoupling = raw(x.electronCoupling);
    input.protonCoupling = raw(x.protonCoupling);
    input.neutronCoupling = raw(x.neutronCoupling);
    input.branchingRatioToElectrons = raw(x.branchingRatioToElectrons);
    input.simulation = snapshot.result.get();
    return diagnostics::PhysicsConsistencyEngine::check(input);
}

diagnostics::ValidationSuiteOptions ValidationController::suiteOptions(std::size_t threadCount) const {
    diagnostics::ValidationSuiteOptions options;
    options.parentMassMeV = workspace_.x17.mass.value.value();
    options.spinParity = models::toPhysics(workspace_.x17.spinParity);
    options.randomSeed = 17;
    options.threadCount = threadCount;
    return options;
}

std::expected<void, services::JobError> ValidationController::startValidationSuite(std::size_t threadCount) {
    const auto options = suiteOptions(threadCount);
    const auto hypothesis = models::displayName(workspace_.x17.spinParity);
    auto started = suite_.start([options, hypothesis, logger = logger_](std::stop_token stop, const auto& progress) {
        if (logger != nullptr) {
            try {
                logger->info("validation", std::format(
                    "Validation suite started: m_X = {:.6g} MeV/c^2, {}, seed {}, {} worker threads",
                    options.parentMassMeV, hypothesis, options.randomSeed, options.threadCount));
            } catch (...) {
                // Formatting failed (out of memory); the entry is skipped.
            }
        }
        auto outcome = diagnostics::ValidationSuite::run(
            options, stop, [&progress](std::size_t completed, std::size_t total) { progress(completed, total); });
        logSuiteOutcome(logger, outcome);
        return outcome;
    });
    if (!started && logger_ != nullptr) {
        try {
            logger_->warning("validation", std::format("Validation suite not started: {}",
                                                       services::describe(started.error())));
        } catch (...) {
            // Formatting failed (out of memory); the entry is skipped.
        }
    }
    return started;
}

} // namespace x17::controllers

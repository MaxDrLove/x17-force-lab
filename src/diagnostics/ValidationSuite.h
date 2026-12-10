#pragma once

// Scientific validation suite: reproducible numerical checks of the physics and Monte Carlo
// engines. Every validation states the figure of merit it measures, the tolerance for PASS and
// the limit beyond which it FAILs; values between the two are reported as WARNING.

#include "physics/DecayModel.h"

#include <cstddef>
#include <cstdint>
#include <expected>
#include <functional>
#include <stop_token>
#include <string>
#include <string_view>
#include <vector>

namespace x17::diagnostics {

enum class ValidationStatus {
    Pass,
    Warning,
    Fail,
};

[[nodiscard]] constexpr std::string_view label(ValidationStatus status) noexcept {
    switch (status) {
    case ValidationStatus::Pass: return "PASS";
    case ValidationStatus::Warning: return "WARNING";
    case ValidationStatus::Fail: return "FAIL";
    }
    return "UNKNOWN";
}

enum class ValidationKind {
    EnergyMomentumConservation,
    InvariantMassRecovery,
    LorentzInvariance,
    MonteCarloConvergence,
    KnownLimitTests,
};

inline constexpr std::size_t validationKindCount = 5;

[[nodiscard]] constexpr std::string_view name(ValidationKind kind) noexcept {
    switch (kind) {
    case ValidationKind::EnergyMomentumConservation: return "EnergyMomentumConservation";
    case ValidationKind::InvariantMassRecovery: return "InvariantMassRecovery";
    case ValidationKind::LorentzInvariance: return "LorentzInvariance";
    case ValidationKind::MonteCarloConvergence: return "MonteCarloConvergence";
    case ValidationKind::KnownLimitTests: return "KnownLimitTests";
    }
    return "Unknown";
}

struct ValidationResult {
    ValidationKind kind{ValidationKind::EnergyMomentumConservation};
    ValidationStatus status{ValidationStatus::Fail};
    std::string figureOfMerit;   // what "measured" is
    double measured{};
    double passTolerance{};      // measured <= passTolerance -> PASS
    double failTolerance{};      // measured > failTolerance (or non-finite) -> FAIL
    std::string details;         // inputs, seed and sample sizes
};

[[nodiscard]] ValidationStatus classify(double measured, double passTolerance, double failTolerance) noexcept;

struct ValidationSuiteOptions {
    /// Parent mass of the X -> e+e- samples (MeV/c^2); must be at or above 2 m_e.
    double parentMassMeV{16.9};
    physics::BosonSpinParity spinParity{physics::BosonSpinParity::Vector};
    std::uint64_t randomSeed{17};
    std::size_t threadCount{1};
};

enum class ValidationError {
    InvalidOptions,
    Cancelled,
    EngineFailure,
};

[[nodiscard]] constexpr std::string_view describe(ValidationError error) noexcept {
    switch (error) {
    case ValidationError::InvalidOptions:
        return "Validation needs a finite parent mass at or above 2 m_e and at least one worker thread.";
    case ValidationError::Cancelled: return "Validation was cancelled; no partial report is published.";
    case ValidationError::EngineFailure: return "A physics engine call failed during validation.";
    }
    return "Unknown validation error.";
}

class ValidationSuite {
public:
    using ProgressCallback = std::function<void(std::size_t completed, std::size_t total)>;

    /// Runs the five validations in ValidationKind order. Deterministic for fixed options.
    [[nodiscard]] static std::expected<std::vector<ValidationResult>, ValidationError> run(
        const ValidationSuiteOptions& options, std::stop_token stopToken = {},
        const ProgressCallback& progress = {});

    [[nodiscard]] static std::expected<ValidationResult, ValidationError> run(
        ValidationKind kind, const ValidationSuiteOptions& options, std::stop_token stopToken = {});
};

} // namespace x17::diagnostics

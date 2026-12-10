#pragma once

// Automatic consistency checks of a boson hypothesis and of a generated event sample.
// Each check reports Valid, Warning or Invalid with an explanation, or Not evaluated when
// the quantity it needs is not configured. No check fills in a missing value.

#include "physics/DecayModel.h"
#include "simulation/MonteCarloEngine.h"

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace x17::diagnostics {

enum class ConsistencyStatus {
    Valid,
    Warning,
    Invalid,
    NotEvaluated,
};

[[nodiscard]] constexpr std::string_view label(ConsistencyStatus status) noexcept {
    switch (status) {
    case ConsistencyStatus::Valid: return "Valid";
    case ConsistencyStatus::Warning: return "Warning";
    case ConsistencyStatus::Invalid: return "Invalid";
    case ConsistencyStatus::NotEvaluated: return "Not evaluated";
    }
    return "Unknown";
}

struct ConsistencyCheck {
    std::string name;
    ConsistencyStatus status{ConsistencyStatus::NotEvaluated};
    std::string explanation;
};

struct ConsistencyInput {
    double massMeV{};
    physics::BosonSpinParity spinParity{physics::BosonSpinParity::Vector};
    std::optional<double> widthMeV;
    std::optional<double> electronCoupling;
    std::optional<double> protonCoupling;
    std::optional<double> neutronCoupling;
    std::optional<double> branchingRatioToElectrons;
    /// Optional event sample; checks that need it are Not evaluated when it is null.
    const simulation::MonteCarloResult* simulation{nullptr};
};

struct ConsistencyReport {
    std::vector<ConsistencyCheck> checks;

    /// Worst evaluated status (Invalid > Warning > Valid); Not evaluated when nothing was evaluated.
    [[nodiscard]] ConsistencyStatus overall() const noexcept;
    [[nodiscard]] std::size_t count(ConsistencyStatus status) const noexcept;
};

class PhysicsConsistencyEngine {
public:
    /// Largest truth-level |sum(p_e) - p_X| / E_X (all components) accepted as Valid,
    /// and the limit beyond which the sample is Invalid.
    static constexpr double conservationValidTolerance = 1e-9;
    static constexpr double conservationInvalidTolerance = 1e-6;
    /// Relative |m_ee - m_X| / m_X limits for truth-level mass recovery.
    static constexpr double massRecoveryValidTolerance = 1e-9;
    static constexpr double massRecoveryInvalidTolerance = 1e-6;
    /// Relative tolerance when comparing Gamma_ee / Gamma with the configured branching ratio.
    static constexpr double branchingRatioTolerance = 1e-3;

    [[nodiscard]] static ConsistencyReport check(const ConsistencyInput& input);
};

} // namespace x17::diagnostics

#pragma once

#include "core/Logger.h"
#include "core/Validation.h"
#include "models/Workspace.h"

#include <optional>
#include <string>
#include <vector>

namespace x17::controllers {

/// Raw user input for the X17 hypothesis, as entered in the view (plain doubles; units documented per field).
struct X17ParameterInput {
    models::SpinParity spinParity{models::SpinParity::Vector};
    double massMeV{models::X17Hypothesis::defaultMass.value()};   // MeV/c^2
    std::optional<double> widthMeV;                                // MeV
    std::optional<double> electronCoupling;                        // dimensionless
    std::optional<double> protonCoupling;                          // dimensionless
    std::optional<double> neutronCoupling;                         // dimensionless
    std::optional<double> branchingRatioToElectrons;               // [0, 1]

    friend bool operator==(const X17ParameterInput&, const X17ParameterInput&) = default;
};

struct ApplyResult {
    bool applied{false};
    bool resultsInvalidated{false};
    std::vector<core::ValidationMessage> messages;
};

/// Preview of a derived quantity: either a computed value ("11.68 fm") or the reason none could be computed.
struct DerivedPreview {
    std::string text;
    bool computed{false};
};

/// Validates and applies hypothetical X17 parameters to the workspace.
class X17ParametersController {
public:
    /// `logger` (optional, not owned) records applied and rejected parameter sets.
    explicit X17ParametersController(models::Workspace& workspace, core::Logger* logger = nullptr) noexcept
        : workspace_(workspace), logger_(logger) {}

    [[nodiscard]] X17ParameterInput current() const;

    /// Pure validation, no side effect.
    [[nodiscard]] std::vector<core::ValidationMessage> validate(const X17ParameterInput& input) const;

    /// Applies the input when it contains no Invalid message. A change of any parameter
    /// resets fit and hypothesis evaluation states, because earlier results no longer apply.
    ApplyResult apply(const X17ParameterInput& input);

    /// Restores the specification defaults (16.9 MeV/c^2 hypothetical mass, vector, nothing else configured).
    ApplyResult resetToDefaults();

    /// Preview of lambda = hbar c / m for a candidate mass (e.g. "11.68 fm"); not computed for an invalid mass.
    [[nodiscard]] DerivedPreview rangePreview(double massMeV) const;

private:
    void invalidateResults();
    void logApply(const X17ParameterInput& input, const ApplyResult& result, bool changed) const noexcept;
    models::Workspace& workspace_;
    core::Logger* logger_{};
};

} // namespace x17::controllers

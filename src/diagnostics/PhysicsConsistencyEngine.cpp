#include "diagnostics/PhysicsConsistencyEngine.h"

#include "physics/Constants.h"
#include "physics/InteractionRange.h"
#include "utils/Format.h"

#include <algorithm>
#include <cmath>
#include <format>
#include <limits>
#include <numbers>

namespace x17::diagnostics {

namespace {

using physics::FourVector;

std::string mev(double value) { return utils::formatSignificant(value, 6) + " MeV"; }

std::string scientific(double value) { return std::format("{:.3e}", value); }

ConsistencyCheck makeCheck(std::string name, ConsistencyStatus status, std::string explanation) {
    return {std::move(name), status, std::move(explanation)};
}

ConsistencyCheck massCheck(const ConsistencyInput& input) {
    if (!std::isfinite(input.massMeV)) {
        return makeCheck("Mass > 0", ConsistencyStatus::Invalid, "The mass is not a finite number.");
    }
    if (input.massMeV <= 0.0) {
        return makeCheck("Mass > 0", ConsistencyStatus::Invalid,
                         std::format("m = {} is not strictly positive.", mev(input.massMeV)));
    }
    return makeCheck("Mass > 0", ConsistencyStatus::Valid,
                     std::format("m = {}/c^2 is strictly positive.", mev(input.massMeV)));
}

ConsistencyCheck widthCheck(const ConsistencyInput& input) {
    constexpr std::string_view name{"Width >= 0"};
    if (!input.widthMeV) {
        return makeCheck(std::string{name}, ConsistencyStatus::NotEvaluated, "The total width is not configured.");
    }
    const double width = *input.widthMeV;
    if (!std::isfinite(width) || width < 0.0) {
        return makeCheck(std::string{name}, ConsistencyStatus::Invalid,
                         std::format("Gamma = {} must be finite and non-negative.", mev(width)));
    }
    if (std::isfinite(input.massMeV) && input.massMeV > 0.0 && width > input.massMeV) {
        return makeCheck(std::string{name}, ConsistencyStatus::Warning,
                         std::format("Gamma = {} exceeds m = {}: the state is not a narrow resonance and "
                                     "the fixed-mass two-body kinematics used by the simulator do not apply.",
                                     mev(width), mev(input.massMeV)));
    }
    return makeCheck(std::string{name}, ConsistencyStatus::Valid,
                     std::format("Gamma = {} is non-negative.", mev(width)));
}

ConsistencyCheck branchingRatioCheck(const ConsistencyInput& input) {
    constexpr std::string_view name{"Branching ratio in [0, 1]"};
    if (!input.branchingRatioToElectrons) {
        return makeCheck(std::string{name}, ConsistencyStatus::NotEvaluated,
                         "BR(X17 -> e+e-) is not configured.");
    }
    const double br = *input.branchingRatioToElectrons;
    if (!std::isfinite(br) || br < 0.0 || br > 1.0) {
        return makeCheck(std::string{name}, ConsistencyStatus::Invalid,
                         std::format("BR = {} is not a probability.", utils::formatSignificant(br, 6)));
    }
    return makeCheck(std::string{name}, ConsistencyStatus::Valid,
                     std::format("BR = {} lies in [0, 1].", utils::formatSignificant(br, 6)));
}

ConsistencyCheck thresholdCheck(const ConsistencyInput& input) {
    constexpr std::string_view name{"e+e- energy threshold"};
    const double threshold = physics::constants::electronPairThreshold.value();
    if (!std::isfinite(input.massMeV) || input.massMeV <= 0.0) {
        return makeCheck(std::string{name}, ConsistencyStatus::NotEvaluated, "Requires a valid mass.");
    }
    if (input.massMeV < threshold) {
        return makeCheck(std::string{name}, ConsistencyStatus::Invalid,
                         std::format("m = {} is below 2 m_e = {}: X17 -> e+e- is kinematically forbidden.",
                                     mev(input.massMeV), mev(threshold)));
    }
    if (input.massMeV == threshold) {
        return makeCheck(std::string{name}, ConsistencyStatus::Warning,
                         std::format("m = 2 m_e = {}: the leptons are produced at rest and the e+e- phase space "
                                     "vanishes.", mev(threshold)));
    }
    return makeCheck(std::string{name}, ConsistencyStatus::Valid,
                     std::format("m = {} is above 2 m_e = {}.", mev(input.massMeV), mev(threshold)));
}

ConsistencyCheck couplingCheck(const ConsistencyInput& input) {
    constexpr std::string_view name{"Coupling ranges"};
    struct Named {
        std::string_view label;
        const std::optional<double>& value;
    };
    const Named couplings[] = {
        {"g_e", input.electronCoupling}, {"g_p", input.protonCoupling}, {"g_n", input.neutronCoupling}};
    std::string configured;
    std::string large;
    for (const auto& coupling : couplings) {
        if (!coupling.value) {
            continue;
        }
        const double g = *coupling.value;
        if (!std::isfinite(g)) {
            return makeCheck(std::string{name}, ConsistencyStatus::Invalid,
                             std::format("{} is not a finite number.", coupling.label));
        }
        configured += std::format("{}{} = {}", configured.empty() ? "" : ", ", coupling.label,
                                  utils::formatSignificant(g, 6));
        if (g * g / (4.0 * std::numbers::pi) > 1.0) {
            large += std::format("{}{}", large.empty() ? "" : ", ", coupling.label);
        }
    }
    if (configured.empty()) {
        return makeCheck(std::string{name}, ConsistencyStatus::NotEvaluated, "No coupling is configured.");
    }
    if (!large.empty()) {
        return makeCheck(std::string{name}, ConsistencyStatus::Warning,
                         std::format("{}: g^2/(4 pi) > 1 for {}; tree-level (perturbative) formulas such as "
                                     "the partial width are not reliable there.",
                                     configured, large));
    }
    return makeCheck(std::string{name}, ConsistencyStatus::Valid,
                     std::format("{}: finite, with g^2/(4 pi) <= 1.", configured));
}

ConsistencyCheck widthConsistencyCheck(const ConsistencyInput& input) {
    constexpr std::string_view name{"Partial width vs total width"};
    if (!input.electronCoupling || !input.widthMeV) {
        return makeCheck(std::string{name}, ConsistencyStatus::NotEvaluated,
                         "Requires both g_e and the total width Gamma.");
    }
    const auto partial = physics::electronPairWidth(input.spinParity, core::Mass{input.massMeV},
                                                    core::Coupling{*input.electronCoupling});
    if (!partial) {
        return makeCheck(std::string{name}, ConsistencyStatus::NotEvaluated,
                         std::format("Gamma_ee cannot be computed: {}", physics::describe(partial.error())));
    }
    const double gammaEe = partial->value();
    const double gamma = *input.widthMeV;
    if (!std::isfinite(gamma) || gamma < 0.0) {
        return makeCheck(std::string{name}, ConsistencyStatus::NotEvaluated, "Requires a valid total width.");
    }
    if (gammaEe > gamma * (1.0 + 1e-12)) {
        return makeCheck(std::string{name}, ConsistencyStatus::Invalid,
                         std::format("Tree-level Gamma_ee(g_e) = {} MeV exceeds the total width Gamma = {} MeV.",
                                     scientific(gammaEe), scientific(gamma)));
    }
    if (input.branchingRatioToElectrons && gamma > 0.0) {
        const double br = *input.branchingRatioToElectrons;
        const double implied = gammaEe / gamma;
        if (std::isfinite(br) && std::abs(implied - br) >
                PhysicsConsistencyEngine::branchingRatioTolerance * std::max(br, implied)) {
            return makeCheck(std::string{name}, ConsistencyStatus::Warning,
                             std::format("Gamma_ee / Gamma = {} differs from the configured BR = {} by more than "
                                         "the relative tolerance {}.",
                                         utils::formatSignificant(implied, 6), utils::formatSignificant(br, 6),
                                         utils::formatSignificant(PhysicsConsistencyEngine::branchingRatioTolerance, 3)));
        }
    }
    return makeCheck(std::string{name}, ConsistencyStatus::Valid,
                     std::format("Tree-level Gamma_ee(g_e) = {} MeV <= Gamma = {} MeV.", scientific(gammaEe),
                                 scientific(gamma)));
}

ConsistencyStatus graded(double measured, double validTolerance, double invalidTolerance) {
    if (!std::isfinite(measured) || measured > invalidTolerance) {
        return ConsistencyStatus::Invalid;
    }
    return measured <= validTolerance ? ConsistencyStatus::Valid : ConsistencyStatus::Warning;
}

ConsistencyCheck conservationCheck(const simulation::MonteCarloResult* result) {
    constexpr std::string_view name{"Four-momentum conservation"};
    if (result == nullptr || result->events.empty()) {
        return makeCheck(std::string{name}, ConsistencyStatus::NotEvaluated, "No simulated events are available.");
    }
    double worst = 0.0;
    for (const auto& event : result->events) {
        const FourVector difference = event.electron + event.positron - event.parent;
        const double scale = event.parent.energy().value();
        const double deviation = std::max({std::abs(difference.energy().value()),
                                           std::abs(difference.px().value()), std::abs(difference.py().value()),
                                           std::abs(difference.pz().value())}) / scale;
        worst = std::isfinite(deviation) ? std::max(worst, deviation) : deviation;
        if (!std::isfinite(worst)) {
            break;
        }
    }
    const auto status = graded(worst, PhysicsConsistencyEngine::conservationValidTolerance,
                               PhysicsConsistencyEngine::conservationInvalidTolerance);
    return makeCheck(std::string{name}, status,
                     std::format("Truth level, {} events: max |p_e- + p_e+ - p_X| / E_X = {} (valid <= {}, "
                                 "invalid > {}). Detector-level momenta are smeared by design and not checked.",
                                 result->events.size(), scientific(worst),
                                 scientific(PhysicsConsistencyEngine::conservationValidTolerance),
                                 scientific(PhysicsConsistencyEngine::conservationInvalidTolerance)));
}

ConsistencyCheck massRecoveryCheck(const simulation::MonteCarloResult* result) {
    constexpr std::string_view name{"Invariant-mass recovery"};
    if (result == nullptr || result->events.empty()) {
        return makeCheck(std::string{name}, ConsistencyStatus::NotEvaluated, "No simulated events are available.");
    }
    double worst = 0.0;
    double parentMass = 0.0;
    for (const auto& event : result->events) {
        const auto mass = event.parent.invariantMass();
        if (!mass || mass->value() <= 0.0) {
            worst = std::numeric_limits<double>::infinity();
            break;
        }
        parentMass = mass->value();
        const double deviation = std::abs(event.reconstructedMass.value() - parentMass) / parentMass;
        worst = std::isfinite(deviation) ? std::max(worst, deviation) : deviation;
        if (!std::isfinite(worst)) {
            break;
        }
    }
    const auto status = graded(worst, PhysicsConsistencyEngine::massRecoveryValidTolerance,
                               PhysicsConsistencyEngine::massRecoveryInvalidTolerance);
    return makeCheck(std::string{name}, status,
                     std::format("Truth level, {} events, m_X = {}: max |m_ee - m_X| / m_X = {} (valid <= {}, "
                                 "invalid > {}).",
                                 result->events.size(), mev(parentMass), scientific(worst),
                                 scientific(PhysicsConsistencyEngine::massRecoveryValidTolerance),
                                 scientific(PhysicsConsistencyEngine::massRecoveryInvalidTolerance)));
}

ConsistencyCheck finiteOutputCheck(const ConsistencyInput& input) {
    constexpr std::string_view name{"Finite numerical output"};
    std::vector<std::string> evaluated;
    if (std::isfinite(input.massMeV) && input.massMeV > 0.0) {
        const auto range = physics::interactionRange(core::Mass{input.massMeV});
        if (!range || !std::isfinite(range->value())) {
            return makeCheck(std::string{name}, ConsistencyStatus::Invalid, "The interaction range is not finite.");
        }
        evaluated.emplace_back("interaction range");
    }
    if (input.electronCoupling && std::isfinite(input.massMeV) &&
        input.massMeV >= physics::constants::electronPairThreshold.value()) {
        const auto width = physics::electronPairWidth(input.spinParity, core::Mass{input.massMeV},
                                                      core::Coupling{*input.electronCoupling});
        if (width && !std::isfinite(width->value())) {
            return makeCheck(std::string{name}, ConsistencyStatus::Invalid, "Gamma_ee is not finite.");
        }
        if (width) {
            evaluated.emplace_back("Gamma_ee");
        }
    }
    if (input.widthMeV && *input.widthMeV > 0.0 && std::isfinite(*input.widthMeV)) {
        const auto length = physics::properDecayLength(core::Energy{*input.widthMeV});
        if (!length || !std::isfinite(length->value())) {
            return makeCheck(std::string{name}, ConsistencyStatus::Invalid, "The proper decay length is not finite.");
        }
        evaluated.emplace_back("c tau");
    }
    if (input.simulation != nullptr && !input.simulation->events.empty()) {
        std::size_t index = 0;
        for (const auto& event : input.simulation->events) {
            const bool finite = event.electron.isFinite() && event.positron.isFinite() && event.parent.isFinite() &&
                                std::isfinite(event.reconstructedMass.value()) &&
                                std::isfinite(event.restFrameCosTheta) &&
                                (!event.isReconstructed() ||
                                 (event.detectedElectron.isFinite() && event.detectedPositron.isFinite()));
            if (!finite) {
                return makeCheck(std::string{name}, ConsistencyStatus::Invalid,
                                 std::format("Simulated event {} contains a non-finite value.", index));
            }
            ++index;
        }
        evaluated.emplace_back(std::format("{} simulated events", input.simulation->events.size()));
    }
    if (evaluated.empty()) {
        return makeCheck(std::string{name}, ConsistencyStatus::NotEvaluated, "No derived output is available.");
    }
    std::string list;
    for (const auto& item : evaluated) {
        list += (list.empty() ? "" : ", ") + item;
    }
    return makeCheck(std::string{name}, ConsistencyStatus::Valid, std::format("All finite: {}.", list));
}

} // namespace

ConsistencyStatus ConsistencyReport::overall() const noexcept {
    bool evaluated = false;
    bool warning = false;
    for (const auto& check : checks) {
        if (check.status == ConsistencyStatus::Invalid) {
            return ConsistencyStatus::Invalid;
        }
        if (check.status != ConsistencyStatus::NotEvaluated) {
            evaluated = true;
        }
        warning = warning || check.status == ConsistencyStatus::Warning;
    }
    if (!evaluated) {
        return ConsistencyStatus::NotEvaluated;
    }
    return warning ? ConsistencyStatus::Warning : ConsistencyStatus::Valid;
}

std::size_t ConsistencyReport::count(ConsistencyStatus status) const noexcept {
    return static_cast<std::size_t>(std::ranges::count(checks, status, &ConsistencyCheck::status));
}

ConsistencyReport PhysicsConsistencyEngine::check(const ConsistencyInput& input) {
    ConsistencyReport report;
    report.checks.push_back(massCheck(input));
    report.checks.push_back(widthCheck(input));
    report.checks.push_back(branchingRatioCheck(input));
    report.checks.push_back(thresholdCheck(input));
    report.checks.push_back(couplingCheck(input));
    report.checks.push_back(widthConsistencyCheck(input));
    report.checks.push_back(conservationCheck(input.simulation));
    report.checks.push_back(massRecoveryCheck(input.simulation));
    report.checks.push_back(finiteOutputCheck(input));
    return report;
}

} // namespace x17::diagnostics

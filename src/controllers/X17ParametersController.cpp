#include "controllers/X17ParametersController.h"

#include "physics/Constants.h"
#include "physics/InteractionRange.h"
#include "utils/Format.h"

#include <algorithm>
#include <cmath>
#include <format>
#include <numbers>
#include <type_traits>

namespace x17::controllers {

namespace {

using core::ValidationMessage;
using core::ValidationSeverity;

template <typename T>
std::optional<models::TaggedValue<T>> tagged(const std::optional<double>& v) {
    if (!v) {
        return std::nullopt;
    }
    return models::TaggedValue<T>{T{*v}, core::Provenance::HypotheticalParameter};
}

template <typename T>
std::optional<double> raw(const std::optional<models::TaggedValue<T>>& v) {
    if (!v) {
        return std::nullopt;
    }
    if constexpr (std::is_same_v<T, double>) {
        return v->value;
    } else {
        return v->value.value();
    }
}

void checkCoupling(std::vector<ValidationMessage>& out, std::string_view field, const std::optional<double>& g) {
    if (!g) {
        return;
    }
    if (!std::isfinite(*g)) {
        out.push_back({ValidationSeverity::Invalid, std::string{field}, "Coupling must be a finite number."});
        return;
    }
    const double alpha = (*g) * (*g) / (4.0 * std::numbers::pi);
    if (alpha > 1.0) {
        out.push_back({ValidationSeverity::Warning, std::string{field},
                       std::format("g\u00B2/4\u03C0 = {} > 1: non-perturbative regime; perturbative formulas are not reliable.",
                                   utils::formatSignificant(alpha, 3))});
    }
}

std::string optionalValue(const std::optional<double>& value, std::string_view unit) {
    if (!value) {
        return "not set";
    }
    return unit.empty() ? std::format("{:.6g}", *value) : std::format("{:.6g} {}", *value, unit);
}

} // namespace

void X17ParametersController::logApply(const X17ParameterInput& in, const ApplyResult& result, bool changed) const noexcept {
    if (logger_ == nullptr) {
        return;
    }
    try {
        if (!result.applied) {
            std::string reasons;
            for (const auto& message : result.messages) {
                if (message.severity == ValidationSeverity::Invalid) {
                    reasons += std::format("{}{}: {}", reasons.empty() ? "" : "; ", message.field, message.explanation);
                }
            }
            logger_->warning("parameters", std::format("Parameters rejected: {}", reasons));
            return;
        }
        if (changed) {
            logger_->info("parameters", std::format(
                "Hypothetical parameters applied: {} ({}), m_X = {:.6g} MeV/c^2, width {}, g_e {}, g_p {}, g_n {}, BR(e+e-) {}",
                models::displayName(in.spinParity), models::jpNotation(in.spinParity), in.massMeV,
                optionalValue(in.widthMeV, "MeV"), optionalValue(in.electronCoupling, ""),
                optionalValue(in.protonCoupling, ""), optionalValue(in.neutronCoupling, ""),
                optionalValue(in.branchingRatioToElectrons, "")));
        } else {
            logger_->debug("parameters", "Parameters re-applied without change");
        }
        for (const auto& message : result.messages) {
            if (message.severity == ValidationSeverity::Warning) {
                logger_->warning("parameters", std::format("{}: {}", message.field, message.explanation));
            }
        }
        if (result.resultsInvalidated) {
            logger_->info("parameters", "Earlier fit and hypothesis evaluations were reset because the parameters changed");
        }
    } catch (...) {
        // Formatting failed (out of memory); the entry is skipped.
    }
}

X17ParameterInput X17ParametersController::current() const {
    const auto& x = workspace_.x17;
    X17ParameterInput in;
    in.spinParity = x.spinParity;
    in.massMeV = x.mass.value.value();
    in.widthMeV = raw(x.width);
    in.electronCoupling = raw(x.electronCoupling);
    in.protonCoupling = raw(x.protonCoupling);
    in.neutronCoupling = raw(x.neutronCoupling);
    in.branchingRatioToElectrons = raw(x.branchingRatioToElectrons);
    return in;
}

std::vector<core::ValidationMessage> X17ParametersController::validate(const X17ParameterInput& in) const {
    std::vector<ValidationMessage> out;

    if (!std::isfinite(in.massMeV)) {
        out.push_back({ValidationSeverity::Invalid, "mass", "Mass must be a finite number."});
    } else if (in.massMeV <= 0.0) {
        out.push_back({ValidationSeverity::Invalid, "mass", "Mass must be strictly positive."});
    } else if (in.massMeV <= physics::constants::electronPairThreshold.value()) {
        out.push_back({ValidationSeverity::Warning, "mass",
                       std::format("Mass is not above the e\u207Ae\u207B threshold 2m\u2091 = {} MeV/c\u00B2: X \u2192 e\u207Ae\u207B is kinematically forbidden.",
                                   utils::formatSignificant(physics::constants::electronPairThreshold.value(), 6))});
    }

    if (in.widthMeV) {
        if (!std::isfinite(*in.widthMeV)) {
            out.push_back({ValidationSeverity::Invalid, "width", "Width must be a finite number."});
        } else if (*in.widthMeV < 0.0) {
            out.push_back({ValidationSeverity::Invalid, "width", "Width must not be negative."});
        } else if (std::isfinite(in.massMeV) && in.massMeV > 0.0 && *in.widthMeV > in.massMeV) {
            out.push_back({ValidationSeverity::Warning, "width", "Width exceeds the mass: a narrow-resonance description is not meaningful."});
        }
    }

    checkCoupling(out, "electronCoupling", in.electronCoupling);
    checkCoupling(out, "protonCoupling", in.protonCoupling);
    checkCoupling(out, "neutronCoupling", in.neutronCoupling);

    if (in.branchingRatioToElectrons) {
        const double br = *in.branchingRatioToElectrons;
        if (!std::isfinite(br) || br < 0.0 || br > 1.0) {
            out.push_back({ValidationSeverity::Invalid, "branchingRatio", "Branching ratio must lie in [0, 1]."});
        }
    }
    return out;
}

ApplyResult X17ParametersController::apply(const X17ParameterInput& in) {
    ApplyResult result;
    result.messages = validate(in);
    if (core::overallSeverity(result.messages) == ValidationSeverity::Invalid) {
        logApply(in, result, false);
        return result;
    }

    const bool changed = !(in == current());
    auto& x = workspace_.x17;
    x.spinParity = in.spinParity;
    x.mass = {core::Mass{in.massMeV}, core::Provenance::HypotheticalParameter};
    x.width = tagged<core::Energy>(in.widthMeV);
    x.electronCoupling = tagged<core::Coupling>(in.electronCoupling);
    x.protonCoupling = tagged<core::Coupling>(in.protonCoupling);
    x.neutronCoupling = tagged<core::Coupling>(in.neutronCoupling);
    x.branchingRatioToElectrons = tagged<double>(in.branchingRatioToElectrons);
    result.applied = true;

    if (changed) {
        const bool hadResults = workspace_.fitStatus != models::FitStatus::NotRun ||
            std::ranges::any_of(workspace_.hypothesisStatus, [](const auto& kv) { return kv.second != models::EvaluationStatus::NotEvaluated; });
        invalidateResults();
        result.resultsInvalidated = hadResults;
    }
    logApply(in, result, changed);
    return result;
}

ApplyResult X17ParametersController::resetToDefaults() {
    return apply(X17ParameterInput{});
}

DerivedPreview X17ParametersController::rangePreview(double massMeV) const {
    const auto range = physics::interactionRange(core::Mass{massMeV});
    if (!range) {
        return {std::string{physics::describe(range.error())}, false};
    }
    return {std::format("{} fm", utils::formatSignificant(range->value(), 4)), true};
}

void X17ParametersController::invalidateResults() {
    workspace_.fitStatus = models::FitStatus::NotRun;
    for (auto& [kind, status] : workspace_.hypothesisStatus) {
        status = models::EvaluationStatus::NotEvaluated;
    }
}

} // namespace x17::controllers

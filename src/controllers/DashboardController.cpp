#include "controllers/DashboardController.h"

#include "physics/InteractionRange.h"
#include "utils/Format.h"

#include <format>

namespace x17::controllers {

namespace {

constexpr std::string_view kNotConfigured = "Not configured";

DisplayValue couplingValue(const std::optional<models::TaggedValue<core::Coupling>>& coupling) {
    if (!coupling) {
        return {std::string{kNotConfigured}, "", "Set this coupling in X17 Explorer."};
    }
    return {utils::formatSignificant(coupling->value.value(), 4), std::string{core::label(coupling->provenance)}, "Dimensionless"};
}

} // namespace

DashboardSnapshot DashboardController::snapshot() const {
    const auto& x17 = workspace_.x17;
    DashboardSnapshot s;

    s.x17Mass = {
        std::format("{} MeV/c\u00B2", utils::formatSignificant(x17.mass.value.value(), 6)),
        std::string{core::label(x17.mass.provenance)},
        "Hypothetical value \u2014 X17 is not an established particle.",
    };

    if (auto range = physics::interactionRange(x17.mass.value)) {
        s.interactionRange = {
            std::format("{} fm", utils::formatSignificant(range->value(), 4)),
            std::string{core::label(core::Provenance::Computed)},
            "\u03BB = \u0127c / (m c\u00B2), from the hypothetical mass.",
        };
    } else {
        s.interactionRange = {"Unavailable", std::string{core::label(core::Provenance::Computed)}, std::string{physics::describe(range.error())}};
    }

    s.electronCoupling = couplingValue(x17.electronCoupling);
    s.neutronCoupling = couplingValue(x17.neutronCoupling);
    s.protonCoupling = couplingValue(x17.protonCoupling);

    const std::uint64_t completedEvents = workspace_.completedMonteCarloEvents.load(std::memory_order_relaxed);
    if (completedEvents == 0) {
        s.monteCarloEvents = {"0", std::string{core::label(core::Provenance::SimulatedData)}, "No simulation has been run in this session."};
    } else {
        s.monteCarloEvents = {std::format("{}", completedEvents), std::string{core::label(core::Provenance::SimulatedData)}, "Events from completed simulations."};
    }

    s.fitStatus = {
        std::string{models::displayName(workspace_.fitStatus)},
        std::string{core::label(core::Provenance::StatisticalResult)},
        workspace_.fitStatus == models::FitStatus::NotRun ? "No fit has been executed." : "",
    };

    s.spinParity = std::format("{} (J^P = {})", models::displayName(x17.spinParity), models::jpNotation(x17.spinParity));

    for (const auto kind : models::allHypothesisKinds) {
        const auto it = workspace_.hypothesisStatus.find(kind);
        const auto status = it == workspace_.hypothesisStatus.end() ? models::EvaluationStatus::NotEvaluated : it->second;
        s.hypotheses.push_back({
            std::string{models::displayName(kind)},
            std::string{models::displayName(status)},
            status != models::EvaluationStatus::NotEvaluated,
        });
    }
    return s;
}

} // namespace x17::controllers

#include "statistics/EvidenceResearch.h"

#include "physics/Constants.h"
#include "physics/InteractionRange.h"

#include <algorithm>
#include <cmath>
#include <format>
#include <map>

namespace x17::statistics {
namespace {

std::expected<DecayScales, ResearchError> decayScales(double lifetimePs) {
    const double lengthMm = physics::constants::speedOfLight_mm_per_ps * lifetimePs;
    if (!std::isfinite(lengthMm) || lengthMm <= 0.0) return std::unexpected(ResearchError::InvalidLifetime);
    constexpr double hbarC_eV_mm = physics::constants::hbarC_MeV_fm * 1e-6;
    const double widthEV = hbarC_eV_mm / lengthMm;
    if (!std::isfinite(widthEV)) return std::unexpected(ResearchError::NumericalFailure);
    return DecayScales{widthEV, lengthMm};
}

std::expected<LifetimeConversion, ResearchError> interpretLifetime(
    const std::string& recordId, const data::PublishedValue& value) {
    if (value.unit != "ps") return std::unexpected(ResearchError::InvalidLifetime);
    const auto central = decayScales(value.value);
    if (!central) return std::unexpected(central.error());
    LifetimeConversion conversion{recordId, value.value, *central, std::nullopt, {}};
    if (value.uncertainty) {
        if (*value.uncertainty < 0.0) return std::unexpected(ResearchError::InvalidLifetime);
        const auto shorter = decayScales(value.value - *value.uncertainty);
        const auto longer = decayScales(value.value + *value.uncertainty);
        if (!shorter) return std::unexpected(shorter.error());
        if (!longer) return std::unexpected(longer.error());
        conversion.endpoints = LifetimeEndpoints{*shorter, *longer};
    }
    using enum physics::BosonSpinParity;
    for (const auto spin : {Vector, AxialVector, Scalar, Pseudoscalar}) {
        const auto unitWidth = physics::electronPairWidth(spin, conversion.referenceMass, core::Coupling{1.0});
        if (!unitWidth || unitWidth->value() <= 0.0) return std::unexpected(ResearchError::NumericalFailure);
        const auto ceiling = [&](const DecayScales& scales) {
            return std::sqrt(scales.totalWidthEV * 1e-6 / unitWidth->value());
        };
        ElectronCouplingCeiling entry{spin, ceiling(*central), std::nullopt};
        if (conversion.endpoints) {
            entry.endpointRange = {ceiling(conversion.endpoints->atLongLifetime),
                                   ceiling(conversion.endpoints->atShortLifetime)};
        }
        conversion.ceilings.push_back(entry);
    }
    return conversion;
}

} // namespace

std::expected<EvidenceExploration, ResearchError> exploreEvidence(
    const MassResearchOptions& massOptions, const EvidenceScanOptions& scanOptions,
    std::stop_token stop, const StatisticsProgress& progress) {
    if (!std::isfinite(scanOptions.minimumElectronCoupling) || !std::isfinite(scanOptions.maximumElectronCoupling) ||
        scanOptions.minimumElectronCoupling < 1e-8 || scanOptions.maximumElectronCoupling > 1.0 ||
        scanOptions.minimumElectronCoupling >= scanOptions.maximumElectronCoupling ||
        scanOptions.couplingPoints < 2 || scanOptions.couplingPoints > 1001) {
        return std::unexpected(ResearchError::InvalidExplorationOptions);
    }
    EvidenceExploration result;
    result.options = scanOptions;
    std::map<std::string, std::vector<MassMeasurement>> families;
    for (const auto& record : data::evidenceCatalogue()) {
        if (stop.stop_requested()) return std::unexpected(ResearchError::Cancelled);
        std::string disposition;
        if (record.mass && record.mass->systematic) {
            families[record.massFamily].push_back({record.id, record.massFamily, record.mass->value,
                record.mass->statistical, *record.mass->systematic, record.source, record.provenance});
            disposition = "NUMERICAL: alternative family mass fits; one record per nucleus, no independent stacking.";
        } else if (record.mass) {
            disposition = "NOT FITTED: systematic uncertainty not provided; not replaced by zero.";
        } else if (record.couplingExclusion) {
            disposition = "NUMERICAL: separate published-benchmark coupling sweep, not an exclusion of the fitted mass.";
        } else if (const auto it = std::ranges::find(record.values, "lifetime", &data::PublishedValue::name);
                   it != record.values.end()) {
            auto conversion = interpretLifetime(record.id, *it);
            if (!conversion) return std::unexpected(conversion.error());
            result.lifetimes.push_back(std::move(*conversion));
            disposition = "DERIVED: conditional total width, proper decay length and spin-specific coupling ceilings; not used in mass fits or benchmark exclusions.";
        } else if (record.experiment == "MEG II") {
            disposition = "CONTEXT: null result and branching limit retained; nuclear production model needed for comparison.";
        } else if (record.experiment == "PADME") {
            disposition = "CONTEXT: published global p retained; not a Gaussian mass measurement or recomputed likelihood.";
        } else {
            disposition = "CONTEXT: different observable or theoretical alternative; no compatible likelihood implemented.";
        }
        if (record.countingReference) {
            const auto& ref = *record.countingReference;
            const auto& r = ref.signal;
            const auto fit = ProfileLikelihood::poisson(r.observed, 0, r.expectedBackground, r.backgroundUncertainty);
            if (!fit) return std::unexpected(ResearchError::CountingReferenceFailed);
            result.countingChecks.push_back({ref, fit->testedBackground, std::sqrt(fit->statistic)});
            disposition += " Underlying photonic selection: separate published counting cross-check.";
        }
        result.audit.push_back({record.id, std::move(disposition)});
    }
    // Enumerate all alternatives, not the most favorable combination. A family contributes only once.
    std::vector<std::vector<MassMeasurement>> selections(1);
    for (const auto& [family, alternatives] : families) {
        static_cast<void>(family);
        if (alternatives.empty() || selections.size() > 256 / alternatives.size()) {
            return std::unexpected(ResearchError::InvalidData);
        }
        std::vector<std::vector<MassMeasurement>> next;
        for (const auto& selected : selections) {
            for (const auto& alternative : alternatives) {
                auto combined = selected;
                combined.push_back(alternative);
                next.push_back(std::move(combined));
            }
        }
        selections = std::move(next);
    }
    const auto boundCount = static_cast<std::size_t>(std::ranges::count_if(data::evidenceCatalogue(),
        [](const auto& record) { return record.couplingExclusion.has_value(); }));
    const std::size_t total = selections.size() * 3 + boundCount * scanOptions.couplingPoints;
    std::size_t completed = 0;
    if (progress) progress(0, total);
    for (const auto& selection : selections) {
        for (const double rho : {0.0, 0.5, 1.0}) {
            auto options = massOptions;
            options.systematicCorrelation = rho;
            auto research = fitCommonMass(selection, options, stop);
            if (!research) return std::unexpected(research.error());
            const auto range = physics::interactionRange(core::Mass{research->fit.mass});
            if (!range) return std::unexpected(ResearchError::NumericalFailure);
            FamilyFit scenario{{}, rho, research->fit, research->converged, research->boundaryLimited, range->value()};
            for (const auto& record : selection) scenario.records.push_back(record.id);
            result.familyFits.push_back(std::move(scenario));
            if (progress) progress(++completed, total);
        }
    }
    for (const auto& record : data::evidenceCatalogue()) {
        if (!record.couplingExclusion) continue;
        CouplingScan scan{record.id, *record.couplingExclusion, {}, 0};
        for (std::size_t i = 0; i < scanOptions.couplingPoints; ++i) {
            if (stop.stop_requested()) return std::unexpected(ResearchError::Cancelled);
            const double epsilon = i == 0 ? scanOptions.minimumElectronCoupling
                : i + 1 == scanOptions.couplingPoints ? scanOptions.maximumElectronCoupling
                : std::exp(std::lerp(std::log(scanOptions.minimumElectronCoupling),
                    std::log(scanOptions.maximumElectronCoupling),
                    static_cast<double>(i) / static_cast<double>(scanOptions.couplingPoints - 1)));
            const auto assessment = epsilon == scan.bound.lower || epsilon == scan.bound.upper
                ? BoundAssessment::Boundary
                : epsilon > scan.bound.lower && epsilon < scan.bound.upper
                    ? BoundAssessment::ExcludedUnderAssumptions : BoundAssessment::NotCovered;
            scan.points.push_back({epsilon, assessment});
            if (assessment == BoundAssessment::ExcludedUnderAssumptions) ++scan.excludedPoints;
            if (progress) progress(++completed, total);
        }
        result.couplingScans.push_back(std::move(scan));
    }
    if (stop.stop_requested()) return std::unexpected(ResearchError::Cancelled);
    return result;
}

std::string evidenceExplorationReport(const EvidenceExploration& result) {
    std::string text = std::format(
        "\nBUNDLED EVIDENCE EXPLORATION - NOT CONFIRMATION\n"
        "{} records audited; {} family/correlation fits; {} separate benchmark coupling scans.\n"
        "Family selection is a conservative sensitivity exercise, not a measured correlation model. "
        "Only one Be-8, one He-4 and one C-12 estimate enter each fit. "
        "All combinations are retained; no best-significance selection or combined discovery p-value.\n"
        "The HUS/VINATOM systematic budget may be incomplete. Missing GDR systematics prevent its use in a fit.\n",
        result.audit.size(), result.familyFits.size(), result.couplingScans.size());
    for (const auto& entry : result.audit) text += entry.id + " | " + entry.disposition + "\n";
    for (const auto& check : result.countingChecks) {
        const auto& ref = check.input;
        text += std::format("\nFASER PHOTONIC COUNTING REFERENCE | {:.3g} fb^-1 | {}\n"
            "Table 4: control counts exclude the signal selection. Differences are descriptive, not independent pulls.\n"
            "region | observed | predicted background +/- total uncertainty | observed - predicted\n",
            ref.luminosityInverseFb, ref.source);
        for (const auto& r : ref.controls) {
            text += std::format("{} | {} | {:.6g} +/- {:.6g} | {:.6g}\n", r.region, r.observed,
                r.expectedBackground, r.backgroundUncertainty, static_cast<double>(r.observed) - r.expectedBackground);
        }
        text += std::format("Table 6: {} observed; background {:.6g} +/- {:.6g}. Section 8 reports agreement within 0.6 standard deviations.\n"
            "One-bin Gaussian-constrained Poisson cross-check: fitted H0 background {:.6g}, sqrt(q0) {:.4f}. "
            "This is not an exact p-value or a reproduction of the collaboration's likelihood. No joint control fit: "
            "the table totals do not specify transfer-factor covariances. Same events used in the FASER reinterpretation; "
            "not a second observation or a new coupling limit.\n",
            ref.signal.observed, ref.signal.expectedBackground, ref.signal.backgroundUncertainty,
            check.profiledNullBackground, check.sqrtQ0);
    }
    for (const auto& lifetime : result.lifetimes) {
        text += std::format("\nCONDITIONAL LIFETIME INTERPRETATION | {}\n"
            "Treating the reported {:.6g} ps as a proper mean lifetime: total width = {:.6g} eV; "
            "proper decay length c*tau = {:.6g} mm.\n", lifetime.recordId, lifetime.lifetimePs,
            lifetime.central.totalWidthEV, lifetime.central.properLengthMm);
        if (lifetime.endpoints) {
            const auto& [shorter, longer] = *lifetime.endpoints;
            text += std::format("Transformed reported endpoints (not a calibrated confidence interval): "
                "width [{:.6g}, {:.6g}] eV; proper length [{:.6g}, {:.6g}] mm.\n",
                longer.totalWidthEV, shorter.totalWidthEV, shorter.properLengthMm, longer.properLengthMm);
        } else {
            text += "No uncertainty supplied; no endpoints calculated.\n";
        }
        text += "Proper decay length is neither the lab flight distance nor the Yukawa force range. "
                "No lifetime likelihood or independent confirmation is inferred.\n";
        text += std::format("ELECTRON COUPLING BY SPIN | fixed reference mass {:.6g} MeV/c^2, not the fitted mass.\n"
            "Tree-level Gamma_ee <= Gamma_total; equality requires BR_ee = 1. Dimensionless |g_e|, NOT epsilon_e. "
            "Necessary consistency bounds only, not experimental exclusions or a spin ranking.\n",
            lifetime.referenceMass.value());
        for (const auto& ceiling : lifetime.ceilings) {
            text += std::format("{}: |g_e| ceiling {:.6g}", physics::displayName(ceiling.spin), ceiling.central);
            if (ceiling.endpointRange) {
                text += std::format("; lifetime endpoint ceilings [{:.6g}, {:.6g}]",
                    ceiling.endpointRange->first, ceiling.endpointRange->second);
            }
            text += "\n";
        }
    }
    text += "\nALL FAMILY SCENARIOS (conditional compatibility, not evidence against the Standard Model):\n";
    for (const auto& scenario : result.familyFits) {
        for (const auto& id : scenario.records) text += id + " ";
        text += std::format("| rho {:.1f} | {}{} | mass {:.6f} +/- {:.6f} MeV/c^2 | chi2 {:.6g}, dof {} | "
            "compatibility p {} | hypothetical Yukawa range {:.6g} fm\n",
            scenario.correlation, scenario.converged ? "CONVERGED" : "DEPTH LIMIT",
            scenario.boundaryLimited ? " / BOUNDARY" : "", scenario.fit.mass, scenario.fit.standardError,
            scenario.fit.chiSquare, scenario.fit.degreesOfFreedom,
            scenario.fit.compatibilityPValue ? std::format("{:.6g}", *scenario.fit.compatibilityPValue) : "NOT CALIBRATED",
            scenario.hypotheticalRangeFm);
    }
    text += "\nCOUPLING SWEEPS: epsilon_e = g_e / electric charge, NOT the workspace's g_e.\n"
            "Each study uses its own benchmark mass and production/visible-decay assumptions. "
            "Do not merge these intervals into an exclusion at arbitrary mass, spin or branching ratio. "
            "NOT COVERED is not ALLOWED or CONFIRMED. Exact published endpoints are left undecided.\n";
    for (const auto& scan : result.couplingScans) {
        text += std::format("{} | mass {:.6g} MeV/c^2 | {:.6g} < epsilon_e < {:.6g} | {} / {} points excluded "
            "UNDER THESE ASSUMPTIONS ONLY.\n{}\n", scan.recordId, scan.bound.benchmarkMassMeV,
            scan.bound.lower, scan.bound.upper, scan.excludedPoints, scan.points.size(), scan.bound.assumptions);
        for (const auto& point : scan.points) {
            const auto label = point.assessment == BoundAssessment::ExcludedUnderAssumptions ? "EXCLUDED UNDER ASSUMPTIONS"
                : point.assessment == BoundAssessment::Boundary ? "BOUNDARY - NO INFERENCE" : "NOT COVERED - NO CONCLUSION";
            text += std::format("epsilon_e {:.10g} | {}\n", point.epsilon, label);
        }
    }
    return text + "\nCATALOGUE VALUES AND SOURCES\n" + data::evidenceCatalogueText() +
        "\nVERDICT: X17 / fifth-force confirmation NOT ESTABLISHED. "
        "A force range computed from a conditional mass is a hypothesis, not a force measurement.\n";
}

} // namespace x17::statistics

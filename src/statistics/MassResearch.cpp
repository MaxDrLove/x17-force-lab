#include "statistics/MassResearch.h"
#include "data/EvidenceCatalogue.h"

#include <algorithm>
#include <cmath>
#include <format>
#include <numeric>
#include <set>
#include <stdexcept>
#include <utility>

namespace x17::statistics {
namespace {

constexpr std::string_view kScope =
    "PUBLISHED PARAMETER snapshot: 2026-12-10; selected ATOMKI mass estimates, not raw events or an exhaustive evidence review.\n"
    "Same collaboration; independence is NOT established. Statistical errors are assumed independent Gaussian; "
    "systematic correlations are unknown. rho is an assumed sensitivity scenario, not measured evidence.\n"
    "NA64 counter-evidence/context: no signal reported for 8.4e10 electrons on target; excluded electron-coupling "
    "range 1.2e-4 < epsilon_e < 6.8e-4 for the paper's X(16.7) model. "
    "https://arxiv.org/abs/1912.11389v2 (2020). This model-specific limit is NOT a mass observation "
    "and is NOT included in the mass fit.\n"
    "Compatibility does not establish X17 or a fifth force. No discovery p-value, combined significance, "
    "or exclusion is inferred. Raw spectra, detector response, full covariance and independent replication "
    "are needed for a discovery analysis. No synthetic bins are substituted for missing data.";

bool inRange(double value, double lower, double upper) {
    return std::isfinite(value) && value >= lower && value <= upper;
}

// C = D + u u^T, D_ii = stat_i^2 + (1-rho) syst_i^2, u_i = sqrt(rho) syst_i.
// Minimize over a common unit-Gaussian pull rather than invert a dense covariance matrix.
struct GaussianModel {
    std::span<const MassMeasurement> data;
    std::vector<double> inverseDiagonal;
    std::vector<double> common;
    double denominator{1.0};

    GaussianModel(std::span<const MassMeasurement> values, double rho) : data(values) {
        for (const auto& value : data) {
            const double diagonal = value.statistical * value.statistical +
                                    (1.0 - rho) * value.systematic * value.systematic;
            inverseDiagonal.push_back(1.0 / diagonal);
            common.push_back(std::sqrt(rho) * value.systematic);
            denominator += common.back() * common.back() / diagonal;
        }
    }

    double inner(std::span<const double> a, std::span<const double> b) const {
        double pullA = 0.0;
        double pullB = 0.0;
        for (std::size_t i = 0; i < data.size(); ++i) {
            pullA += common[i] * a[i] * inverseDiagonal[i];
            pullB += common[i] * b[i] * inverseDiagonal[i];
        }
        pullA /= denominator;
        pullB /= denominator;
        double value = pullA * pullB;
        for (std::size_t i = 0; i < data.size(); ++i) {
            value += (a[i] - common[i] * pullA) * (b[i] - common[i] * pullB) * inverseDiagonal[i];
        }
        return value;
    }

    double chiSquare(double mass) const {
        double pull = 0.0;
        for (std::size_t i = 0; i < data.size(); ++i) {
            pull += common[i] * (data[i].mass - mass) * inverseDiagonal[i];
        }
        pull /= denominator;
        double q = pull * pull;
        for (std::size_t i = 0; i < data.size(); ++i) {
            const double residual = (data[i].mass - mass) - common[i] * pull;
            q += residual * residual * inverseDiagonal[i];
        }
        return q;
    }

    std::pair<double, double> analytic() const {
        const std::vector<double> ones(data.size(), 1.0);
        std::vector<double> centered;
        const double reference = data.front().mass;
        for (const auto& value : data) {
            centered.push_back(value.mass - reference);
        }
        const double curvature = inner(ones, ones);
        return {reference + inner(ones, centered) / curvature, 1.0 / std::sqrt(curvature)};
    }
};

std::expected<void, ResearchError> refine(
    const GaussianModel& model, BoundedMassFit& result, double lower, double upper,
    std::stop_token stop, const StatisticsProgress& progress) {
    if (stop.stop_requested()) {
        return std::unexpected(ResearchError::Cancelled);
    }
    if (upper - lower <= result.options.tolerance || result.steps.size() >= result.options.maximumDepth) {
        result.finalLower = lower;
        result.finalUpper = upper;
        result.converged = upper - lower <= result.options.tolerance;
        return {};
    }
    const double left = std::lerp(lower, upper, 1.0 / 3.0);
    const double right = std::lerp(lower, upper, 2.0 / 3.0);
    const double leftQ = model.chiSquare(left);
    const double rightQ = model.chiSquare(right);
    if (!std::isfinite(leftQ) || !std::isfinite(rightQ)) {
        return std::unexpected(ResearchError::NumericalFailure);
    }
    result.steps.push_back({lower, upper, left, right, leftQ, rightQ});
    if (progress) {
        progress(result.steps.size(), result.options.maximumDepth);
    }
    return leftQ <= rightQ ? refine(model, result, lower, right, stop, progress)
                          : refine(model, result, left, upper, stop, progress);
}

std::expected<MassCompatibility, ResearchError> compatibility(
    const GaussianModel& model, double mass, double error, bool calibrated) {
    const double q = model.chiSquare(mass);
    if (!std::isfinite(mass) || !std::isfinite(error) || !std::isfinite(q)) {
        return std::unexpected(ResearchError::NumericalFailure);
    }
    MassCompatibility fit{mass, error, q, model.data.size() - 1, std::nullopt};
    if (calibrated) {
        const auto probability = ChiSquare::survival(q, fit.degreesOfFreedom);
        if (!probability) {
            return std::unexpected(ResearchError::NumericalFailure);
        }
        fit.compatibilityPValue = *probability;
    }
    return fit;
}

std::string fitText(const MassCompatibility& fit) {
    return std::format("mass = {:.6f} +/- {:.6f} MeV/c^2; chi-square = {:.6g}, dof = {}; compatibility p = {}",
        fit.mass, fit.standardError, fit.chiSquare, fit.degreesOfFreedom,
        fit.compatibilityPValue ? std::format("{:.6g}", *fit.compatibilityPValue)
                               : "NOT CALIBRATED (boundary or depth limit)");
}

} // namespace

std::span<const MassMeasurement> publishedMassMeasurements() {
    static const auto baseline = [] {
        std::vector<MassMeasurement> records;
        for (const auto& record : data::evidenceCatalogue()) {
            if (!record.baselineMass) continue;
            if (!record.mass || !record.mass->systematic) {
                throw std::logic_error("Bundled baseline mass lacks required uncertainties.");
            }
            records.push_back({record.id, record.massFamily, record.mass->value, record.mass->statistical,
                *record.mass->systematic, record.source, record.provenance});
        }
        return records;
    }();
    return baseline;
}

std::string publishedMassSources() {
    std::string text;
    for (const auto& value : publishedMassMeasurements()) {
        text += std::format("{} | {:.2f} +/- {:.2f} (stat) +/- {:.2f} (syst) MeV/c^2 | {} | {}\n",
            value.nucleus, value.mass, value.statistical, value.systematic, core::label(value.provenance), value.source);
    }
    return text + std::string{kScope};
}

std::expected<BoundedMassFit, ResearchError> fitCommonMass(
    std::span<const MassMeasurement> measurements, const MassResearchOptions& options,
    std::stop_token stop, const StatisticsProgress& progress) {
    if (!inRange(options.minimumMass, 1.0, 1000.0) || !inRange(options.maximumMass, 1.0, 1000.0) ||
        options.minimumMass >= options.maximumMass || !inRange(options.tolerance, 1e-6, 0.1) ||
        options.tolerance >= options.maximumMass - options.minimumMass ||
        options.maximumDepth < 1 || options.maximumDepth > 96 ||
        !inRange(options.systematicCorrelation, 0.0, 1.0)) {
        return std::unexpected(ResearchError::InvalidOptions);
    }
    if (measurements.size() < 3 || measurements.size() > 32) {
        return std::unexpected(ResearchError::InvalidData);
    }
    std::set<std::string> ids;
    for (const auto& value : measurements) {
        if (value.id.empty() || value.source.empty() || !ids.insert(value.id).second ||
            !inRange(value.mass, 1.0, 1000.0) || !inRange(value.statistical, 1e-6, 100.0) ||
            !inRange(value.systematic, 0.0, 100.0)) {
            return std::unexpected(ResearchError::InvalidData);
        }
    }
    BoundedMassFit result;
    result.options = options;
    const GaussianModel model{measurements, options.systematicCorrelation};
    const auto [analytic, error] = model.analytic();
    result.analyticMass = analytic;
    const auto refined = refine(model, result, options.minimumMass, options.maximumMass, stop, progress);
    if (!refined) {
        return std::unexpected(refined.error());
    }
    result.boundaryLimited = analytic <= options.minimumMass || analytic >= options.maximumMass;
    const double mass = std::midpoint(result.finalLower, result.finalUpper);
    result.analyticDifference = std::abs(mass - std::clamp(analytic, options.minimumMass, options.maximumMass));
    if (result.converged && (!std::isfinite(result.analyticDifference) ||
                            result.analyticDifference > options.tolerance)) {
        return std::unexpected(ResearchError::NumericalFailure);
    }
    const auto fit = compatibility(model, mass, error, result.converged && !result.boundaryLimited);
    if (!fit) {
        return std::unexpected(fit.error());
    }
    result.fit = *fit;
    return result;
}

std::expected<MassResearchResult, ResearchError> researchMass(
    std::span<const MassMeasurement> measurements, const MassResearchOptions& options,
    std::stop_token stop, const StatisticsProgress& progress) {
    const auto total = options.maximumDepth + measurements.size() + 3;
    auto fit = fitCommonMass(measurements, options, stop, [&](std::size_t completed, std::size_t) {
        if (progress) progress(completed, total);
    });
    if (!fit) return std::unexpected(fit.error());
    MassResearchResult result{std::move(*fit)};
    result.measurements.assign(measurements.begin(), measurements.end());
    const double assumedCorrelation = options.systematicCorrelation;
    for (std::size_t i = 0; i < measurements.size(); ++i) {
        const auto& a = measurements[i];
        for (std::size_t j = i + 1; j < measurements.size(); ++j) {
            const auto& b = measurements[j];
            const double ds = a.systematic - b.systematic;
            const double variance = a.statistical * a.statistical + b.statistical * b.statistical +
                (1.0 - assumedCorrelation) * (a.systematic * a.systematic + b.systematic * b.systematic) +
                assumedCorrelation * ds * ds;
            result.contrasts.push_back({i, j, a.mass - b.mass, std::sqrt(variance)});
        }
    }
    const auto addScenario = [&](std::span<const MassMeasurement> data, double rho, std::string label)
        -> std::expected<void, ResearchError> {
        if (stop.stop_requested()) {
            return std::unexpected(ResearchError::Cancelled);
        }
        const GaussianModel alternative{data, rho};
        const auto [estimate, sigma] = alternative.analytic();
        const double bounded = std::clamp(estimate, options.minimumMass, options.maximumMass);
        auto scenario = compatibility(alternative, bounded, sigma, estimate > options.minimumMass && estimate < options.maximumMass);
        if (!scenario) {
            return std::unexpected(scenario.error());
        }
        result.sensitivity.push_back({std::move(label), *scenario});
        if (progress) {
            progress(options.maximumDepth + result.sensitivity.size(), total);
        }
        return {};
    };
    for (const double rho : {0.0, 0.5, 1.0}) {
        const auto added = addScenario(measurements, rho, std::format("Correlation sensitivity rho = {:.1f}", rho));
        if (!added) {
            return std::unexpected(added.error());
        }
    }
    for (std::size_t omitted = 0; omitted < measurements.size(); ++omitted) {
        std::vector<MassMeasurement> subset;
        for (std::size_t i = 0; i < measurements.size(); ++i) {
            if (i != omitted) {
                subset.push_back(measurements[i]);
            }
        }
        const auto added = addScenario(subset, options.systematicCorrelation,
            std::format("Leave-one-out: omit {}", measurements[omitted].id));
        if (!added) {
            return std::unexpected(added.error());
        }
    }
    if (stop.stop_requested()) {
        return std::unexpected(ResearchError::Cancelled);
    }
    return result;
}

std::string massResearchReport(const MassResearchResult& result) {
    std::string text = std::format(
        "RECURSIVE MASS-COMPATIBILITY RESEARCH | STATISTICAL RESULT\n"
        "Status: {}{}. {} refinements; final bracket [{:.8f}, {:.8f}] MeV/c^2.\n"
        "Options: range [{:.6g}, {:.6g}], tolerance {:.6g} MeV/c^2, depth limit {}, assumed rho {:.3g}.\n"
        "{}\nGaussian standard error is conditional on the covariance assumption; it is NOT the numerical tolerance.\n"
        "Analytic cross-check: {} | |recursive - bounded analytic| = {:.6g} MeV/c^2 (tolerance {:.6g}).\n",
        result.converged ? "CONVERGED" : "DEPTH LIMIT - NOT CONVERGED",
        result.boundaryLimited ? "; BOUNDARY WARNING - widen the interval" : "",
        result.steps.size(), result.finalLower, result.finalUpper,
        result.options.minimumMass, result.options.maximumMass, result.options.tolerance,
        result.options.maximumDepth, result.options.systematicCorrelation, fitText(result.fit),
        result.converged && result.analyticDifference <= result.options.tolerance ? "PASS" : "FAIL",
        result.analyticDifference, result.options.tolerance);
    for (const auto& scenario : result.sensitivity) {
        text += scenario.assumption + " | " + fitText(scenario.fit) + "\n";
    }
    text += "\nPAIRWISE MASS DIFFERENCES (first minus second; MeV/c^2)\n"
            "Uses the assumed systematic correlation above. Pairs share measurements; "
            "these are descriptive residuals, not independent tests or discovery significances.\n";
    for (const auto& pair : result.contrasts) {
        const auto& a = result.measurements[pair.first];
        const auto& b = result.measurements[pair.second];
        text += std::format("{} ({}) - {} ({}): {:.6g} +/- {:.6g}; signed standardized difference {:.5g}\n",
            a.nucleus, a.id, b.nucleus, b.id, pair.difference, pair.standardError, pair.difference / pair.standardError);
    }
    text += "\nInput records used (mass, stat, syst in MeV/c^2):\n";
    for (const auto& value : result.measurements) {
        text += std::format("{} | {} | {:.6g}, {:.6g}, {:.6g} | {} | {}\n",
            value.id, value.nucleus, value.mass, value.statistical, value.systematic,
            core::label(value.provenance), value.source);
    }
    text += std::string{kScope} + "\n\nRecursive trace (lower, upper, left, right, chi2_left, chi2_right):\n";
    for (const auto& step : result.steps) {
        text += std::format("{:.10g}, {:.10g}, {:.10g}, {:.10g}, {:.10g}, {:.10g}\n",
            step.lower, step.upper, step.leftProbe, step.rightProbe, step.leftChiSquare, step.rightChiSquare);
    }
    return text;
}

} // namespace x17::statistics

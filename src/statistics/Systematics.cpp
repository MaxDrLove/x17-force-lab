#include "statistics/Systematics.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>
#include <numeric>
#include <random>
#include <utility>

namespace x17::statistics {
namespace {

constexpr double kMaximumExactCount = 9007199254740992.0; // 2^53
constexpr std::size_t kMaximumBins = 1000;
constexpr std::size_t kMaximumScanPoints = 1000;
constexpr std::size_t kMaximumQuadratureOrder = 20;
constexpr std::size_t kMaximumQuadratureNodes = 50'000;
constexpr std::size_t kMaximumIterations = 500;
constexpr double kMinimumSignalFraction = 1e-9;
constexpr double kMaximumYield = 1e12;
constexpr double kDerivativeStep = 1e-4;
constexpr double kEdmTolerance = 1e-10;
constexpr double kStalledEdmTolerance = 1e-5;
constexpr double kOneSigmaThreshold = 1.0; // -2 Delta l = 1 for a 68.27 % interval in one parameter

constexpr std::size_t index(Nuisance nuisance) noexcept { return static_cast<std::size_t>(nuisance); }

[[nodiscard]] double upperTail(double z) noexcept { return 0.5 * std::erfc(z / std::numbers::sqrt2); }

// P(a <= Z < b) for a standard normal Z, avoiding cancellation in either tail.
[[nodiscard]] double normalProbability(double a, double b) noexcept {
    if (a >= 0.0) {
        return upperTail(a) - upperTail(b);
    }
    if (b <= 0.0) {
        return upperTail(-b) - upperTail(-a);
    }
    return 1.0 - upperTail(-a) - upperTail(b);
}

struct Prepared {
    PeakSearchModel model;
    std::vector<double> backgroundShape; // fractions of the background in each bin (sum 1)
    NuisanceValues logResponse{};        // ln(1 + delta_k)
    std::vector<std::size_t> active;     // nuisances with delta_k > 0
    double referenceAngle{};             // radians
    double referenceSinHalf{};
    double signalFractionInRange{};
};

void fillCounts(const Prepared& prepared, const NuisanceValues& theta,
                std::vector<double>& signal, std::vector<double>& background) {
    const auto& model = prepared.model;
    const auto& response = prepared.logResponse;
    if (model.countTemplate) {
        const auto& counts = *model.countTemplate;
        const double signalScale = std::exp(response[index(Nuisance::Efficiency)] * theta[index(Nuisance::Efficiency)]);
        const double backgroundScale = std::exp(response[index(Nuisance::BackgroundNormalization)] * theta[index(Nuisance::BackgroundNormalization)]);
        signal.resize(counts.signal.size());
        background.resize(counts.background.size());
        for (std::size_t i = 0; i < signal.size(); ++i) {
            signal[i] = counts.signal[i] * signalScale;
            background[i] = counts.background[i] * backgroundScale;
        }
        return;
    }
    double mass = model.peakMass * std::exp(response[index(Nuisance::EnergyScale)] * theta[index(Nuisance::EnergyScale)]);
    if (response[index(Nuisance::AngularScale)] != 0.0) {
        const double angle = std::min(std::numbers::pi,
            prepared.referenceAngle * std::exp(response[index(Nuisance::AngularScale)] * theta[index(Nuisance::AngularScale)]));
        mass *= std::sin(0.5 * angle) / prepared.referenceSinHalf;
    }
    const double sigma = model.peakResolution * std::exp(response[index(Nuisance::Resolution)] * theta[index(Nuisance::Resolution)]);
    const double signalYield = model.expectedSignal * std::exp(response[index(Nuisance::Efficiency)] * theta[index(Nuisance::Efficiency)]);
    const double backgroundYield = model.expectedBackground *
        std::exp(response[index(Nuisance::BackgroundNormalization)] * theta[index(Nuisance::BackgroundNormalization)]);

    const auto& edges = model.binEdges;
    const std::size_t bins = edges.size() - 1;
    signal.resize(bins);
    background.resize(bins);
    double lower = (edges[0] - mass) / sigma;
    for (std::size_t i = 0; i < bins; ++i) {
        const double upper = (edges[i + 1] - mass) / sigma;
        signal[i] = signalYield * normalProbability(lower, upper);
        background[i] = backgroundYield * prepared.backgroundShape[i];
        lower = upper;
    }
}

[[nodiscard]] std::expected<Prepared, SystematicsError> prepare(const PeakSearchModel& model) {
    if (const auto valid = validate(model); !valid) {
        return std::unexpected(valid.error());
    }
    Prepared prepared{.model = model};
    for (const auto nuisance : kNuisances) {
        const double delta = model.relativeUncertainty[index(nuisance)];
        prepared.logResponse[index(nuisance)] = std::log1p(delta);
        if (delta > 0.0) {
            prepared.active.push_back(index(nuisance));
        }
    }
    if (model.countTemplate) {
        prepared.signalFractionInRange = model.countTemplate->signalAcceptance;
        return prepared;
    }
    const auto& edges = model.binEdges;
    const std::size_t bins = edges.size() - 1;
    const double origin = edges.front();
    const double width = edges.back() - origin;
    const double slope = model.backgroundSlope;
    prepared.backgroundShape.resize(bins);
    if (std::abs(slope * width) < 1e-12) {
        for (std::size_t i = 0; i < bins; ++i) {
            prepared.backgroundShape[i] = (edges[i + 1] - edges[i]) / width;
        }
    } else {
        // [exp(-k (a - lo)) - exp(-k (b - lo))] / [1 - exp(-k width)], written with expm1 for accuracy.
        const double denominator = -std::expm1(-slope * width);
        for (std::size_t i = 0; i < bins; ++i) {
            prepared.backgroundShape[i] = std::exp(-slope * (edges[i] - origin)) *
                -std::expm1(-slope * (edges[i + 1] - edges[i])) / denominator;
        }
    }
    prepared.referenceAngle = model.referenceOpeningAngleDegrees * std::numbers::pi / 180.0;
    prepared.referenceSinHalf = std::sin(0.5 * prepared.referenceAngle);
    prepared.signalFractionInRange = normalProbability(
        (edges.front() - model.peakMass) / model.peakResolution, (edges.back() - model.peakMass) / model.peakResolution);
    if (!(prepared.signalFractionInRange >= kMinimumSignalFraction)) {
        return std::unexpected(SystematicsError::NoSignalInRange);
    }
    return prepared;
}

[[nodiscard]] std::expected<std::vector<double>, SystematicsError> toCounts(
    const PeakSearchModel& model, std::span<const std::uint64_t> observed) {
    if (observed.size() + 1 != model.binEdges.size()) {
        return std::unexpected(SystematicsError::MismatchedBins);
    }
    std::vector<double> counts;
    counts.reserve(observed.size());
    for (const auto count : observed) {
        if (static_cast<double>(count) >= kMaximumExactCount) {
            return std::unexpected(SystematicsError::InvalidObservedCount);
        }
        counts.push_back(static_cast<double>(count));
    }
    return counts;
}

// Solves (a) x = rhs for a small symmetric positive-definite matrix stored row-major.
[[nodiscard]] bool choleskySolve(std::vector<double> a, std::vector<double> rhs, std::size_t n, std::vector<double>& x) {
    for (std::size_t j = 0; j < n; ++j) {
        double diagonal = a[j * n + j];
        for (std::size_t k = 0; k < j; ++k) {
            diagonal -= a[j * n + k] * a[j * n + k];
        }
        if (!(diagonal > 0.0) || !std::isfinite(diagonal)) {
            return false;
        }
        const double root = std::sqrt(diagonal);
        a[j * n + j] = root;
        for (std::size_t i = j + 1; i < n; ++i) {
            double value = a[i * n + j];
            for (std::size_t k = 0; k < j; ++k) {
                value -= a[i * n + k] * a[j * n + k];
            }
            a[i * n + j] = value / root;
        }
    }
    for (std::size_t i = 0; i < n; ++i) {
        double value = rhs[i];
        for (std::size_t k = 0; k < i; ++k) {
            value -= a[i * n + k] * rhs[k];
        }
        rhs[i] = value / a[i * n + i];
    }
    for (std::size_t i = n; i-- > 0;) {
        double value = rhs[i];
        for (std::size_t k = i + 1; k < n; ++k) {
            value -= a[k * n + i] * rhs[k];
        }
        rhs[i] = value / a[i * n + i];
    }
    x = std::move(rhs);
    return std::ranges::all_of(x, [](double value) { return std::isfinite(value); });
}

class Fitter {
public:
    Fitter(const Prepared& prepared, std::span<const double> observed, const NuisanceValues& globalObservables)
        : prepared_{prepared}, observed_{observed}, global_{globalObservables} {
        for (const double count : observed_) {
            constant_ += std::lgamma(count + 1.0);
        }
    }

    [[nodiscard]] double poissonLogLikelihood(double mu, const std::vector<double>& signal,
                                              const std::vector<double>& background) const {
        double total = -constant_;
        for (std::size_t i = 0; i < observed_.size(); ++i) {
            const double lambda = mu * signal[i] + background[i];
            if (!(lambda > 0.0)) {
                if (observed_[i] > 0.0 || std::isnan(lambda)) {
                    return -std::numeric_limits<double>::infinity();
                }
                continue;
            }
            total += observed_[i] * std::log(lambda) - lambda;
        }
        return total;
    }

    [[nodiscard]] double constraint(const NuisanceValues& theta) const {
        double total = 0.0;
        for (const auto k : prepared_.active) {
            const double pull = theta[k] - global_[k];
            total -= 0.5 * pull * pull;
        }
        return total;
    }

    [[nodiscard]] double logLikelihood(double mu, const NuisanceValues& theta) {
        fillCounts(prepared_, theta, signal_, background_);
        const double value = poissonLogLikelihood(mu, signal_, background_) + constraint(theta);
        return std::isnan(value) ? -std::numeric_limits<double>::infinity() : value;
    }

    [[nodiscard]] std::expected<ConstrainedFit, SystematicsError> fit(const FitOptions& options) {
        const bool muFree = !options.fixedSignalStrength.has_value();
        const bool nuisancesFree = !options.fixedNuisances.has_value();
        if (options.fixedSignalStrength &&
            !(std::isfinite(*options.fixedSignalStrength) && *options.fixedSignalStrength >= 0.0)) {
            return std::unexpected(SystematicsError::InvalidSignalStrength);
        }
        // Parameter layout: optional mu (marked kMu) then the freeFit active nuisances.
        constexpr std::size_t kMu = kNuisanceCount;
        std::vector<std::size_t> parameters;
        if (muFree) {
            parameters.push_back(kMu);
        }
        if (nuisancesFree) {
            parameters.insert(parameters.end(), prepared_.active.begin(), prepared_.active.end());
        }

        double mu = options.fixedSignalStrength.value_or(0.0);
        NuisanceValues theta = options.fixedNuisances.value_or(NuisanceValues{});
        if (nuisancesFree) {
            theta = NuisanceValues{};
            for (const auto k : prepared_.active) {
                theta[k] = options.start ? options.start->nuisances[k] : global_[k];
            }
        }
        if (muFree) {
            if (options.start) {
                mu = std::max(0.0, options.start->signalStrength);
            } else {
                fillCounts(prepared_, theta, signal_, background_);
                double observedTotal = 0.0;
                double signalTotal = 0.0;
                double backgroundTotal = 0.0;
                for (std::size_t i = 0; i < observed_.size(); ++i) {
                    observedTotal += observed_[i];
                    signalTotal += signal_[i];
                    backgroundTotal += background_[i];
                }
                mu = signalTotal > 0.0 ? std::max(0.0, (observedTotal - backgroundTotal) / signalTotal) : 0.0;
            }
        }

        double ell = logLikelihood(mu, theta);
        if (!std::isfinite(ell)) {
            return std::unexpected(SystematicsError::FitDidNotConverge);
        }
        ConstrainedFit result{.signalStrength = mu, .nuisances = theta, .logLikelihood = ell};
        const std::size_t m = parameters.size();
        if (m == 0) {
            return result;
        }

        std::vector<double> fisher(m * m);
        std::vector<double> gradient(m);
        std::vector<double> step;
        double damping = 1e-3;
        bool converged = false;
        std::size_t iteration = 0;
        for (; iteration < kMaximumIterations && !converged; ++iteration) {
            derivatives(mu, theta, parameters, fisher, gradient);
            // At the mu = 0 boundary with the likelihood rising towards negative mu, mu stays fixed.
            const bool clamped = muFree && mu <= 0.0 && gradient[0] <= 0.0;
            const std::size_t offset = clamped ? 1 : 0;
            const std::size_t r = m - offset;
            if (r == 0) {
                converged = true;
                break;
            }
            std::vector<double> reducedFisher(r * r);
            std::vector<double> reducedGradient(r);
            for (std::size_t i = 0; i < r; ++i) {
                reducedGradient[i] = gradient[i + offset];
                for (std::size_t j = 0; j < r; ++j) {
                    reducedFisher[i * r + j] = fisher[(i + offset) * m + j + offset];
                }
            }
            double edm = std::numeric_limits<double>::infinity();
            if (choleskySolve(reducedFisher, reducedGradient, r, step)) {
                edm = 0.0;
                for (std::size_t i = 0; i < r; ++i) {
                    edm += reducedGradient[i] * step[i];
                }
            }
            if (edm < kEdmTolerance) {
                converged = true;
                break;
            }

            bool accepted = false;
            double improvement = 0.0;
            while (damping <= 1e16) {
                std::vector<double> damped = reducedFisher;
                double largestDiagonal = 0.0;
                for (std::size_t i = 0; i < r; ++i) {
                    largestDiagonal = std::max(largestDiagonal, reducedFisher[i * r + i]);
                }
                for (std::size_t i = 0; i < r; ++i) {
                    damped[i * r + i] += damping * reducedFisher[i * r + i] + 1e-12 * std::max(1.0, largestDiagonal);
                }
                if (!choleskySolve(std::move(damped), reducedGradient, r, step)) {
                    damping *= 10.0;
                    continue;
                }
                double trialMu = mu;
                NuisanceValues trialTheta = theta;
                for (std::size_t i = 0; i < r; ++i) {
                    const std::size_t parameter = parameters[i + offset];
                    if (parameter == kMu) {
                        trialMu = std::max(0.0, mu + step[i]);
                    } else {
                        trialTheta[parameter] += step[i];
                    }
                }
                const double trialEll = logLikelihood(trialMu, trialTheta);
                if (std::isfinite(trialEll) && trialEll >= ell) {
                    improvement = trialEll - ell;
                    mu = trialMu;
                    theta = trialTheta;
                    ell = trialEll;
                    damping = std::max(damping * 0.1, 1e-12);
                    accepted = true;
                    break;
                }
                damping *= 10.0;
            }
            if (!accepted || improvement <= 1e-13 * (1.0 + std::abs(ell))) {
                if (edm < kStalledEdmTolerance) {
                    converged = true;
                } else if (!accepted) {
                    return std::unexpected(SystematicsError::FitDidNotConverge);
                }
            }
        }
        if (!converged) {
            return std::unexpected(SystematicsError::FitDidNotConverge);
        }

        result.signalStrength = mu;
        result.nuisances = theta;
        result.logLikelihood = ell;
        result.iterations = iteration;
        result.signalStrengthAtBoundary = muFree && mu <= 0.0;
        if (muFree) {
            derivatives(mu, theta, parameters, fisher, gradient);
            std::vector<double> unit(m, 0.0);
            unit[0] = 1.0;
            result.signalStrengthError = choleskySolve(fisher, unit, m, step) && step[0] > 0.0
                ? std::sqrt(step[0]) : std::numeric_limits<double>::quiet_NaN();
        }
        return result;
    }

private:
    void derivatives(double mu, const NuisanceValues& theta, const std::vector<std::size_t>& parameters,
                     std::vector<double>& fisher, std::vector<double>& gradient) {
        constexpr std::size_t kMu = kNuisanceCount;
        const std::size_t m = parameters.size();
        const std::size_t bins = observed_.size();
        fillCounts(prepared_, theta, signal_, background_);
        columns_.resize(m);
        for (std::size_t j = 0; j < m; ++j) {
            auto& column = columns_[j];
            column.resize(bins);
            const std::size_t parameter = parameters[j];
            if (parameter == kMu) {
                column = signal_;
            } else if (parameter == index(Nuisance::Efficiency)) {
                const double scale = mu * prepared_.logResponse[parameter];
                for (std::size_t i = 0; i < bins; ++i) {
                    column[i] = scale * signal_[i];
                }
            } else if (parameter == index(Nuisance::BackgroundNormalization)) {
                const double scale = prepared_.logResponse[parameter];
                for (std::size_t i = 0; i < bins; ++i) {
                    column[i] = scale * background_[i];
                }
            } else {
                NuisanceValues shifted = theta;
                shifted[parameter] = theta[parameter] + kDerivativeStep;
                fillCounts(prepared_, shifted, plusSignal_, plusBackground_);
                shifted[parameter] = theta[parameter] - kDerivativeStep;
                fillCounts(prepared_, shifted, minusSignal_, minusBackground_);
                for (std::size_t i = 0; i < bins; ++i) {
                    column[i] = mu * (plusSignal_[i] - minusSignal_[i]) / (2.0 * kDerivativeStep);
                }
            }
        }
        std::ranges::fill(fisher, 0.0);
        std::ranges::fill(gradient, 0.0);
        for (std::size_t i = 0; i < bins; ++i) {
            const double lambda = mu * signal_[i] + background_[i];
            if (!(lambda > 0.0)) {
                continue;
            }
            const double residual = observed_[i] / lambda - 1.0;
            for (std::size_t j = 0; j < m; ++j) {
                gradient[j] += residual * columns_[j][i];
                const double weighted = columns_[j][i] / lambda;
                for (std::size_t l = 0; l <= j; ++l) {
                    fisher[j * m + l] += weighted * columns_[l][i];
                }
            }
        }
        for (std::size_t j = 0; j < m; ++j) {
            if (parameters[j] != kMu) {
                gradient[j] -= theta[parameters[j]] - global_[parameters[j]];
                fisher[j * m + j] += 1.0;
            }
            for (std::size_t l = 0; l < j; ++l) {
                fisher[l * m + j] = fisher[j * m + l];
            }
        }
    }

    const Prepared& prepared_;
    std::span<const double> observed_;
    NuisanceValues global_{};
    double constant_{};
    std::vector<double> signal_;
    std::vector<double> background_;
    std::vector<double> plusSignal_;
    std::vector<double> plusBackground_;
    std::vector<double> minusSignal_;
    std::vector<double> minusBackground_;
    std::vector<std::vector<double>> columns_;
};

// Finds mu where q(mu) crosses 1 between inside (q < 1) and outside (q >= 1).
template <typename Statistic>
[[nodiscard]] std::expected<double, SystematicsError> crossing(Statistic& q, double inside, double outside) {
    const double tolerance = 1e-9 * std::max(1.0, std::abs(inside));
    for (int i = 0; i < 200 && std::abs(outside - inside) > tolerance; ++i) {
        const double middle = 0.5 * (inside + outside);
        const auto value = q(middle);
        if (!value) {
            return std::unexpected(value.error());
        }
        (*value < kOneSigmaThreshold ? inside : outside) = middle;
    }
    return 0.5 * (inside + outside);
}

struct IntervalResult {
    AsymmetricUncertainty uncertainty;
    bool lowerAtBoundary{};
};

template <typename Statistic>
[[nodiscard]] std::expected<IntervalResult, SystematicsError> oneSigmaInterval(
    Statistic& q, double best, double scale) {
    IntervalResult result;
    double step = std::isfinite(scale) && scale > 0.0 ? scale : std::max(1e-3, 0.1 * best);
    double inside = best;
    double outside = best + step;
    for (int i = 0;; ++i) {
        const auto value = q(outside);
        if (!value) {
            return std::unexpected(value.error());
        }
        if (*value >= kOneSigmaThreshold) {
            break;
        }
        if (i >= 200 || outside > 1e12) {
            return std::unexpected(SystematicsError::FitDidNotConverge);
        }
        inside = outside;
        step *= 2.0;
        outside = best + step;
    }
    const auto upper = crossing(q, inside, outside);
    if (!upper) {
        return std::unexpected(upper.error());
    }
    result.uncertainty.upper = *upper - best;

    if (best <= 0.0) {
        result.lowerAtBoundary = true;
        return result;
    }
    const auto atZero = q(0.0);
    if (!atZero) {
        return std::unexpected(atZero.error());
    }
    if (*atZero < kOneSigmaThreshold) {
        result.uncertainty.lower = best;
        result.lowerAtBoundary = true;
        return result;
    }
    const auto lower = crossing(q, best, 0.0);
    if (!lower) {
        return std::unexpected(lower.error());
    }
    result.uncertainty.lower = best - *lower;
    return result;
}

[[nodiscard]] double quadratureDifference(double total, double statistical) noexcept {
    return std::sqrt(std::max(0.0, total * total - statistical * statistical));
}

[[nodiscard]] std::mt19937_64 seededEngine(std::uint64_t seed, std::uint64_t stream) {
    std::seed_seq sequence{static_cast<std::uint32_t>(seed), static_cast<std::uint32_t>(seed >> 32),
                           static_cast<std::uint32_t>(stream), static_cast<std::uint32_t>(stream >> 32)};
    return std::mt19937_64{sequence};
}

struct Observed {
    ConstrainedFit freeFit;
    ConstrainedFit backgroundOnly;
};

[[nodiscard]] std::expected<Observed, SystematicsError> fitObserved(
    const Prepared& prepared, std::span<const double> counts) {
    Fitter fitter{prepared, counts, NuisanceValues{}};
    auto freeFit = fitter.fit({});
    if (!freeFit) {
        return std::unexpected(freeFit.error());
    }
    auto backgroundOnly = fitter.fit({.fixedSignalStrength = 0.0, .start = *freeFit});
    if (!backgroundOnly) {
        return std::unexpected(backgroundOnly.error());
    }
    return Observed{*freeFit, *backgroundOnly};
}

// Background-only pseudo-data and auxiliary measurements around theta_hat_hat(mu = 0).
struct NullToy {
    std::vector<double> counts;
    NuisanceValues global{};
};

void drawNullToy(const Prepared& prepared, const std::vector<double>& backgroundMeans,
                 const NuisanceValues& generating, std::uint64_t seed, std::uint64_t toy, NullToy& out) {
    auto engine = seededEngine(seed, toy);
    out.counts.resize(backgroundMeans.size());
    for (std::size_t i = 0; i < backgroundMeans.size(); ++i) {
        out.counts[i] = backgroundMeans[i] > 0.0
            ? static_cast<double>(std::poisson_distribution<std::uint64_t>{backgroundMeans[i]}(engine)) : 0.0;
    }
    std::normal_distribution<double> normal{0.0, 1.0};
    out.global = NuisanceValues{};
    for (const auto k : prepared.active) {
        out.global[k] = generating[k] + normal(engine);
    }
}

[[nodiscard]] double discoveryStatistic(double freeLogLikelihood, double backgroundOnlyLogLikelihood) noexcept {
    return std::max(0.0, 2.0 * (freeLogLikelihood - backgroundOnlyLogLikelihood));
}

} // namespace

std::expected<void, SystematicsError> validate(const PeakSearchModel& model) {
    const auto& edges = model.binEdges;
    if (edges.size() < 2 || edges.size() > kMaximumBins + 1 ||
        !std::ranges::all_of(edges, [](double edge) { return std::isfinite(edge) && edge >= 0.0; })) {
        return std::unexpected(SystematicsError::InvalidBinning);
    }
    for (std::size_t i = 1; i < edges.size(); ++i) {
        if (!(edges[i] > edges[i - 1])) {
            return std::unexpected(SystematicsError::InvalidBinning);
        }
    }
    if (model.countTemplate) {
        const auto& counts = *model.countTemplate;
        const auto sum = [](const auto& values) { return std::accumulate(values.begin(), values.end(), 0.0); };
        const double signal = sum(counts.signal), background = sum(counts.background);
        if (!std::isfinite(model.peakMass) || model.peakMass <= 0 || counts.mass != model.peakMass ||
            counts.signal.size() + 1 != edges.size() || counts.background.size() != counts.signal.size() ||
            !std::ranges::all_of(counts.signal, [](double n) { return std::isfinite(n) && n >= 0; }) ||
            !std::ranges::all_of(counts.background, [](double n) { return std::isfinite(n) && n > 0; }) ||
            !(signal > 0 && signal <= kMaximumYield && background > 0 && background <= kMaximumYield) ||
            !(counts.signalAcceptance > 0 && counts.signalAcceptance <= 1)) {
            return std::unexpected(SystematicsError::InvalidCountTemplate);
        }
        if (!std::ranges::all_of(model.relativeUncertainty, [](double delta) { return delta >= 0.0 && delta <= 1.0; })) {
            return std::unexpected(SystematicsError::InvalidUncertainty);
        }
        if (model.relativeUncertainty[index(Nuisance::EnergyScale)] != 0 ||
            model.relativeUncertainty[index(Nuisance::AngularScale)] != 0 ||
            model.relativeUncertainty[index(Nuisance::Resolution)] != 0) {
            return std::unexpected(SystematicsError::UnsupportedTemplateUncertainty);
        }
        return {};
    }
    if (!(std::isfinite(model.peakMass) && model.peakMass > 0.0 &&
          std::isfinite(model.peakResolution) && model.peakResolution > 0.0)) {
        return std::unexpected(SystematicsError::InvalidPeak);
    }
    if (!(model.referenceOpeningAngleDegrees > 0.0 && model.referenceOpeningAngleDegrees < 180.0)) {
        return std::unexpected(SystematicsError::InvalidOpeningAngle);
    }
    if (!(model.expectedSignal > 0.0 && model.expectedSignal <= kMaximumYield)) {
        return std::unexpected(SystematicsError::InvalidSignalYield);
    }
    if (!(model.expectedBackground > 0.0 && model.expectedBackground <= kMaximumYield)) {
        return std::unexpected(SystematicsError::InvalidBackgroundYield);
    }
    if (!(std::isfinite(model.backgroundSlope) &&
          std::abs(model.backgroundSlope) * (edges.back() - edges.front()) <= 500.0)) {
        return std::unexpected(SystematicsError::InvalidBackgroundSlope);
    }
    if (!std::ranges::all_of(model.relativeUncertainty, [](double delta) { return delta >= 0.0 && delta <= 1.0; })) {
        return std::unexpected(SystematicsError::InvalidUncertainty);
    }
    return {};
}

std::expected<ExpectedCounts, SystematicsError> expectedCounts(
    const PeakSearchModel& model, const NuisanceValues& nuisances) {
    if (!std::ranges::all_of(nuisances, [](double value) { return std::isfinite(value); })) {
        return std::unexpected(SystematicsError::InvalidUncertainty);
    }
    const auto prepared = prepare(model);
    if (!prepared) {
        return std::unexpected(prepared.error());
    }
    ExpectedCounts counts;
    fillCounts(*prepared, nuisances, counts.signal, counts.background);
    if (!std::ranges::all_of(counts.signal, [](double n) { return std::isfinite(n) && n >= 0; }) ||
        !std::ranges::all_of(counts.background, [](double n) { return std::isfinite(n) && n >= 0; })) {
        return std::unexpected(SystematicsError::InvalidUncertainty);
    }
    counts.signalFractionInRange = prepared->signalFractionInRange;
    return counts;
}

std::expected<ConstrainedFit, SystematicsError> fitPeakSearch(
    const PeakSearchModel& model, std::span<const std::uint64_t> observed, const FitOptions& options) {
    const auto prepared = prepare(model);
    if (!prepared) {
        return std::unexpected(prepared.error());
    }
    const auto counts = toCounts(model, observed);
    if (!counts) {
        return std::unexpected(counts.error());
    }
    if (!std::ranges::all_of(options.globalObservables, [](double value) { return std::isfinite(value); }) ||
        (options.fixedNuisances &&
         !std::ranges::all_of(*options.fixedNuisances, [](double value) { return std::isfinite(value); }))) {
        return std::unexpected(SystematicsError::InvalidUncertainty);
    }
    Fitter fitter{*prepared, *counts, options.globalObservables};
    return fitter.fit(options);
}

std::expected<SignalStrengthResult, SystematicsError> analyzeSignalStrength(
    const PeakSearchModel& model, std::span<const std::uint64_t> observed) {
    const auto prepared = prepare(model);
    if (!prepared) {
        return std::unexpected(prepared.error());
    }
    const auto counts = toCounts(model, observed);
    if (!counts) {
        return std::unexpected(counts.error());
    }
    const auto fits = fitObserved(*prepared, *counts);
    if (!fits) {
        return std::unexpected(fits.error());
    }
    SignalStrengthResult result{.bestFit = fits->freeFit, .backgroundOnlyFit = fits->backgroundOnly};
    result.discoveryStatistic = discoveryStatistic(fits->freeFit.logLikelihood, fits->backgroundOnly.logLikelihood);
    result.asymptoticLocalSignificance = std::sqrt(result.discoveryStatistic);
    result.asymptoticLocalPValue = upperTail(result.asymptoticLocalSignificance);

    Fitter fitter{*prepared, *counts, NuisanceValues{}};
    const double best = fits->freeFit.signalStrength;
    const double bestLogLikelihood = fits->freeFit.logLikelihood;
    std::optional<ConstrainedFit> warm = fits->freeFit;
    auto profiled = [&](double mu) -> std::expected<double, SystematicsError> {
        auto conditional = fitter.fit({.fixedSignalStrength = mu, .start = warm});
        if (!conditional) {
            return std::unexpected(conditional.error());
        }
        warm = *conditional;
        return std::max(0.0, 2.0 * (bestLogLikelihood - conditional->logLikelihood));
    };
    auto statisticalOnly = [&](double mu) -> std::expected<double, SystematicsError> {
        return std::max(0.0, 2.0 * (bestLogLikelihood - fitter.logLikelihood(mu, fits->freeFit.nuisances)));
    };
    const auto total = oneSigmaInterval(profiled, best, fits->freeFit.signalStrengthError);
    if (!total) {
        return std::unexpected(total.error());
    }
    const auto statistical = oneSigmaInterval(statisticalOnly, best, fits->freeFit.signalStrengthError);
    if (!statistical) {
        return std::unexpected(statistical.error());
    }
    result.total = total->uncertainty;
    result.statistical = statistical->uncertainty;
    result.systematic = {quadratureDifference(result.total.lower, result.statistical.lower),
                         quadratureDifference(result.total.upper, result.statistical.upper)};
    result.lowerEndAtBoundary = total->lowerAtBoundary;

    // Asimov data set: counts equal to the expectation at mu = 1 and nominal nuisances.
    ExpectedCounts nominal;
    fillCounts(*prepared, NuisanceValues{}, nominal.signal, nominal.background);
    std::vector<double> asimov(nominal.signal.size());
    for (std::size_t i = 0; i < asimov.size(); ++i) {
        asimov[i] = nominal.signal[i] + nominal.background[i];
    }
    const auto asimovFits = fitObserved(*prepared, asimov);
    if (!asimovFits) {
        return std::unexpected(asimovFits.error());
    }
    result.expectedSignificance = std::sqrt(
        discoveryStatistic(asimovFits->freeFit.logLikelihood, asimovFits->backgroundOnly.logLikelihood));
    return result;
}

std::expected<LikelihoodScan, SystematicsError> scanSignalStrength(
    const PeakSearchModel& model, std::span<const std::uint64_t> observed,
    double maximumSignalStrength, std::size_t pointCount, std::size_t quadratureOrder,
    std::stop_token stop, const SystematicsProgress& progress) {
    const auto prepared = prepare(model);
    if (!prepared) {
        return std::unexpected(prepared.error());
    }
    const auto counts = toCounts(model, observed);
    if (!counts) {
        return std::unexpected(counts.error());
    }
    if (!(std::isfinite(maximumSignalStrength) && maximumSignalStrength > 0.0)) {
        return std::unexpected(SystematicsError::InvalidSignalStrength);
    }
    if (pointCount < 2 || pointCount > kMaximumScanPoints) {
        return std::unexpected(SystematicsError::InvalidScan);
    }
    if (quadratureOrder < 2 || quadratureOrder > kMaximumQuadratureOrder) {
        return std::unexpected(SystematicsError::InvalidQuadratureOrder);
    }
    std::size_t nodeCount = 1;
    for (std::size_t i = 0; i < prepared->active.size(); ++i) {
        nodeCount *= quadratureOrder;
        if (nodeCount > kMaximumQuadratureNodes) {
            return std::unexpected(SystematicsError::InvalidQuadratureOrder);
        }
    }

    const auto fits = fitObserved(*prepared, *counts);
    if (!fits) {
        return std::unexpected(fits.error());
    }
    LikelihoodScan scan{.bestSignalStrength = fits->freeFit.signalStrength, .quadratureOrder = quadratureOrder,
                        .quadratureNodes = nodeCount, .maximumSignalStrength = maximumSignalStrength};
    scan.points.resize(pointCount);
    const std::size_t totalSteps = pointCount + nodeCount;
    Fitter fitter{*prepared, *counts, NuisanceValues{}};
    std::optional<ConstrainedFit> warm = fits->freeFit;
    for (std::size_t j = 0; j < pointCount; ++j) {
        if (stop.stop_requested()) {
            return std::unexpected(SystematicsError::Cancelled);
        }
        auto& point = scan.points[j];
        point.signalStrength = maximumSignalStrength * static_cast<double>(j) / static_cast<double>(pointCount - 1);
        auto conditional = fitter.fit({.fixedSignalStrength = point.signalStrength, .start = warm});
        if (!conditional) {
            return std::unexpected(conditional.error());
        }
        warm = *conditional;
        point.profiled = std::max(0.0, 2.0 * (fits->freeFit.logLikelihood - conditional->logLikelihood));
        point.statisticalOnly = std::max(0.0, 2.0 * (fits->freeFit.logLikelihood -
            fitter.logLikelihood(point.signalStrength, fits->freeFit.nuisances)));
        if (progress) {
            progress(j + 1, totalSteps);
        }
    }

    // Marginal likelihood: integral over the standard-normal priors by a product Gauss-Hermite rule.
    const auto rule = gaussHermite(quadratureOrder);
    const double inverseSqrtPi = 1.0 / std::sqrt(std::numbers::pi);
    std::vector<double> maxima(pointCount, -std::numeric_limits<double>::infinity());
    std::vector<double> sums(pointCount, 0.0);
    std::vector<std::size_t> digits(prepared->active.size(), 0);
    std::vector<double> signal;
    std::vector<double> background;
    for (std::size_t node = 0; node < nodeCount; ++node) {
        if (stop.stop_requested()) {
            return std::unexpected(SystematicsError::Cancelled);
        }
        NuisanceValues theta{};
        double logWeight = 0.0;
        for (std::size_t d = 0; d < digits.size(); ++d) {
            theta[prepared->active[d]] = std::numbers::sqrt2 * rule.nodes[digits[d]];
            logWeight += std::log(rule.weights[digits[d]] * inverseSqrtPi);
        }
        fillCounts(*prepared, theta, signal, background);
        for (std::size_t j = 0; j < pointCount; ++j) {
            const double value = logWeight + fitter.poissonLogLikelihood(scan.points[j].signalStrength, signal, background);
            if (!std::isfinite(value)) {
                continue;
            }
            if (value > maxima[j]) {
                sums[j] = sums[j] * std::exp(maxima[j] - value) + 1.0;
                maxima[j] = value;
            } else {
                sums[j] += std::exp(value - maxima[j]);
            }
        }
        for (std::size_t d = 0; d < digits.size(); ++d) {
            if (++digits[d] < quadratureOrder) {
                break;
            }
            digits[d] = 0;
        }
        if (progress) {
            progress(pointCount + node + 1, totalSteps);
        }
    }
    std::vector<double> logMarginal(pointCount);
    double largest = -std::numeric_limits<double>::infinity();
    for (std::size_t j = 0; j < pointCount; ++j) {
        logMarginal[j] = sums[j] > 0.0 ? maxima[j] + std::log(sums[j]) : -std::numeric_limits<double>::infinity();
        largest = std::max(largest, logMarginal[j]);
    }
    if (!std::isfinite(largest)) {
        return std::unexpected(SystematicsError::FitDidNotConverge);
    }
    for (std::size_t j = 0; j < pointCount; ++j) {
        scan.points[j].marginalised = std::isfinite(logMarginal[j])
            ? -2.0 * (logMarginal[j] - largest) : std::numeric_limits<double>::infinity();
    }

    // Posterior with a flat prior on [0, maximum]: trapezoidal cumulative integral on the grid.
    std::vector<double> cumulative(pointCount, 0.0);
    for (std::size_t j = 1; j < pointCount; ++j) {
        const double left = std::exp(logMarginal[j - 1] - largest);
        const double right = std::exp(logMarginal[j] - largest);
        cumulative[j] = cumulative[j - 1] + 0.5 * (left + right) *
            (scan.points[j].signalStrength - scan.points[j - 1].signalStrength);
    }
    const double normalisation = cumulative.back();
    scan.credibleUpperLimit95 = maximumSignalStrength;
    if (normalisation > 0.0) {
        const double target = 0.95 * normalisation;
        for (std::size_t j = 1; j < pointCount; ++j) {
            if (cumulative[j] >= target) {
                const double fraction = (target - cumulative[j - 1]) / (cumulative[j] - cumulative[j - 1]);
                scan.credibleUpperLimit95 = scan.points[j - 1].signalStrength +
                    fraction * (scan.points[j].signalStrength - scan.points[j - 1].signalStrength);
                break;
            }
        }
    }
    return scan;
}

std::expected<TestStatisticDistribution, SystematicsError> discoveryTestDistribution(
    const PeakSearchModel& model, std::span<const std::uint64_t> observed, std::size_t toyCount,
    std::uint64_t seed, std::stop_token stop, const SystematicsProgress& progress) {
    const auto prepared = prepare(model);
    if (!prepared) {
        return std::unexpected(prepared.error());
    }
    const auto counts = toCounts(model, observed);
    if (!counts) {
        return std::unexpected(counts.error());
    }
    if (toyCount < 1 || toyCount > kMaximumToys) {
        return std::unexpected(SystematicsError::InvalidToyCount);
    }
    const auto fits = fitObserved(*prepared, *counts);
    if (!fits) {
        return std::unexpected(fits.error());
    }
    TestStatisticDistribution result{
        .observedStatistic = discoveryStatistic(fits->freeFit.logLikelihood, fits->backgroundOnly.logLikelihood),
        .requested = toyCount,
        .seed = seed,
        .generatingNuisances = fits->backgroundOnly.nuisances};
    result.asymptoticPValue = upperTail(std::sqrt(result.observedStatistic));
    ExpectedCounts generating;
    fillCounts(*prepared, result.generatingNuisances, generating.signal, generating.background);
    result.nullStatistics.reserve(toyCount);
    NullToy toy;
    for (std::size_t t = 0; t < toyCount; ++t) {
        if (stop.stop_requested()) {
            return std::unexpected(SystematicsError::Cancelled);
        }
        drawNullToy(*prepared, generating.background, result.generatingNuisances, seed, t, toy);
        Fitter fitter{*prepared, toy.counts, toy.global};
        const auto backgroundOnly = fitter.fit({.fixedSignalStrength = 0.0});
        const auto freeFit = backgroundOnly ? fitter.fit({.start = *backgroundOnly}) : backgroundOnly;
        if (!freeFit || !backgroundOnly) {
            ++result.failedFits;
        } else {
            result.nullStatistics.push_back(discoveryStatistic(freeFit->logLikelihood, backgroundOnly->logLikelihood));
        }
        if (progress) {
            progress(t + 1, toyCount);
        }
    }
    const std::size_t converged = result.nullStatistics.size();
    if (converged == 0) {
        return std::unexpected(SystematicsError::FitDidNotConverge);
    }
    result.exceeding = static_cast<std::size_t>(std::ranges::count_if(
        result.nullStatistics, [&](double q) { return q >= result.observedStatistic; }));
    result.empiricalPValue = static_cast<double>(result.exceeding) / static_cast<double>(converged);
    result.empiricalPValueError = std::sqrt(result.empiricalPValue * (1.0 - result.empiricalPValue) /
                                            static_cast<double>(converged));
    return result;
}

std::expected<LookElsewhereResult, SystematicsError> lookElsewhere(
    const PeakSearchModel& model, std::span<const std::uint64_t> observed,
    double minimumMass, double maximumMass, std::size_t massPoints, std::size_t toyCount,
    std::uint64_t seed, std::stop_token stop, const SystematicsProgress& progress) {
    if (const auto valid = validate(model); !valid) {
        return std::unexpected(valid.error());
    }
    if (massPoints < 2 || massPoints > kMaximumScanPoints || !std::isfinite(minimumMass) ||
        !std::isfinite(maximumMass) || !(minimumMass < maximumMass) ||
        minimumMass < model.binEdges.front() || maximumMass > model.binEdges.back()) {
        return std::unexpected(SystematicsError::InvalidScan);
    }
    if (toyCount < 1 || toyCount > kMaximumToys) {
        return std::unexpected(SystematicsError::InvalidToyCount);
    }
    const auto counts = toCounts(model, observed);
    if (!counts) {
        return std::unexpected(counts.error());
    }
    std::vector<Prepared> grid;
    grid.reserve(massPoints);
    LookElsewhereResult result{.requested = toyCount, .seed = seed};
    result.scan.resize(massPoints);
    for (std::size_t j = 0; j < massPoints; ++j) {
        auto shifted = model;
        shifted.peakMass = minimumMass + (maximumMass - minimumMass) * static_cast<double>(j) /
            static_cast<double>(massPoints - 1);
        auto prepared = prepare(shifted);
        if (!prepared) {
            return std::unexpected(prepared.error());
        }
        grid.push_back(std::move(*prepared));
        result.scan[j].mass = shifted.peakMass;
    }

    // The background-only fit does not depend on the peak mass.
    const auto observedFits = fitObserved(grid.front(), *counts);
    if (!observedFits) {
        return std::unexpected(observedFits.error());
    }
    const auto& backgroundOnly = observedFits->backgroundOnly;
    for (std::size_t j = 0; j < massPoints; ++j) {
        Fitter fitter{grid[j], *counts, NuisanceValues{}};
        const auto freeFit = fitter.fit({});
        if (!freeFit) {
            return std::unexpected(freeFit.error());
        }
        auto& point = result.scan[j];
        point.statistic = discoveryStatistic(freeFit->logLikelihood, backgroundOnly.logLikelihood);
        point.localPValue = upperTail(std::sqrt(point.statistic));
        point.signalStrength = freeFit->signalStrength;
        if (point.statistic > result.scan[result.bestIndex].statistic) {
            result.bestIndex = j;
        }
    }
    result.maximumStatistic = result.scan[result.bestIndex].statistic;
    result.minimumLocalPValue = result.scan[result.bestIndex].localPValue;

    ExpectedCounts generating;
    fillCounts(grid.front(), backgroundOnly.nuisances, generating.signal, generating.background);
    result.nullMaxima.reserve(toyCount);
    NullToy toy;
    for (std::size_t t = 0; t < toyCount; ++t) {
        if (stop.stop_requested()) {
            return std::unexpected(SystematicsError::Cancelled);
        }
        drawNullToy(grid.front(), generating.background, backgroundOnly.nuisances, seed, t, toy);
        Fitter nullFitter{grid.front(), toy.counts, toy.global};
        const auto toyBackground = nullFitter.fit({.fixedSignalStrength = 0.0});
        bool failed = !toyBackground;
        double maximum = 0.0;
        for (std::size_t j = 0; j < massPoints && !failed; ++j) {
            Fitter fitter{grid[j], toy.counts, toy.global};
            const auto freeFit = fitter.fit({.start = *toyBackground});
            if (!freeFit) {
                failed = true;
                break;
            }
            maximum = std::max(maximum, discoveryStatistic(freeFit->logLikelihood, toyBackground->logLikelihood));
        }
        if (failed) {
            ++result.failedFits;
        } else {
            result.nullMaxima.push_back(maximum);
        }
        if (progress) {
            progress(t + 1, toyCount);
        }
    }
    const std::size_t converged = result.nullMaxima.size();
    if (converged == 0) {
        return std::unexpected(SystematicsError::FitDidNotConverge);
    }
    result.exceeding = static_cast<std::size_t>(std::ranges::count_if(
        result.nullMaxima, [&](double q) { return q >= result.maximumStatistic; }));
    result.globalPValue = static_cast<double>(result.exceeding) / static_cast<double>(converged);
    result.globalPValueError = std::sqrt(result.globalPValue * (1.0 - result.globalPValue) /
                                         static_cast<double>(converged));
    return result;
}

std::expected<std::vector<std::uint64_t>, SystematicsError> generatePseudoData(
    const PeakSearchModel& model, double signalStrength, std::uint64_t seed) {
    if (!(std::isfinite(signalStrength) && signalStrength >= 0.0)) {
        return std::unexpected(SystematicsError::InvalidSignalStrength);
    }
    const auto counts = expectedCounts(model, NuisanceValues{});
    if (!counts) {
        return std::unexpected(counts.error());
    }
    // A stream index that pseudo-experiments (0, 1, 2, ...) never reach.
    auto engine = seededEngine(seed, ~std::uint64_t{0});
    std::vector<std::uint64_t> data(counts->signal.size());
    for (std::size_t i = 0; i < data.size(); ++i) {
        const double mean = signalStrength * counts->signal[i] + counts->background[i];
        data[i] = mean > 0.0 ? std::poisson_distribution<std::uint64_t>{mean}(engine) : 0;
    }
    return data;
}

std::expected<BackgroundToy, SystematicsError> generateBackgroundToy(
    const PeakSearchModel& model, const NuisanceValues& generatingNuisances,
    std::uint64_t seed, std::uint64_t stream) {
    const auto prepared = prepare(model);
    if (!prepared) return std::unexpected(prepared.error());
    if (!std::ranges::all_of(generatingNuisances, [](double value) { return std::isfinite(value); })) {
        return std::unexpected(SystematicsError::InvalidUncertainty);
    }
    ExpectedCounts means;
    fillCounts(*prepared, generatingNuisances, means.signal, means.background);
    if (!std::ranges::all_of(means.background, [](double value) {
        return std::isfinite(value) && value >= 0.0 && value <= kMaximumYield;
    })) {
        return std::unexpected(SystematicsError::InvalidBackgroundYield);
    }
    NullToy toy;
    drawNullToy(*prepared, means.background, generatingNuisances, seed, stream, toy);
    BackgroundToy result;
    result.globalObservables = toy.global;
    for (const double count : toy.counts) {
        if (!std::isfinite(count) || count < 0.0 || count >= kMaximumExactCount) {
            return std::unexpected(SystematicsError::InvalidObservedCount);
        }
        result.counts.push_back(static_cast<std::uint64_t>(count));
    }
    return result;
}

GaussHermiteRule gaussHermite(std::size_t order) {
    // Newton iteration on the orthonormal Hermite recurrence (Golub-Welsch nodes, weights 2 / H'^2).
    GaussHermiteRule rule;
    if (order == 0) {
        return rule;
    }
    const auto n = static_cast<double>(order);
    rule.nodes.assign(order, 0.0);
    rule.weights.assign(order, 0.0);
    const double piToMinusQuarter = 1.0 / std::sqrt(std::sqrt(std::numbers::pi));
    const std::size_t half = (order + 1) / 2;
    double z = 0.0;
    for (std::size_t i = 0; i < half; ++i) {
        if (i == 0) {
            z = std::sqrt(2.0 * n + 1.0) - 1.85575 * std::pow(2.0 * n + 1.0, -0.16667);
        } else if (i == 1) {
            z -= 1.14 * std::pow(n, 0.426) / z;
        } else if (i == 2) {
            z = 1.86 * z - 0.86 * rule.nodes[0];
        } else if (i == 3) {
            z = 1.91 * z - 0.91 * rule.nodes[1];
        } else {
            z = 2.0 * z - rule.nodes[i - 2];
        }
        double derivative = 0.0;
        for (int iteration = 0; iteration < 100; ++iteration) {
            double p1 = piToMinusQuarter;
            double p2 = 0.0;
            for (std::size_t j = 0; j < order; ++j) {
                const double p3 = p2;
                p2 = p1;
                const auto jj = static_cast<double>(j);
                p1 = z * std::sqrt(2.0 / (jj + 1.0)) * p2 - std::sqrt(jj / (jj + 1.0)) * p3;
            }
            derivative = std::sqrt(2.0 * n) * p2;
            const double previous = z;
            z = previous - p1 / derivative;
            if (std::abs(z - previous) <= 3e-14) {
                break;
            }
        }
        rule.nodes[i] = z;
        rule.nodes[order - 1 - i] = -z;
        rule.weights[i] = 2.0 / (derivative * derivative);
        rule.weights[order - 1 - i] = rule.weights[i];
    }
    return rule;
}

double significanceFromPValue(double pValue) noexcept {
    if (!(pValue > 0.0 && pValue < 1.0)) {
        return std::numeric_limits<double>::quiet_NaN();
    }
    double low = -40.0;
    double high = 40.0;
    for (int i = 0; i < 200; ++i) {
        const double middle = 0.5 * (low + high);
        (upperTail(middle) > pValue ? low : high) = middle;
    }
    return 0.5 * (low + high);
}

} // namespace x17::statistics

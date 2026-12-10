#pragma once

// Binned e+e- invariant-mass peak search with systematic uncertainties.
//
// Expected counts in bin i:  lambda_i(mu, theta) = mu * s_i(theta) + b_i(theta)
// Each nuisance theta_k has a standard-normal (Gaussian) prior or auxiliary constraint, and acts
// through the log-normal response factor (1 + delta_k)^theta_k, where delta_k is the user's relative
// one-standard-deviation uncertainty (delta_k = 0 fixes the nuisance at its nominal value):
//   energyScale             peak position          m  -> m * (1 + delta_E)^theta_E
//   angularScale            peak position          m  -> m * sin(min(pi, alpha * (1 + delta_A)^theta_A) / 2) / sin(alpha / 2)
//                           (alpha: user-supplied reference opening angle, massless electrons)
//   resolution              Gaussian peak width    sigma -> sigma * (1 + delta_R)^theta_R
//   efficiency              signal yield           S  -> S * (1 + delta_eff)^theta_eff
//   backgroundNormalization background yield       B  -> B * (1 + delta_B)^theta_B
// The energy, angular and resolution nuisances act on the signal peak only; the background shape
// exp(-slope * m) is taken as given. Every model input is a user assumption, not experimental data.
// An optional fixed binned template replaces both shapes; only the two normalization nuisances
// are supported in that mode. Its mass cannot be changed without supplying a different template.

#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <functional>
#include <optional>
#include <span>
#include <stop_token>
#include <vector>

namespace x17::statistics {

enum class Nuisance : std::size_t {
    EnergyScale,
    AngularScale,
    Resolution,
    Efficiency,
    BackgroundNormalization,
};

inline constexpr std::size_t kNuisanceCount = 5;
inline constexpr std::array<Nuisance, kNuisanceCount> kNuisances{
    Nuisance::EnergyScale, Nuisance::AngularScale, Nuisance::Resolution,
    Nuisance::Efficiency, Nuisance::BackgroundNormalization};
using NuisanceValues = std::array<double, kNuisanceCount>;

[[nodiscard]] constexpr const char* name(Nuisance nuisance) noexcept {
    switch (nuisance) {
    case Nuisance::EnergyScale: return "energyScale";
    case Nuisance::AngularScale: return "angularScale";
    case Nuisance::Resolution: return "resolution";
    case Nuisance::Efficiency: return "efficiency";
    case Nuisance::BackgroundNormalization: return "backgroundNormalization";
    }
    return "unknown";
}

enum class SystematicsError {
    InvalidBinning,
    InvalidPeak,
    InvalidOpeningAngle,
    InvalidSignalYield,
    InvalidBackgroundYield,
    InvalidBackgroundSlope,
    InvalidCountTemplate,
    UnsupportedTemplateUncertainty,
    InvalidUncertainty,
    MismatchedBins,
    InvalidObservedCount,
    NoSignalInRange,
    FitDidNotConverge,
    InvalidSignalStrength,
    InvalidScan,
    InvalidQuadratureOrder,
    InvalidToyCount,
    InvalidRandomSeed,
    Cancelled,
};

[[nodiscard]] constexpr const char* describe(SystematicsError error) noexcept {
    switch (error) {
    case SystematicsError::InvalidBinning:
        return "Bin edges must be finite, strictly increasing and positive, with 1 to 1,000 bins.";
    case SystematicsError::InvalidPeak:
        return "The peak mass and resolution must be finite and strictly positive.";
    case SystematicsError::InvalidOpeningAngle:
        return "The reference opening angle must be strictly between 0 and 180 degrees.";
    case SystematicsError::InvalidSignalYield:
        return "The expected signal yield must be strictly positive and at most 1e12 events.";
    case SystematicsError::InvalidBackgroundYield:
        return "The expected background yield must be strictly positive and at most 1e12 events.";
    case SystematicsError::InvalidBackgroundSlope:
        return "The background slope must be finite, with |slope| x (bin range) at most 500.";
    case SystematicsError::InvalidCountTemplate:
        return "A fixed template must match its mass and bins, have nonnegative signal, strictly positive background in every bin, positive totals <= 1e12 and signal acceptance in (0,1].";
    case SystematicsError::UnsupportedTemplateUncertainty:
        return "Fixed templates support only signal-efficiency and background-normalization uncertainties; energy, angle and resolution uncertainties require varied response templates and must be explicitly zero.";
    case SystematicsError::InvalidUncertainty:
        return "Relative systematic uncertainties must be finite, from 0 to 1 (0 to 100 %).";
    case SystematicsError::MismatchedBins:
        return "The number of observed counts must equal the number of bins.";
    case SystematicsError::InvalidObservedCount:
        return "Observed counts must be exact, non-negative integers below 2^53.";
    case SystematicsError::NoSignalInRange:
        return "The signal peak places less than 1e-9 of its yield inside the bin range.";
    case SystematicsError::FitDidNotConverge:
        return "The constrained likelihood fit did not converge.";
    case SystematicsError::InvalidSignalStrength:
        return "Signal strengths must be finite and non-negative, with a positive scan maximum.";
    case SystematicsError::InvalidScan:
        return "Scans need 2 to 1,000 points over a finite, increasing range inside the bin range.";
    case SystematicsError::InvalidQuadratureOrder:
        return "The Gauss-Hermite order must be 2 to 20, with at most 50,000 product nodes.";
    case SystematicsError::InvalidToyCount:
        return "The pseudo-experiment count must be between 1 and 1,000,000.";
    case SystematicsError::InvalidRandomSeed:
        return "The random seed must be an integer from 0 to 2^53 - 1.";
    case SystematicsError::Cancelled:
        return "The calculation was cancelled; no complete result is available.";
    }
    return "Unknown systematics error.";
}

struct BinnedCountTemplate {
    double mass{};
    std::vector<double> signal;
    std::vector<double> background;
    double signalAcceptance{};
};

/// Binned peak-search model; legacy shape parameters are unused when countTemplate is present.
struct PeakSearchModel {
    std::vector<double> binEdges;            ///< reconstructed invariant mass, MeV/c^2, strictly increasing
    double peakMass{};                       ///< hypothetical peak position, MeV/c^2
    double peakResolution{};                 ///< Gaussian standard deviation, MeV/c^2
    double referenceOpeningAngleDegrees{};   ///< opening angle at which angularScale acts
    double expectedSignal{};                 ///< signal events at mu = 1, before the bin-range cut
    double expectedBackground{};             ///< background events inside the bin range
    double backgroundSlope{};                ///< background density proportional to exp(-slope * m); 0 = uniform
    NuisanceValues relativeUncertainty{};    ///< delta_k: 1-sigma relative uncertainties (0 = fixed)
    std::optional<BinnedCountTemplate> countTemplate;
};

[[nodiscard]] std::expected<void, SystematicsError> validate(const PeakSearchModel& model);

struct ExpectedCounts {
    std::vector<double> signal;       ///< s_i(theta) at mu = 1
    std::vector<double> background;   ///< b_i(theta)
    double signalFractionInRange{};   ///< nominal Gaussian fraction, or fixed-template acceptance including losses
};

[[nodiscard]] std::expected<ExpectedCounts, SystematicsError> expectedCounts(
    const PeakSearchModel& model, const NuisanceValues& nuisances);

struct ConstrainedFit {
    double signalStrength{};
    NuisanceValues nuisances{};       ///< post-fit theta_k, in units of the prior width
    double logLikelihood{};           ///< sum_i [n_i ln lambda_i - lambda_i - ln n_i!] - sum_k (theta_k - g_k)^2 / 2
    double signalStrengthError{};     ///< sqrt((F^-1)_mu,mu) from the expected Fisher information (0 if mu fixed)
    std::size_t iterations{};
    bool signalStrengthAtBoundary{};  ///< the free fit stopped at mu = 0
};

struct FitOptions {
    std::optional<double> fixedSignalStrength;   ///< conditional fit when set
    std::optional<NuisanceValues> fixedNuisances; ///< statistical-only evaluation when set
    NuisanceValues globalObservables{};          ///< auxiliary-measurement centres g_k (0 for the observed data)
    std::optional<ConstrainedFit> start;         ///< warm start
};

/// Maximum-likelihood fit with mu >= 0 (Levenberg-Marquardt on the expected Fisher information).
[[nodiscard]] std::expected<ConstrainedFit, SystematicsError> fitPeakSearch(
    const PeakSearchModel& model, std::span<const std::uint64_t> observed, const FitOptions& options = {});

struct AsymmetricUncertainty {
    double lower{};   ///< distance from the best fit to the lower end of the 68.27 % interval
    double upper{};   ///< distance from the best fit to the upper end
};

struct SignalStrengthResult {
    ConstrainedFit bestFit;
    ConstrainedFit backgroundOnlyFit;          ///< conditional fit at mu = 0
    double discoveryStatistic{};               ///< q0 = 2 [l(mu_hat, theta_hat) - l(0, theta_hat_hat)]
    double asymptoticLocalPValue{};            ///< 1 - Phi(sqrt(q0)) (Wilks/Chernoff, mu >= 0)
    double asymptoticLocalSignificance{};      ///< sqrt(q0)
    AsymmetricUncertainty total;               ///< profile likelihood, -2 Delta l = 1
    AsymmetricUncertainty statistical;         ///< nuisances fixed at their best-fit values
    AsymmetricUncertainty systematic;          ///< sqrt(total^2 - statistical^2), per side
    bool lowerEndAtBoundary{};                 ///< the total interval is truncated at mu = 0
    double expectedSignificance{};             ///< Asimov sqrt(q0_A) for mu = 1 and nominal nuisances
};

[[nodiscard]] std::expected<SignalStrengthResult, SystematicsError> analyzeSignalStrength(
    const PeakSearchModel& model, std::span<const std::uint64_t> observed);

using SystematicsProgress = std::function<void(std::size_t completed, std::size_t requested)>;

struct LikelihoodScanPoint {
    double signalStrength{};
    double profiled{};          ///< -2 Delta l, nuisances profiled
    double statisticalOnly{};   ///< -2 Delta l, nuisances fixed at the best fit
    double marginalised{};      ///< -2 ln[L_marg(mu) / max_grid L_marg]; Gaussian priors integrated out
};

struct LikelihoodScan {
    std::vector<LikelihoodScanPoint> points;
    double bestSignalStrength{};
    std::size_t quadratureOrder{};
    std::size_t quadratureNodes{};
    double credibleUpperLimit95{};       ///< flat prior on [0, maximum], trapezoidal on the grid
    double maximumSignalStrength{};
};

[[nodiscard]] std::expected<LikelihoodScan, SystematicsError> scanSignalStrength(
    const PeakSearchModel& model, std::span<const std::uint64_t> observed,
    double maximumSignalStrength, std::size_t pointCount, std::size_t quadratureOrder,
    std::stop_token stop = {}, const SystematicsProgress& progress = {});

inline constexpr std::size_t kMaximumToys = 1'000'000;

struct TestStatisticDistribution {
    std::vector<double> nullStatistics;      ///< q0 of each converged background-only pseudo-experiment
    double observedStatistic{};
    std::size_t requested{};
    std::size_t failedFits{};                ///< pseudo-experiments excluded because a fit did not converge
    std::size_t exceeding{};                 ///< converged pseudo-experiments with q0 >= observed
    double empiricalPValue{};
    double empiricalPValueError{};           ///< binomial Monte Carlo standard error
    double asymptoticPValue{};
    std::uint64_t seed{};
    NuisanceValues generatingNuisances{};    ///< theta_hat_hat(mu = 0) used to generate the pseudo-data
};

/// Background-only pseudo-experiments: counts ~ Poisson(lambda(0, theta_hat_hat)), global observables
/// g_k ~ N(theta_hat_hat_k, 1); each is refitted to build the q0 distribution.
[[nodiscard]] std::expected<TestStatisticDistribution, SystematicsError> discoveryTestDistribution(
    const PeakSearchModel& model, std::span<const std::uint64_t> observed, std::size_t toyCount,
    std::uint64_t seed, std::stop_token stop = {}, const SystematicsProgress& progress = {});

struct MassScanPoint {
    double mass{};
    double statistic{};          ///< local q0
    double localPValue{};        ///< asymptotic 1 - Phi(sqrt(q0))
    double signalStrength{};
};

struct LookElsewhereResult {
    std::vector<MassScanPoint> scan;
    std::size_t bestIndex{};
    double maximumStatistic{};
    double minimumLocalPValue{};
    std::vector<double> nullMaxima;          ///< max over the mass grid of q0 for each converged H0 pseudo-experiment
    std::size_t requested{};
    std::size_t failedFits{};
    std::size_t exceeding{};
    double globalPValue{};
    double globalPValueError{};
    std::uint64_t seed{};
};

/// Local q0 on a mass grid and the global p-value of its maximum from background-only
/// pseudo-experiments refitted on the same grid (look-elsewhere effect).
[[nodiscard]] std::expected<LookElsewhereResult, SystematicsError> lookElsewhere(
    const PeakSearchModel& model, std::span<const std::uint64_t> observed,
    double minimumMass, double maximumMass, std::size_t massPoints, std::size_t toyCount,
    std::uint64_t seed, std::stop_token stop = {}, const SystematicsProgress& progress = {});

/// Pseudo-data drawn from the model at the given signal strength and nominal nuisances (SIMULATION).
[[nodiscard]] std::expected<std::vector<std::uint64_t>, SystematicsError> generatePseudoData(
    const PeakSearchModel& model, double signalStrength, std::uint64_t seed);

struct BackgroundToy {
    std::vector<std::uint64_t> counts;
    NuisanceValues globalObservables{};
};

/// Reuses the null-toy sampler for independently seeded channels in a joint likelihood.
[[nodiscard]] std::expected<BackgroundToy, SystematicsError> generateBackgroundToy(
    const PeakSearchModel& model, const NuisanceValues& generatingNuisances,
    std::uint64_t seed, std::uint64_t stream);

/// Gauss-Hermite nodes and weights for the weight exp(-x^2) (sum of weights = sqrt(pi)).
struct GaussHermiteRule {
    std::vector<double> nodes;
    std::vector<double> weights;
};
[[nodiscard]] GaussHermiteRule gaussHermite(std::size_t order);

/// One-sided Gaussian significance Z with 1 - Phi(Z) = p, for p in (0, 1).
[[nodiscard]] double significanceFromPValue(double pValue) noexcept;

} // namespace x17::statistics

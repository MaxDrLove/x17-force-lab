#include "diagnostics/ValidationSuite.h"

#include "physics/Constants.h"
#include "physics/FourVector.h"
#include "physics/InteractionRange.h"
#include "physics/TwoBodyDecay.h"
#include "simulation/Experiment.h"
#include "simulation/MonteCarloEngine.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <format>
#include <limits>
#include <numbers>
#include <random>

namespace x17::diagnostics {

namespace {

using physics::FourVector;

constexpr std::size_t kinematicSampleEvents = 10'000;
constexpr double kinematicSampleKineticEnergyMeV = 50.0;
constexpr std::array<std::size_t, 3> convergenceSampleSizes{1'000, 10'000, 100'000};
constexpr std::size_t lorentzSamplePairs = 1'000;

std::string scientific(double value) { return std::format("{:.3e}", value); }

ValidationResult makeResult(ValidationKind kind, std::string figure, double measured, double pass, double fail,
                            std::string details) {
    return {kind, classify(measured, pass, fail), std::move(figure), measured, pass, fail, std::move(details)};
}

double worse(double current, double candidate) noexcept {
    if (!std::isfinite(candidate)) {
        return std::numeric_limits<double>::infinity();
    }
    return std::max(current, candidate);
}

std::expected<simulation::MonteCarloResult, ValidationError> generate(
    const ValidationSuiteOptions& options, std::size_t events, std::uint64_t seed,
    simulation::AngularSampling sampling, physics::BosonSpinParity spin, physics::PolarizationState polarization,
    double kineticEnergyMeV, simulation::ParentDirectionMode direction, std::stop_token stopToken) {
    const auto parent = simulation::parentFourMomentum(core::Mass{options.parentMassMeV},
                                                       core::Energy{kineticEnergyMeV});
    if (!parent) {
        return std::unexpected(ValidationError::EngineFailure);
    }
    simulation::MonteCarloOptions run;
    run.parent = *parent;
    run.numberOfEvents = events;
    run.randomSeed = seed;
    run.threadCount = options.threadCount;
    run.angularSampling = sampling;
    run.spinParity = spin;
    run.polarization = polarization;
    run.parentDirection = direction;
    auto result = simulation::MonteCarloEngine::run(run, stopToken);
    if (!result) {
        return std::unexpected(ValidationError::EngineFailure);
    }
    if (result->status == simulation::MonteCarloStatus::Cancelled || stopToken.stop_requested()) {
        return std::unexpected(ValidationError::Cancelled);
    }
    return std::move(*result);
}

std::expected<simulation::MonteCarloResult, ValidationError> kinematicSample(
    const ValidationSuiteOptions& options, std::stop_token stopToken) {
    return generate(options, kinematicSampleEvents, options.randomSeed,
                    simulation::AngularSampling::SpinPolarizationModel, options.spinParity,
                    physics::PolarizationState::Unpolarized, kinematicSampleKineticEnergyMeV,
                    simulation::ParentDirectionMode::IsotropicInLab, stopToken);
}

std::string kinematicSampleDescription(const ValidationSuiteOptions& options) {
    return std::format("{} X -> e+e- events, m_X = {} MeV/c^2, {}, unpolarized, T_X = {} MeV in isotropic lab "
                       "directions, seed {}",
                       kinematicSampleEvents, options.parentMassMeV, physics::displayName(options.spinParity),
                       kinematicSampleKineticEnergyMeV, options.randomSeed);
}

std::expected<ValidationResult, ValidationError> energyMomentumConservation(
    const ValidationSuiteOptions& options, std::stop_token stopToken) {
    const auto sample = kinematicSample(options, stopToken);
    if (!sample) {
        return std::unexpected(sample.error());
    }
    double worst = 0.0;
    for (const auto& event : sample->events) {
        const FourVector difference = event.electron + event.positron - event.parent;
        const double scale = event.parent.energy().value();
        worst = worse(worst, std::max({std::abs(difference.energy().value()), std::abs(difference.px().value()),
                                       std::abs(difference.py().value()), std::abs(difference.pz().value())}) /
                                 scale);
    }
    return makeResult(ValidationKind::EnergyMomentumConservation,
                      "max over events and components of |p_e- + p_e+ - p_X| / E_X (truth level)", worst, 1e-12,
                      1e-9, kinematicSampleDescription(options));
}

std::expected<ValidationResult, ValidationError> invariantMassRecovery(
    const ValidationSuiteOptions& options, std::stop_token stopToken) {
    const auto sample = kinematicSample(options, stopToken);
    if (!sample) {
        return std::unexpected(sample.error());
    }
    double worst = 0.0;
    for (const auto& event : sample->events) {
        worst = worse(worst, std::abs(event.reconstructedMass.value() - options.parentMassMeV) / options.parentMassMeV);
    }
    return makeResult(ValidationKind::InvariantMassRecovery,
                      "max |m_ee - m_X| / m_X before detector smearing", worst, 1e-10, 1e-6,
                      kinematicSampleDescription(options));
}

std::expected<ValidationResult, ValidationError> lorentzInvariance(
    const ValidationSuiteOptions& options, std::stop_token stopToken) {
    std::mt19937_64 generator{options.randomSeed};
    std::uniform_real_distribution<double> massDistribution{0.0, 20.0};
    std::uniform_real_distribution<double> momentumDistribution{-50.0, 50.0};
    std::uniform_real_distribution<double> unitDistribution{-1.0, 1.0};
    std::uniform_real_distribution<double> speedDistribution{0.0, 0.99};

    const auto randomVector = [&]() -> std::expected<FourVector, ValidationError> {
        const auto vector = FourVector::fromMassAndMomentum(
            core::Mass{massDistribution(generator)}, core::Momentum{momentumDistribution(generator)},
            core::Momentum{momentumDistribution(generator)}, core::Momentum{momentumDistribution(generator)});
        if (!vector) {
            return std::unexpected(ValidationError::EngineFailure);
        }
        return *vector;
    };

    double productDeviation = 0.0;
    double roundTripDeviation = 0.0;
    for (std::size_t i = 0; i < lorentzSamplePairs; ++i) {
        if (stopToken.stop_requested()) {
            return std::unexpected(ValidationError::Cancelled);
        }
        const auto p = randomVector();
        const auto q = randomVector();
        if (!p || !q) {
            return std::unexpected(ValidationError::EngineFailure);
        }
        physics::Vector3 direction{};
        double norm = 0.0;
        do {
            direction = {unitDistribution(generator), unitDistribution(generator), unitDistribution(generator)};
            norm = direction.norm();
        } while (norm < 1e-3 || norm > 1.0);
        const auto boost = physics::BoostVector::create(direction / norm * speedDistribution(generator));
        if (!boost) {
            return std::unexpected(ValidationError::EngineFailure);
        }
        const FourVector pBoosted = p->boosted(*boost);
        const FourVector qBoosted = q->boosted(*boost);
        const double gamma = boost->gamma();
        const double scale = p->energy().value() * q->energy().value() * gamma * gamma;
        productDeviation = worse(productDeviation, std::abs(pBoosted.dot(qBoosted) - p->dot(*q)) / scale);

        const FourVector back = pBoosted.boosted(boost->inverse());
        const FourVector difference = back - *p;
        roundTripDeviation = worse(roundTripDeviation,
            std::max({std::abs(difference.energy().value()), std::abs(difference.px().value()),
                      std::abs(difference.py().value()), std::abs(difference.pz().value())}) /
                (p->energy().value() * gamma * gamma));
    }
    const double measured = std::max(productDeviation, roundTripDeviation);
    return makeResult(ValidationKind::LorentzInvariance,
                      "max of |p'.q' - p.q| / (E_p E_q gamma^2) and |B(-beta) B(beta) p - p| / (E_p gamma^2)",
                      measured, 1e-12, 1e-9,
                      std::format("{} random pairs, m in [0, 20] MeV/c^2, p in [-50, 50]^3 MeV/c, |beta| < 0.99, "
                                  "std::mt19937_64 seed {}; Minkowski product {}, boost round trip {}",
                                  lorentzSamplePairs, options.randomSeed, scientific(productDeviation),
                                  scientific(roundTripDeviation)));
}

std::expected<ValidationResult, ValidationError> monteCarloConvergence(
    const ValidationSuiteOptions& options, std::stop_token stopToken) {
    struct Model {
        std::string_view label;
        simulation::AngularSampling sampling;
        physics::BosonSpinParity spin;
        physics::PolarizationState polarization;
        double expected;   // <cos^2 theta>
        double variance;   // Var(cos^2 theta)
    };
    // Isotropic: <c^2> = 1/3, Var = 1/5 - 1/9 = 4/45. Axial m = 0, W = sin^2: <c^2> = 1/5,
    // <c^4> = 3/35, Var = 3/35 - 1/25 = 8/175.
    const Model models[] = {
        {"isotropic", simulation::AngularSampling::IsotropicPhaseSpaceApproximation, physics::BosonSpinParity::Vector,
         physics::PolarizationState::Unpolarized, 1.0 / 3.0, 4.0 / 45.0},
        {"axial vector m = 0", simulation::AngularSampling::SpinPolarizationModel,
         physics::BosonSpinParity::AxialVector, physics::PolarizationState::Longitudinal, 1.0 / 5.0, 8.0 / 175.0},
    };
    double worst = 0.0;
    std::string details;
    std::uint64_t seedOffset = 0;
    for (const auto& model : models) {
        details += std::format("{}{} (<cos^2> = {:.6f}):", details.empty() ? "" : "; ", model.label, model.expected);
        bool firstSize = true;
        for (const auto events : convergenceSampleSizes) {
            const auto sample = generate(options, events, options.randomSeed + seedOffset++, model.sampling,
                                         model.spin, model.polarization, 0.0,
                                         simulation::ParentDirectionMode::AsGiven, stopToken);
            if (!sample) {
                return std::unexpected(sample.error());
            }
            double sum = 0.0;
            for (const auto& event : sample->events) {
                sum += event.restFrameCosTheta * event.restFrameCosTheta;
            }
            const double mean = sum / static_cast<double>(events);
            const double sigma = std::sqrt(model.variance / static_cast<double>(events));
            const double z = std::abs(mean - model.expected) / sigma;
            worst = worse(worst, z);
            details += std::format("{} N = {}: |mean - expected| = {} ({:.2f} sigma)", firstSize ? "" : ",", events,
                                   scientific(std::abs(mean - model.expected)), z);
            firstSize = false;
        }
    }
    details += std::format("; base seed {}, one seed per sample", options.randomSeed);
    return makeResult(ValidationKind::MonteCarloConvergence,
                      "largest |<cos^2 theta>_N - expected| / sigma_N, sigma_N = sqrt(Var / N)", worst, 3.0, 5.0,
                      std::move(details));
}

std::expected<ValidationResult, ValidationError> knownLimits(const ValidationSuiteOptions& options) {
    double worst = 0.0;
    std::string details;
    const auto record = [&](std::string_view label, double deviation) {
        worst = worse(worst, deviation);
        details += std::format("{}{}: {}", details.empty() ? "" : "; ", label, scientific(deviation));
    };

    const auto range = physics::interactionRange(core::Mass{physics::constants::hbarC_MeV_fm});
    if (!range) {
        return std::unexpected(ValidationError::EngineFailure);
    }
    record("lambda(m = hbar c) = 1 fm", std::abs(range->value() - 1.0));

    constexpr double heavyMass = 1.0e6;
    constexpr double coupling = 1.0e-3;
    const auto heavy = physics::electronPairWidth(physics::BosonSpinParity::Vector, core::Mass{heavyMass},
                                                  core::Coupling{coupling});
    if (!heavy) {
        return std::unexpected(ValidationError::EngineFailure);
    }
    const double heavyLimit = coupling * coupling * heavyMass / (12.0 * std::numbers::pi);
    record("vector Gamma_ee -> g^2 m / (12 pi) for m = 1e6 MeV", std::abs(heavy->value() / heavyLimit - 1.0));

    const auto atRest = FourVector::atRest(physics::constants::electronPairThreshold);
    const auto direction = physics::UnitDirection3::create({0.0, 0.0, 1.0});
    if (!atRest || !direction) {
        return std::unexpected(ValidationError::EngineFailure);
    }
    const auto threshold = physics::TwoBodyDecay::toElectronPair(*atRest, *direction);
    if (!threshold) {
        return std::unexpected(ValidationError::EngineFailure);
    }
    record("|p_e| / m_e at m_X = 2 m_e",
           threshold->electron.momentum().value() / physics::constants::electronMass.value());

    const auto beta = physics::electronRestFrameBeta(core::Mass{options.parentMassMeV});
    if (!beta) {
        return std::unexpected(ValidationError::EngineFailure);
    }
    double isotropy = 0.0;
    for (const auto spin : {physics::BosonSpinParity::Vector, physics::BosonSpinParity::AxialVector}) {
        const auto longitudinal = physics::DecayAngularModel::create(spin, physics::PolarizationState::Longitudinal);
        const auto transverse = physics::DecayAngularModel::create(spin, physics::PolarizationState::Transverse);
        if (!longitudinal || !transverse) {
            return std::unexpected(ValidationError::EngineFailure);
        }
        const double reference = longitudinal->weight(0.0, *beta) + 2.0 * transverse->weight(0.0, *beta);
        for (int step = 0; step <= 40; ++step) {
            const double c = -1.0 + 0.05 * step;
            const double sum = longitudinal->weight(c, *beta) + 2.0 * transverse->weight(c, *beta);
            isotropy = worse(isotropy, std::abs(sum - reference) / reference);
        }
    }
    record("spin-1 sum over m is isotropic (V and A)", isotropy);

    return makeResult(ValidationKind::KnownLimitTests, "largest relative deviation from the analytic limits", worst,
                      1e-12, 1e-9, std::move(details));
}

bool validOptions(const ValidationSuiteOptions& options) noexcept {
    return std::isfinite(options.parentMassMeV) &&
           options.parentMassMeV >= physics::constants::electronPairThreshold.value() && options.threadCount > 0;
}

} // namespace

ValidationStatus classify(double measured, double passTolerance, double failTolerance) noexcept {
    if (!std::isfinite(measured) || measured > failTolerance) {
        return ValidationStatus::Fail;
    }
    return measured <= passTolerance ? ValidationStatus::Pass : ValidationStatus::Warning;
}

std::expected<ValidationResult, ValidationError> ValidationSuite::run(
    ValidationKind kind, const ValidationSuiteOptions& options, std::stop_token stopToken) {
    if (!validOptions(options)) {
        return std::unexpected(ValidationError::InvalidOptions);
    }
    if (stopToken.stop_requested()) {
        return std::unexpected(ValidationError::Cancelled);
    }
    switch (kind) {
    case ValidationKind::EnergyMomentumConservation: return energyMomentumConservation(options, stopToken);
    case ValidationKind::InvariantMassRecovery: return invariantMassRecovery(options, stopToken);
    case ValidationKind::LorentzInvariance: return lorentzInvariance(options, stopToken);
    case ValidationKind::MonteCarloConvergence: return monteCarloConvergence(options, stopToken);
    case ValidationKind::KnownLimitTests: return knownLimits(options);
    }
    return std::unexpected(ValidationError::InvalidOptions);
}

std::expected<std::vector<ValidationResult>, ValidationError> ValidationSuite::run(
    const ValidationSuiteOptions& options, std::stop_token stopToken, const ProgressCallback& progress) {
    if (!validOptions(options)) {
        return std::unexpected(ValidationError::InvalidOptions);
    }
    std::vector<ValidationResult> results;
    results.reserve(validationKindCount);
    if (progress) {
        progress(0, validationKindCount);
    }
    for (std::size_t index = 0; index < validationKindCount; ++index) {
        auto result = run(static_cast<ValidationKind>(index), options, stopToken);
        if (!result) {
            return std::unexpected(result.error());
        }
        results.push_back(std::move(*result));
        if (progress) {
            progress(index + 1, validationKindCount);
        }
    }
    return results;
}

} // namespace x17::diagnostics

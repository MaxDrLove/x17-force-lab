#include "physics/IPCModel.h"

#include "physics/Constants.h"

#include <cmath>

namespace x17::physics {

namespace {

constexpr std::size_t kMaximumBinCount = 4096;

[[nodiscard]] bool validMultipolarity(IpcMultipolarity multipolarity) noexcept {
    switch (multipolarity) {
    case IpcMultipolarity::E0:
    case IpcMultipolarity::E1:
    case IpcMultipolarity::M1:
        return true;
    }
    return false;
}

[[nodiscard]] double multipoleOrder(IpcMultipolarity multipolarity) noexcept {
    return multipolarity == IpcMultipolarity::E0 ? 0.0 : 1.0;
}

[[nodiscard]] double phaseSpaceFactor(double recoilMomentum, double initialMass) noexcept {
    return recoilMomentum / initialMass;
}

[[nodiscard]] double pairCreationFactor(
    double beta, double electronMass, double pairMass) noexcept {
    const double massSquared = pairMass * pairMass;
    return beta * (1.0 + 2.0 * electronMass * electronMass / massSquared) / pairMass;
}

[[nodiscard]] double transitionAmplitude(
    double reducedAmplitude, double dimensionlessMomentum, double order) noexcept {
    return reducedAmplitude * std::pow(dimensionlessMomentum, order);
}

[[nodiscard]] double detectorAcceptanceFactor(double constantAcceptance) noexcept {
    return constantAcceptance;
}

[[nodiscard]] double uniformSphereFormFactor(double momentumTransferMeV, double radiusFm) noexcept {
    const double x = momentumTransferMeV * radiusFm / constants::hbarC_MeV_fm;
    if (std::abs(x) < 1e-3) {
        const double xSquared = x * x;
        return 1.0 - xSquared / 10.0 + xSquared * xSquared / 280.0;
    }
    return 3.0 * (std::sin(x) - x * std::cos(x)) / (x * x * x);
}

} // namespace

std::expected<IpcResult, IpcError> IPCModel::calculate(const IpcOptions& options) {
    if (!validMultipolarity(options.multipolarity)) {
        return std::unexpected(IpcError::InvalidMultipolarity);
    }
    const double transitionEnergy = options.transitionEnergy.value();
    if (!std::isfinite(transitionEnergy) || transitionEnergy <= 0.0) {
        return std::unexpected(IpcError::InvalidTransitionEnergy);
    }
    const double threshold = constants::electronPairThreshold.value();
    if (transitionEnergy <= threshold) {
        return std::unexpected(IpcError::BelowThreshold);
    }
    const double finalMass = options.finalNucleusMass.value();
    if (!std::isfinite(finalMass) || finalMass <= 0.0) {
        return std::unexpected(IpcError::InvalidNucleusMass);
    }
    const double radius = options.chargeRadius.value();
    if (!std::isfinite(radius) || radius <= 0.0) {
        return std::unexpected(IpcError::InvalidNuclearRadius);
    }
    if (!std::isfinite(options.reducedTransitionAmplitude) ||
        options.reducedTransitionAmplitude < 0.0) {
        return std::unexpected(IpcError::InvalidTransitionAmplitude);
    }
    if (!std::isfinite(options.detectorAcceptance) ||
        options.detectorAcceptance < 0.0 || options.detectorAcceptance > 1.0) {
        return std::unexpected(IpcError::InvalidDetectorAcceptance);
    }
    if (options.binCount == 0 || options.binCount > kMaximumBinCount) {
        return std::unexpected(IpcError::InvalidBinCount);
    }

    const double initialMass = finalMass + transitionEnergy;
    const double pairMassMinimum = threshold;
    const double pairMassRange = transitionEnergy - pairMassMinimum;
    const double binWidth = pairMassRange / static_cast<double>(options.binCount);
    const double electronMass = constants::electronMass.value();
    const double amplitudePower = multipoleOrder(options.multipolarity);
    const double amplitudeSquared = options.reducedTransitionAmplitude *
        options.reducedTransitionAmplitude;
    if (!std::isfinite(initialMass) || !std::isfinite(binWidth) ||
        !std::isfinite(amplitudeSquared)) {
        return std::unexpected(IpcError::NonFiniteResult);
    }

    IpcResult result{
        .multipolarity = options.multipolarity,
        .transitionEnergy = options.transitionEnergy,
        .finalNucleusMass = options.finalNucleusMass,
        .chargeRadius = options.chargeRadius,
        .detectorAcceptance = options.detectorAcceptance,
        .spectrum = {}};
    result.spectrum.reserve(options.binCount);
    for (std::size_t index = 0; index < options.binCount; ++index) {
        const double pairMass = pairMassMinimum +
            (static_cast<double>(index) + 0.5) * binWidth;
        const double massSquared = pairMass * pairMass;
        const double betaSquared = 1.0 - 4.0 * electronMass * electronMass / massSquared;
        const double recoilFactor = transitionEnergy * transitionEnergy - massSquared;
        const double recoilMassFactor =
            (2.0 * finalMass + transitionEnergy) * (2.0 * finalMass + transitionEnergy) -
            massSquared;
        const double momentumSquared = recoilFactor * recoilMassFactor /
            (4.0 * initialMass * initialMass);
        if (!std::isfinite(betaSquared) || !std::isfinite(momentumSquared) ||
            betaSquared < 0.0 || momentumSquared < 0.0) {
            return std::unexpected(IpcError::NonFiniteResult);
        }

        const double beta = std::sqrt(betaSquared);
        const double recoilMomentum = std::sqrt(momentumSquared);
        const double dimensionlessMomentum =
            recoilMomentum * radius / constants::hbarC_MeV_fm;
        const double formFactor = uniformSphereFormFactor(recoilMomentum, radius);
        const double amplitude = transitionAmplitude(
            options.reducedTransitionAmplitude, dimensionlessMomentum, amplitudePower);
        const double producedDensity = phaseSpaceFactor(recoilMomentum, initialMass) *
            pairCreationFactor(beta, electronMass, pairMass) *
            amplitude * amplitude * formFactor * formFactor;
        const double acceptedDensity =
            producedDensity * detectorAcceptanceFactor(options.detectorAcceptance);
        if (!std::isfinite(producedDensity) || !std::isfinite(acceptedDensity)) {
            return std::unexpected(IpcError::NonFiniteResult);
        }

        result.spectrum.push_back({
            .pairInvariantMass = core::Mass{pairMass},
            .producedDensityPerMeV = producedDensity,
            .acceptedDensityPerMeV = acceptedDensity});
        result.producedRelativeYield += producedDensity * binWidth;
        result.acceptedRelativeYield += acceptedDensity * binWidth;
    }
    if (!std::isfinite(result.producedRelativeYield) ||
        !std::isfinite(result.acceptedRelativeYield)) {
        return std::unexpected(IpcError::NonFiniteResult);
    }
    return result;
}

} // namespace x17::physics

#include "simulation/DetectorModel.h"

#include "physics/Constants.h"

#include <algorithm>
#include <cmath>
#include <format>
#include <numbers>

namespace x17::simulation {

namespace {

constexpr double kPi = std::numbers::pi_v<double>;

physics::Vector3 cross(const physics::Vector3& a, const physics::Vector3& b) noexcept {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}

bool finiteInRange(double value, double low, double high) noexcept {
    return std::isfinite(value) && value >= low && value <= high;
}

struct LeptonResult {
    DetectorOutcome outcome{DetectorOutcome::Reconstructed};
    physics::FourVector momentum;
};

double degrees(double radians) noexcept { return radians * 180.0 / kPi; }

} // namespace

std::expected<DetectorModel, physics::PhysicsError> DetectorModel::create(DetectorParameters parameters) {
    const auto& p = parameters;
    const bool valid =
        finiteInRange(p.angularResolutionRad, 0.0, kPi) &&
        finiteInRange(p.relativeEnergyResolution, 0.0, 1.0) &&
        finiteInRange(p.acceptanceMinPolarRad, 0.0, kPi) &&
        finiteInRange(p.acceptanceMaxPolarRad, 0.0, kPi) &&
        p.acceptanceMinPolarRad < p.acceptanceMaxPolarRad &&
        finiteInRange(p.efficiency, 0.0, 1.0) &&
        p.kineticEnergyThreshold.isFinite() && p.kineticEnergyThreshold.value() >= 0.0 &&
        std::ranges::all_of(p.deadRegions, [](const DeadRegion& region) {
            return finiteInRange(region.thetaMinRad, 0.0, kPi) && finiteInRange(region.thetaMaxRad, 0.0, kPi) &&
                   region.thetaMinRad <= region.thetaMaxRad &&
                   finiteInRange(region.phiMinRad, -kPi, kPi) && finiteInRange(region.phiMaxRad, -kPi, kPi) &&
                   region.phiMinRad <= region.phiMaxRad;
        });
    if (!valid) {
        return std::unexpected(physics::PhysicsError::InvalidDetectorModel);
    }
    return DetectorModel{std::move(parameters)};
}

std::string DetectorModel::describe() const {
    const auto& p = parameters_;
    return std::format(
        "sigma_theta {:.3g} deg | sigma_E/E {:.3g} % | polar acceptance {:.4g}-{:.4g} deg | efficiency {:.4g} % | "
        "dead regions {} | T threshold {:.4g} MeV",
        degrees(p.angularResolutionRad), 100.0 * p.relativeEnergyResolution,
        degrees(p.acceptanceMinPolarRad), degrees(p.acceptanceMaxPolarRad),
        100.0 * p.efficiency, p.deadRegions.size(), p.kineticEnergyThreshold.value());
}

DetectorOutcome DetectorModel::geometricOutcome(const physics::Vector3& direction) const noexcept {
    const double norm = direction.norm();
    if (!(norm > 0.0) || !std::isfinite(norm)) {
        return DetectorOutcome::OutsideAcceptance;
    }
    const double theta = std::acos(std::clamp(direction.z / norm, -1.0, 1.0));
    if (theta < parameters_.acceptanceMinPolarRad || theta > parameters_.acceptanceMaxPolarRad) {
        return DetectorOutcome::OutsideAcceptance;
    }
    const double phi = std::atan2(direction.y, direction.x);
    for (const auto& region : parameters_.deadRegions) {
        if (theta >= region.thetaMinRad && theta <= region.thetaMaxRad &&
            phi >= region.phiMinRad && phi <= region.phiMaxRad) {
            return DetectorOutcome::DeadRegion;
        }
    }
    return DetectorOutcome::Reconstructed;
}

DetectedPair DetectorModel::process(
    const physics::FourVector& electron, const physics::FourVector& positron, std::mt19937_64& generator) const {
    const double electronMass = physics::constants::electronMass.value();
    const auto& p = parameters_;

    // Four distribution draws per lepton (two deflection normals, one energy normal, one
    // efficiency uniform), always made in the same order whatever the intermediate outcome.
    const auto detect = [&](const physics::FourVector& truth) {
        std::normal_distribution<double> normal{0.0, 1.0};
        std::uniform_real_distribution<double> uniform{0.0, 1.0};
        const double deflectionX = normal(generator);
        const double deflectionY = normal(generator);
        const double energyDeviation = normal(generator);
        const double efficiencyDraw = uniform(generator);

        LeptonResult result;
        const physics::Vector3 truthMomentum = truth.momentumVector();
        const double truthMomentumNorm = truthMomentum.norm();
        physics::Vector3 direction = truthMomentumNorm > 0.0
            ? truthMomentum / truthMomentumNorm
            : physics::Vector3{0.0, 0.0, 1.0};

        const double deflectionNorm = std::hypot(deflectionX, deflectionY);
        if (p.angularResolutionRad > 0.0 && deflectionNorm > 0.0) {
            const physics::Vector3 helper = std::abs(direction.x) < 0.9
                ? physics::Vector3{1.0, 0.0, 0.0}
                : physics::Vector3{0.0, 1.0, 0.0};
            physics::Vector3 u = cross(helper, direction);
            u = u / u.norm();
            const physics::Vector3 v = cross(direction, u);
            const double alpha = p.angularResolutionRad * deflectionNorm;
            const double cosPsi = deflectionX / deflectionNorm;
            const double sinPsi = deflectionY / deflectionNorm;
            direction = std::cos(alpha) * direction + std::sin(alpha) * (cosPsi * u + sinPsi * v);
            direction = direction / direction.norm();
        }

        const double truthEnergy = truth.energy().value();
        const double smearedEnergy = truthEnergy * (1.0 + p.relativeEnergyResolution * energyDeviation);
        if (p.angularResolutionRad == 0.0 && p.relativeEnergyResolution == 0.0) {
            result.momentum = truth;
        } else if (!(smearedEnergy > electronMass) || !std::isfinite(smearedEnergy)) {
            result.outcome = DetectorOutcome::UnphysicalSmearedEnergy;
            return result;
        } else {
            const double momentum = std::sqrt(smearedEnergy * smearedEnergy - electronMass * electronMass);
            const physics::Vector3 smearedMomentum = direction * momentum;
            result.momentum = physics::FourVector{
                core::Energy{smearedEnergy},
                core::Momentum{smearedMomentum.x},
                core::Momentum{smearedMomentum.y},
                core::Momentum{smearedMomentum.z}};
        }

        result.outcome = geometricOutcome(result.momentum.momentumVector());
        if (result.outcome != DetectorOutcome::Reconstructed) {
            return result;
        }
        if (result.momentum.energy().value() - electronMass < p.kineticEnergyThreshold.value()) {
            result.outcome = DetectorOutcome::BelowEnergyThreshold;
            return result;
        }
        if (efficiencyDraw >= p.efficiency) {
            result.outcome = DetectorOutcome::NotDetected;
        }
        return result;
    };

    const LeptonResult detectedElectron = detect(electron);
    const LeptonResult detectedPositron = detect(positron);
    DetectedPair pair;
    pair.outcome = detectedElectron.outcome != DetectorOutcome::Reconstructed
        ? detectedElectron.outcome
        : detectedPositron.outcome;
    pair.electron = detectedElectron.momentum;
    pair.positron = detectedPositron.momentum;
    return pair;
}

} // namespace x17::simulation

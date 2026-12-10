#pragma once

#include "physics/ForceMediator.h"
#include "physics/YukawaPotential.h"
#include "visualization/Chart.h"

#include <array>
#include <cstddef>
#include <expected>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace x17::controllers {

struct FifthForceInput {
    physics::MediatorKind mediator{physics::MediatorKind::Scalar};
    physics::FermionSpecies source{physics::FermionSpecies::Electron};
    physics::FermionSpecies testParticle{physics::FermionSpecies::Proton};
    double massMeV{};
    std::optional<double> widthMeV;
    std::optional<double> electronCoupling;
    std::optional<double> protonCoupling;
    std::optional<double> neutronCoupling;
    double separationFm{};
};

struct FifthForceResult {
    physics::MediatorKind mediator;
    unsigned int spin;
    physics::MediatorParity parity;
    physics::YukawaPotentialResult potential;
};

/// Particle pairs drawn on the potential chart (source, test particle).
enum class PotentialPair {
    ElectronElectron,
    ProtonProton,
    ProtonNeutron,
    NeutronNeutron,
};

inline constexpr std::array kPotentialPairs{
    PotentialPair::ElectronElectron, PotentialPair::ProtonProton,
    PotentialPair::ProtonNeutron, PotentialPair::NeutronNeutron};

/// "V_ee", "V_pp", "V_pn" or "V_nn".
[[nodiscard]] std::string_view symbol(PotentialPair pair) noexcept;

/// Sign of a pair potential, constant in r: the sign of (mediator sign) * g_i * g_j.
enum class PotentialCharacter {
    Attractive,
    Repulsive,
    Zero,
};

[[nodiscard]] std::string_view describe(PotentialCharacter character) noexcept;

struct PotentialCurveInput {
    physics::MediatorKind mediator{physics::MediatorKind::Scalar};
    double massMeV{};
    std::optional<double> widthMeV;
    std::optional<double> electronCoupling;
    std::optional<double> protonCoupling;
    std::optional<double> neutronCoupling;
    /// When absent, 0.01 lambda and 10 lambda, with lambda = hbar c / (m c^2) computed from the mass.
    std::optional<double> minimumSeparationFm;
    std::optional<double> maximumSeparationFm;
    std::size_t pointCount{200};
};

inline constexpr double kDefaultMinimumSeparationInRanges = 0.01;
inline constexpr double kDefaultMaximumSeparationInRanges = 10.0;
inline constexpr std::size_t kMaximumPotentialPoints = 10'000;

struct PotentialCurve {
    PotentialPair pair{};
    /// Set when a coupling of the pair is not configured; no value is substituted.
    std::optional<std::string> unavailableReason;
    PotentialCharacter character{PotentialCharacter::Zero};
    /// x: separation r (fm), geometrically spaced; y: signed V(r) (MeV).
    std::vector<visualization::Point> points;
};

struct PotentialCurveSet {
    physics::MediatorKind mediator{};
    core::Length range{};
    double minimumSeparationFm{};
    double maximumSeparationFm{};
    /// True when the separation range was derived from the computed interaction range.
    bool rangeDerivedFromLambda{};
    /// One entry per kPotentialPairs element, in that order.
    std::vector<PotentialCurve> curves;
};

enum class PotentialCurveErrorKind {
    InvalidSeparationRange,
    InvalidPointCount,
    NoPairConfigured,
    Potential,
};

struct PotentialCurveError {
    PotentialCurveErrorKind kind{};
    /// Meaningful when kind == Potential.
    physics::YukawaPotentialError potential{};
};

[[nodiscard]] std::string describe(const PotentialCurveError& error);

struct PotentialChart {
    visualization::Chart chart;
    /// Pairs that are not drawn and points that cannot be drawn, with the reason.
    std::vector<std::string> notes;
};

class FifthForceController {
public:
    [[nodiscard]] std::expected<FifthForceResult, physics::YukawaPotentialError> calculate(
        const FifthForceInput& input) const;

    /// Samples V_ee, V_pp, V_pn and V_nn at pointCount geometrically spaced separations.
    [[nodiscard]] std::expected<PotentialCurveSet, PotentialCurveError> potentialCurves(
        const PotentialCurveInput& input) const;

    /// Line chart of the available curves. A linear potential axis shows the signed V(r); a
    /// logarithmic one shows |V(r)| and gives the sign (attractive / repulsive) in the legend.
    [[nodiscard]] static std::expected<PotentialChart, visualization::ChartError> potentialChart(
        const PotentialCurveSet& curves, visualization::AxisScale separationScale,
        visualization::AxisScale potentialScale);
};

} // namespace x17::controllers

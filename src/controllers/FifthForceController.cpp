#include "controllers/FifthForceController.h"

#include <algorithm>
#include <cmath>
#include <format>
#include <limits>
#include <memory>
#include <utility>

namespace x17::controllers {

namespace {

[[nodiscard]] std::optional<core::Coupling> toCoupling(const std::optional<double>& value) {
    return value ? std::optional<core::Coupling>{core::Coupling{*value}} : std::nullopt;
}

[[nodiscard]] physics::MediatorParameters makeParameters(
    double massMeV, const std::optional<double>& widthMeV, const std::optional<double>& electronCoupling,
    const std::optional<double>& protonCoupling, const std::optional<double>& neutronCoupling) {
    return physics::MediatorParameters{
        .mass = core::Mass{massMeV},
        .width = widthMeV ? std::optional<core::Energy>{core::Energy{*widthMeV}} : std::nullopt,
        .electronCoupling = toCoupling(electronCoupling),
        .protonCoupling = toCoupling(protonCoupling),
        .neutronCoupling = toCoupling(neutronCoupling)};
}

[[nodiscard]] std::unique_ptr<physics::ForceMediator> makeMediator(
    physics::MediatorKind kind, const physics::MediatorParameters& parameters) {
    switch (kind) {
    case physics::MediatorKind::Scalar: return std::make_unique<physics::ScalarMediator>(parameters);
    case physics::MediatorKind::Pseudoscalar: return std::make_unique<physics::PseudoscalarMediator>(parameters);
    case physics::MediatorKind::Vector: return std::make_unique<physics::VectorMediator>(parameters);
    case physics::MediatorKind::AxialVector: return std::make_unique<physics::AxialVectorMediator>(parameters);
    }
    return nullptr;
}

struct PairSpecies {
    physics::FermionSpecies source;
    physics::FermionSpecies test;
};

[[nodiscard]] PairSpecies speciesOf(PotentialPair pair) noexcept {
    switch (pair) {
    case PotentialPair::ElectronElectron: return {physics::FermionSpecies::Electron, physics::FermionSpecies::Electron};
    case PotentialPair::ProtonProton: return {physics::FermionSpecies::Proton, physics::FermionSpecies::Proton};
    case PotentialPair::ProtonNeutron: return {physics::FermionSpecies::Proton, physics::FermionSpecies::Neutron};
    case PotentialPair::NeutronNeutron: return {physics::FermionSpecies::Neutron, physics::FermionSpecies::Neutron};
    }
    return {physics::FermionSpecies::Electron, physics::FermionSpecies::Electron};
}

[[nodiscard]] const std::optional<double>& couplingOf(
    const PotentialCurveInput& input, physics::FermionSpecies species) noexcept {
    switch (species) {
    case physics::FermionSpecies::Proton: return input.protonCoupling;
    case physics::FermionSpecies::Neutron: return input.neutronCoupling;
    case physics::FermionSpecies::Electron: break;
    }
    return input.electronCoupling;
}

[[nodiscard]] std::string missingCouplings(PotentialPair pair, const PotentialCurveInput& input) {
    switch (pair) {
    case PotentialPair::ElectronElectron: return "electron coupling not set";
    case PotentialPair::ProtonProton: return "proton coupling not set";
    case PotentialPair::NeutronNeutron: return "neutron coupling not set";
    case PotentialPair::ProtonNeutron:
        if (!input.protonCoupling && !input.neutronCoupling) {
            return "proton and neutron couplings not set";
        }
        return input.protonCoupling ? "neutron coupling not set" : "proton coupling not set";
    }
    return "coupling not set";
}

[[nodiscard]] std::string_view mediatorName(physics::MediatorKind kind) noexcept {
    switch (kind) {
    case physics::MediatorKind::Scalar: return "Scalar";
    case physics::MediatorKind::Pseudoscalar: return "Pseudoscalar";
    case physics::MediatorKind::Vector: return "Vector";
    case physics::MediatorKind::AxialVector: return "Axial vector";
    }
    return "Unknown";
}

} // namespace

std::string_view symbol(PotentialPair pair) noexcept {
    switch (pair) {
    case PotentialPair::ElectronElectron: return "V_ee";
    case PotentialPair::ProtonProton: return "V_pp";
    case PotentialPair::ProtonNeutron: return "V_pn";
    case PotentialPair::NeutronNeutron: return "V_nn";
    }
    return "V";
}

std::string_view describe(PotentialCharacter character) noexcept {
    switch (character) {
    case PotentialCharacter::Attractive: return "attractive";
    case PotentialCharacter::Repulsive: return "repulsive";
    case PotentialCharacter::Zero: return "zero";
    }
    return "unknown";
}

std::string describe(const PotentialCurveError& error) {
    switch (error.kind) {
    case PotentialCurveErrorKind::InvalidSeparationRange:
        return "The separation range must be finite and strictly positive, with the minimum below the maximum.";
    case PotentialCurveErrorKind::InvalidPointCount:
        return std::format("The number of curve points must be between 2 and {}.", kMaximumPotentialPoints);
    case PotentialCurveErrorKind::NoPairConfigured:
        return "No potential can be drawn: set the electron coupling for V_ee, or the proton and/or neutron "
               "couplings for V_pp, V_pn and V_nn.";
    case PotentialCurveErrorKind::Potential:
        return std::string{physics::describe(error.potential)};
    }
    return "Unknown potential curve error.";
}

std::expected<FifthForceResult, physics::YukawaPotentialError> FifthForceController::calculate(
    const FifthForceInput& input) const {
    const auto mediator = makeMediator(input.mediator, makeParameters(input.massMeV, input.widthMeV,
        input.electronCoupling, input.protonCoupling, input.neutronCoupling));
    if (!mediator) {
        return std::unexpected(physics::YukawaPotentialError::UnknownMediatorType);
    }
    const auto potential = physics::YukawaPotential::calculate(
        *mediator, input.source, input.testParticle, core::Length{input.separationFm});
    if (!potential) {
        return std::unexpected(potential.error());
    }
    return FifthForceResult{input.mediator, mediator->spin(), mediator->parity(), *potential};
}

std::expected<PotentialCurveSet, PotentialCurveError> FifthForceController::potentialCurves(
    const PotentialCurveInput& input) const {
    using physics::YukawaPotentialError;
    if (input.pointCount < 2 || input.pointCount > kMaximumPotentialPoints) {
        return std::unexpected(PotentialCurveError{PotentialCurveErrorKind::InvalidPointCount});
    }
    const auto parameters = makeParameters(input.massMeV, input.widthMeV, input.electronCoupling,
        input.protonCoupling, input.neutronCoupling);
    const auto mediator = makeMediator(input.mediator, parameters);
    if (!mediator) {
        return std::unexpected(PotentialCurveError{PotentialCurveErrorKind::Potential,
            YukawaPotentialError::UnknownMediatorType});
    }

    // Validate the model (mass, width, spin-dependent exchange) and compute lambda independently of
    // which couplings are configured: a unit coupling at 1 fm cannot overflow (|V| <= hbar c / 4 pi).
    auto probeParameters = parameters;
    probeParameters.electronCoupling = core::Coupling{1.0};
    const auto probe = physics::YukawaPotential::calculate(*makeMediator(input.mediator, probeParameters),
        physics::FermionSpecies::Electron, physics::FermionSpecies::Electron, core::Length{1.0});
    if (!probe) {
        return std::unexpected(PotentialCurveError{PotentialCurveErrorKind::Potential, probe.error()});
    }
    const double lambda = probe->range.value();
    const double minimum = input.minimumSeparationFm.value_or(kDefaultMinimumSeparationInRanges * lambda);
    const double maximum = input.maximumSeparationFm.value_or(kDefaultMaximumSeparationInRanges * lambda);
    if (!std::isfinite(minimum) || !std::isfinite(maximum) || minimum <= 0.0 || minimum >= maximum) {
        return std::unexpected(PotentialCurveError{PotentialCurveErrorKind::InvalidSeparationRange});
    }

    const std::size_t count = input.pointCount;
    std::vector<double> separations(count);
    const double logMinimum = std::log(minimum);
    const double logSpan = std::log(maximum) - logMinimum;
    for (std::size_t k = 0; k < count; ++k) {
        separations[k] = std::exp(logMinimum + logSpan * static_cast<double>(k) / static_cast<double>(count - 1));
    }
    separations.front() = minimum;
    separations.back() = maximum;

    const double mediatorSign = *mediator->centralPotentialSign();
    PotentialCurveSet set{
        .mediator = input.mediator,
        .range = probe->range,
        .minimumSeparationFm = minimum,
        .maximumSeparationFm = maximum,
        .rangeDerivedFromLambda = !input.minimumSeparationFm || !input.maximumSeparationFm};
    bool anyAvailable = false;
    for (const auto pair : kPotentialPairs) {
        PotentialCurve curve{.pair = pair};
        const auto [source, test] = speciesOf(pair);
        const auto& sourceCoupling = couplingOf(input, source);
        const auto& testCoupling = couplingOf(input, test);
        if (!sourceCoupling || !testCoupling) {
            curve.unavailableReason = missingCouplings(pair, input);
            set.curves.push_back(std::move(curve));
            continue;
        }
        curve.points.reserve(count);
        for (const double separation : separations) {
            const auto value = physics::YukawaPotential::calculate(*mediator, source, test, core::Length{separation});
            if (!value) {
                return std::unexpected(PotentialCurveError{PotentialCurveErrorKind::Potential, value.error()});
            }
            curve.points.push_back({separation, value->potential.value()});
        }
        const double product = *sourceCoupling * *testCoupling;
        curve.character = product == 0.0 ? PotentialCharacter::Zero
            : (mediatorSign * product < 0.0 ? PotentialCharacter::Attractive : PotentialCharacter::Repulsive);
        anyAvailable = true;
        set.curves.push_back(std::move(curve));
    }
    if (!anyAvailable) {
        return std::unexpected(PotentialCurveError{PotentialCurveErrorKind::NoPairConfigured});
    }
    return set;
}

std::expected<PotentialChart, visualization::ChartError> FifthForceController::potentialChart(
    const PotentialCurveSet& curves, visualization::AxisScale separationScale,
    visualization::AxisScale potentialScale) {
    const bool logarithmic = potentialScale == visualization::AxisScale::Logarithmic;
    PotentialChart result;
    std::vector<visualization::Series> series;
    double lowest = std::numeric_limits<double>::infinity();
    double highest = -std::numeric_limits<double>::infinity();
    for (const auto& curve : curves.curves) {
        const auto name = symbol(curve.pair);
        if (curve.unavailableReason) {
            result.notes.push_back(std::format("{} not drawn: {}.", name, *curve.unavailableReason));
            continue;
        }
        visualization::Series line{
            .id = std::string{name},
            .label = logarithmic ? std::format("|{}| ({})", name, describe(curve.character))
                                 : std::format("{} ({})", name, describe(curve.character)),
            .provenance = core::Provenance::Computed};
        line.points.reserve(curve.points.size());
        std::size_t omitted = 0;
        for (const auto& point : curve.points) {
            const double y = logarithmic ? std::abs(point.y) : point.y;
            if (logarithmic && !(y > 0.0)) {
                ++omitted;
                continue;
            }
            line.points.push_back({point.x, y});
            lowest = std::min(lowest, y);
            highest = std::max(highest, y);
        }
        if (line.points.empty()) {
            result.notes.push_back(curve.character == PotentialCharacter::Zero
                ? std::format("{} is 0 at every separation (a coupling is 0) and cannot be drawn on a logarithmic axis.", name)
                : std::format("{} underflows to 0 at every sampled separation (r much larger than the range) and "
                              "cannot be drawn on a logarithmic axis.", name));
            continue;
        }
        if (omitted > 0) {
            result.notes.push_back(std::format("{}: {} of {} points underflow to 0 (r much larger than the range) "
                                               "and are not drawn on the logarithmic axis.",
                name, omitted, curve.points.size()));
        }
        series.push_back(std::move(line));
    }
    if (series.empty()) {
        return std::unexpected(visualization::ChartError::EmptyData);
    }

    double yMinimum = 0.0;
    double yMaximum = 0.0;
    if (logarithmic) {
        yMinimum = std::pow(10.0, std::floor(std::log10(lowest)));
        yMaximum = std::pow(10.0, std::ceil(std::log10(highest)));
        if (!(yMinimum > 0.0) || yMinimum > lowest) {
            yMinimum = lowest;
        }
        if (!std::isfinite(yMaximum) || yMaximum < highest) {
            yMaximum = highest;
        }
        if (!(yMinimum < yMaximum)) {
            yMinimum = lowest / 10.0;
            yMaximum = highest * 10.0;
        }
    } else {
        yMinimum = std::min(lowest, 0.0);
        yMaximum = std::max(highest, 0.0);
        if (yMinimum == yMaximum) {
            yMinimum = -1.0;
            yMaximum = 1.0;
        } else {
            const double padding = 0.05 * yMaximum - 0.05 * yMinimum;
            yMinimum = yMinimum < 0.0 ? yMinimum - padding : yMinimum;
            yMaximum = yMaximum > 0.0 ? yMaximum + padding : yMaximum;
        }
    }

    const bool vector = curves.mediator == physics::MediatorKind::Vector;
    auto chart = visualization::makeLinePlot(
        std::format("{} mediator: static Yukawa potentials", mediatorName(curves.mediator)),
        std::format("V_ij(r) = {}g_i g_j/(4 pi) hbar c exp(-r/lambda)/r with lambda = hbar c/(m c^2) = {:.6g} fm. "
                    "COMPUTED from USER INPUT couplings; central static potential, not an experimental constraint.",
            vector ? "+" : "-", curves.range.value()),
        std::move(series),
        visualization::Axis{"Separation r", "fm", curves.minimumSeparationFm, curves.maximumSeparationFm, separationScale},
        visualization::Axis{logarithmic ? "|V_ij(r)|" : "V_ij(r)", "MeV", yMinimum, yMaximum, potentialScale});
    if (!chart) {
        return std::unexpected(chart.error());
    }
    result.chart = std::move(*chart);
    return result;
}

} // namespace x17::controllers

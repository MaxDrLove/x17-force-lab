#include "optimization/ParameterSpaceExplorer.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cctype>
#include <utility>

namespace x17::optimization {

namespace {

[[nodiscard]] bool isKnownAxis(ParameterAxis axis) noexcept {
    switch (axis) {
    case ParameterAxis::MassMeV:
    case ParameterAxis::WidthMeV:
    case ParameterAxis::ElectronCoupling:
    case ParameterAxis::ProtonCoupling:
    case ParameterAxis::NeutronCoupling:
    case ParameterAxis::ProtonNeutronCouplingRatio:
    case ParameterAxis::BranchingRatioToElectrons:
        return true;
    }
    return false;
}

[[nodiscard]] bool isKnownClassification(RegionClassification classification) noexcept {
    switch (classification) {
    case RegionClassification::Allowed:
    case RegionClassification::Disfavored:
    case RegionClassification::Excluded:
    case RegionClassification::NotEvaluated:
        return true;
    }
    return false;
}

[[nodiscard]] bool isValidDomain(const ScanAxis& axis) noexcept {
    switch (axis.parameter) {
    case ParameterAxis::MassMeV:
        return axis.minimum > 0.0;
    case ParameterAxis::WidthMeV:
        return axis.minimum >= 0.0;
    case ParameterAxis::BranchingRatioToElectrons:
        return axis.minimum >= 0.0 && axis.maximum <= 1.0;
    case ParameterAxis::ElectronCoupling:
    case ParameterAxis::ProtonCoupling:
    case ParameterAxis::NeutronCoupling:
    case ParameterAxis::ProtonNeutronCouplingRatio:
        return true;
    }
    return false;
}

[[nodiscard]] bool hasEvidence(std::string_view evidence) noexcept {
    return std::ranges::any_of(evidence, [](unsigned char ch) {
        return std::isspace(ch) == 0;
    });
}

} // namespace

const char* describe(RegionClassification classification) noexcept {
    switch (classification) {
    case RegionClassification::Allowed: return "Allowed";
    case RegionClassification::Disfavored: return "Disfavored";
    case RegionClassification::Excluded: return "Excluded";
    case RegionClassification::NotEvaluated: return "Unknown / Not evaluated";
    }
    return "Unknown / Not evaluated";
}

const char* parameterAxisName(ParameterAxis axis) noexcept {
    switch (axis) {
    case ParameterAxis::MassMeV: return "Mass";
    case ParameterAxis::WidthMeV: return "Width";
    case ParameterAxis::ElectronCoupling: return "Electron coupling";
    case ParameterAxis::ProtonCoupling: return "Proton coupling";
    case ParameterAxis::NeutronCoupling: return "Neutron coupling";
    case ParameterAxis::ProtonNeutronCouplingRatio: return "Proton/neutron coupling ratio";
    case ParameterAxis::BranchingRatioToElectrons: return "Branching ratio to electrons";
    }
    return "Unknown parameter";
}

const char* parameterAxisUnit(ParameterAxis axis) noexcept {
    switch (axis) {
    case ParameterAxis::MassMeV: return "MeV/c^2";
    case ParameterAxis::WidthMeV: return "MeV";
    case ParameterAxis::ElectronCoupling:
    case ParameterAxis::ProtonCoupling:
    case ParameterAxis::NeutronCoupling:
    case ParameterAxis::ProtonNeutronCouplingRatio:
    case ParameterAxis::BranchingRatioToElectrons:
        return "dimensionless";
    }
    return "";
}

std::expected<ScanResult, ParameterSpaceError> ParameterSpaceExplorer::scan(
    std::span<const ScanAxis> axes,
    const RegionEvaluator& evaluator,
    std::stop_token stop,
    const ScanProgress& progress) {
    if (axes.empty()) {
        return std::unexpected(ParameterSpaceError::NoAxes);
    }
    if (axes.size() > MaximumDimensions) {
        return std::unexpected(ParameterSpaceError::TooManyAxes);
    }

    std::array<bool, MaximumDimensions> seen{};
    std::size_t total = 1;
    for (const auto& axis : axes) {
        if (!isKnownAxis(axis.parameter)) {
            return std::unexpected(ParameterSpaceError::UnknownAxis);
        }
        const auto axisIndex = static_cast<std::size_t>(axis.parameter);
        if (seen[axisIndex]) {
            return std::unexpected(ParameterSpaceError::DuplicateAxis);
        }
        seen[axisIndex] = true;
        if (!std::isfinite(axis.minimum) || !std::isfinite(axis.maximum) ||
            axis.minimum >= axis.maximum) {
            return std::unexpected(ParameterSpaceError::InvalidRange);
        }
        if (!isValidDomain(axis)) {
            return std::unexpected(ParameterSpaceError::InvalidParameterRange);
        }
        if (axis.sampleCount < 2 || axis.sampleCount > MaximumSamplesPerAxis) {
            return std::unexpected(ParameterSpaceError::InvalidSampleCount);
        }
        if (axis.sampleCount > MaximumPoints / total) {
            return std::unexpected(ParameterSpaceError::TooManyPoints);
        }
        total *= axis.sampleCount;
    }

    ScanResult result;
    result.axes.assign(axes.begin(), axes.end());
    result.points.reserve(total);
    std::vector<double> coordinates(axes.size());

    for (std::size_t flatIndex = 0; flatIndex < total; ++flatIndex) {
        if (stop.stop_requested()) {
            return std::unexpected(ParameterSpaceError::Cancelled);
        }

        auto index = flatIndex;
        for (std::size_t dimension = axes.size(); dimension-- > 0;) {
            const auto& axis = axes[dimension];
            const auto sampleIndex = index % axis.sampleCount;
            index /= axis.sampleCount;
            const double fraction = static_cast<double>(sampleIndex) /
                static_cast<double>(axis.sampleCount - 1);
            coordinates[dimension] = std::lerp(axis.minimum, axis.maximum, fraction);
        }

        RegionAssessment assessment;
        if (evaluator) {
            assessment = evaluator(coordinates);
        }
        if (!isKnownClassification(assessment.classification)) {
            return std::unexpected(ParameterSpaceError::UnknownClassification);
        }
        if (assessment.classification != RegionClassification::NotEvaluated &&
            !hasEvidence(assessment.evidence)) {
            return std::unexpected(ParameterSpaceError::MissingEvidence);
        }
        result.points.push_back({coordinates, assessment.classification, std::move(assessment.evidence)});

        const auto completed = flatIndex + 1;
        if (progress && (completed == total || completed % 256 == 0)) {
            progress(completed, total);
        }
    }

    return result;
}

} // namespace x17::optimization

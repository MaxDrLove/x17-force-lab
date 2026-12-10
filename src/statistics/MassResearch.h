#pragma once

#include "core/Provenance.h"
#include "statistics/StatisticalEngine.h"

#include <expected>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace x17::statistics {

struct MassMeasurement {
    std::string id;
    std::string nucleus;
    double mass{};
    double statistical{};
    double systematic{};
    std::string source;
    core::Provenance provenance{core::Provenance::PublishedParameter};
};

/// Version-pinned estimates from publication abstracts, not event samples or independent confirmations.
[[nodiscard]] std::span<const MassMeasurement> publishedMassMeasurements();
[[nodiscard]] std::string publishedMassSources();

struct MassResearchOptions {
    double minimumMass{15.0};
    double maximumMass{19.0};
    double tolerance{0.0001}; // numerical bracket width, not an experimental uncertainty
    std::size_t maximumDepth{64};
    double systematicCorrelation{0.0}; // assumed common rho, not a measured covariance
};

enum class ResearchError { InvalidData, InvalidOptions, InvalidExplorationOptions, InvalidLifetime, CountingReferenceFailed, NumericalFailure, ValidationFailure, Cancelled };

[[nodiscard]] constexpr const char* describe(ResearchError error) noexcept {
    switch (error) {
    case ResearchError::InvalidData:
        return "Research needs 3 to 32 distinct sourced mass estimates: mass in [1, 1000], stat in [1e-6, 100], syst in [0, 100] MeV/c^2.";
    case ResearchError::InvalidOptions:
        return "Use 1 <= minimum < maximum <= 1000 MeV/c^2, tolerance in [1e-6, 0.1] below the range, integer depth 1 to 96, and correlation in [0, 1].";
    case ResearchError::InvalidExplorationOptions:
        return "Use 1e-8 <= minimum epsilon_e < maximum epsilon_e <= 1, and 2 to 1001 integer coupling points.";
    case ResearchError::InvalidLifetime:
        return "Cannot convert the catalogue lifetime: expected a finite positive mean lifetime in ps and positive endpoints for any reported uncertainty.";
    case ResearchError::CountingReferenceFailed: return "The published counting-reference fit could not be evaluated.";
    case ResearchError::NumericalFailure: return "The mass-compatibility calculation failed numerically.";
    case ResearchError::ValidationFailure: return "The physics validation suite could not complete.";
    case ResearchError::Cancelled: return "Research cancelled; no partial report is published.";
    }
    return "Unknown research error.";
}

struct RefinementStep {
    double lower{};
    double upper{};
    double leftProbe{};
    double rightProbe{};
    double leftChiSquare{};
    double rightChiSquare{};
};

struct MassCompatibility {
    double mass{};
    double standardError{};
    double chiSquare{};
    std::size_t degreesOfFreedom{};
    std::optional<double> compatibilityPValue;
};

struct MassSensitivity {
    std::string assumption;
    MassCompatibility fit;
};

struct BoundedMassFit {
    MassResearchOptions options;
    std::vector<RefinementStep> steps;
    MassCompatibility fit;
    double finalLower{};
    double finalUpper{};
    double analyticMass{};
    double analyticDifference{};
    bool converged{};
    bool boundaryLimited{};
};

struct MassPairContrast {
    std::size_t first{};
    std::size_t second{};
    double difference{};
    double standardError{};
};

struct MassResearchResult : BoundedMassFit {
    std::vector<MassMeasurement> measurements;
    std::vector<MassSensitivity> sensitivity;
    std::vector<MassPairContrast> contrasts;
};

/// Recursively narrows a convex Gaussian chi-square; stops at a fixed width or depth, never a p-value target.
[[nodiscard]] std::expected<BoundedMassFit, ResearchError> fitCommonMass(
    std::span<const MassMeasurement> measurements, const MassResearchOptions& options,
    std::stop_token stop = {}, const StatisticsProgress& progress = {});

/// Adds source snapshots, sensitivity refits and correlated pairwise mass contrasts to the bounded fit.
[[nodiscard]] std::expected<MassResearchResult, ResearchError> researchMass(
    std::span<const MassMeasurement> measurements, const MassResearchOptions& options,
    std::stop_token stop = {}, const StatisticsProgress& progress = {});

[[nodiscard]] std::string massResearchReport(const MassResearchResult& result);

} // namespace x17::statistics

#include "optimization/ParameterSpaceExplorer.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <stop_token>

using namespace x17::optimization;

TEST_CASE("One-dimensional scans include both endpoints and default to not evaluated",
          "[optimization][parameter-space]") {
    const std::array axes{ScanAxis{ParameterAxis::MassMeV, 14.0, 20.0, 4}};
    std::size_t progressCompleted = 0;
    const auto result = ParameterSpaceExplorer::scan(
        axes, {}, {}, [&](std::size_t completed, std::size_t total) {
            CHECK(total == 4);
            progressCompleted = completed;
        });

    REQUIRE(result.has_value());
    REQUIRE(result->points.size() == 4);
    CHECK(result->points.front().values == std::vector<double>{14.0});
    CHECK(result->points[1].values == std::vector<double>{16.0});
    CHECK(result->points.back().values == std::vector<double>{20.0});
    CHECK(std::ranges::all_of(result->points, [](const auto& point) {
        return point.classification == RegionClassification::NotEvaluated;
    }));
    CHECK(progressCompleted == 4);
}

TEST_CASE("Multidimensional scans traverse every parameter combination", "[optimization][parameter-space]") {
    const std::array axes{
        ScanAxis{ParameterAxis::MassMeV, 16.0, 18.0, 2},
        ScanAxis{ParameterAxis::WidthMeV, 0.0, 1.0, 3},
        ScanAxis{ParameterAxis::ElectronCoupling, -1.0, 1.0, 2}};
    const auto result = ParameterSpaceExplorer::scan(axes);

    REQUIRE(result.has_value());
    REQUIRE(result->points.size() == 12);
    CHECK(result->points.front().values == std::vector<double>{16.0, 0.0, -1.0});
    CHECK(result->points[1].values == std::vector<double>{16.0, 0.0, 1.0});
    CHECK(result->points.back().values == std::vector<double>{18.0, 1.0, 1.0});
}

TEST_CASE("Classified regions require a non-empty evidence label", "[optimization][parameter-space][evidence]") {
    const std::array axes{ScanAxis{ParameterAxis::MassMeV, 16.0, 18.0, 2}};
    const auto evaluated = ParameterSpaceExplorer::scan(axes,
        [](std::span<const double> values) {
            return RegionAssessment{
                values.front() < 17.0 ? RegionClassification::Allowed : RegionClassification::Excluded,
                "example constraint"};
        });
    REQUIRE(evaluated.has_value());
    CHECK(evaluated->points[0].classification == RegionClassification::Allowed);
    CHECK(evaluated->points[1].classification == RegionClassification::Excluded);
    CHECK(evaluated->points[0].evidence == "example constraint");

    const auto missingEvidence = ParameterSpaceExplorer::scan(axes,
        [](std::span<const double>) {
            return RegionAssessment{RegionClassification::Allowed, " \t "};
        });
    REQUIRE_FALSE(missingEvidence.has_value());
    CHECK(missingEvidence.error() == ParameterSpaceError::MissingEvidence);
}

TEST_CASE("Parameter scans reject invalid axes, ranges, and oversized grids",
          "[optimization][parameter-space][validation]") {
    const std::array<ScanAxis, 0> none{};
    CHECK(ParameterSpaceExplorer::scan(none).error() == ParameterSpaceError::NoAxes);

    const std::array duplicate{
        ScanAxis{ParameterAxis::MassMeV, 1.0, 2.0, 2},
        ScanAxis{ParameterAxis::MassMeV, 2.0, 3.0, 2}};
    CHECK(ParameterSpaceExplorer::scan(duplicate).error() == ParameterSpaceError::DuplicateAxis);

    const std::array invalidMass{ScanAxis{ParameterAxis::MassMeV, 0.0, 2.0, 2}};
    CHECK(ParameterSpaceExplorer::scan(invalidMass).error() == ParameterSpaceError::InvalidParameterRange);
    const std::array invalidWidth{ScanAxis{ParameterAxis::WidthMeV, -0.1, 2.0, 2}};
    CHECK(ParameterSpaceExplorer::scan(invalidWidth).error() == ParameterSpaceError::InvalidParameterRange);
    const std::array invalidBranching{ScanAxis{ParameterAxis::BranchingRatioToElectrons, 0.0, 1.1, 2}};
    CHECK(ParameterSpaceExplorer::scan(invalidBranching).error() == ParameterSpaceError::InvalidParameterRange);

    const std::array invalidRange{ScanAxis{ParameterAxis::ElectronCoupling, 1.0, 1.0, 2}};
    CHECK(ParameterSpaceExplorer::scan(invalidRange).error() == ParameterSpaceError::InvalidRange);
    const std::array unknownAxis{ScanAxis{static_cast<ParameterAxis>(99), 1.0, 2.0, 2}};
    CHECK(ParameterSpaceExplorer::scan(unknownAxis).error() == ParameterSpaceError::UnknownAxis);
    const std::array invalidSamples{ScanAxis{ParameterAxis::MassMeV, 1.0, 2.0, 1}};
    CHECK(ParameterSpaceExplorer::scan(invalidSamples).error() == ParameterSpaceError::InvalidSampleCount);
    const std::array tooManyPoints{
        ScanAxis{ParameterAxis::MassMeV, 1.0, 2.0, 500},
        ScanAxis{ParameterAxis::WidthMeV, 0.0, 1.0, 500}};
    CHECK(ParameterSpaceExplorer::scan(tooManyPoints).error() == ParameterSpaceError::TooManyPoints);

    const auto unknownClassification = ParameterSpaceExplorer::scan(
        std::array{ScanAxis{ParameterAxis::MassMeV, 1.0, 2.0, 2}},
        [](std::span<const double>) {
            return RegionAssessment{static_cast<RegionClassification>(99), "source"};
        });
    REQUIRE_FALSE(unknownClassification.has_value());
    CHECK(unknownClassification.error() == ParameterSpaceError::UnknownClassification);
}

TEST_CASE("Parameter scan honors cancellation before producing a partial result",
          "[optimization][parameter-space][cancellation]") {
    const std::array axes{ScanAxis{ParameterAxis::MassMeV, 1.0, 2.0, 4}};
    std::stop_source cancellation;
    cancellation.request_stop();
    const auto result = ParameterSpaceExplorer::scan(axes, {}, cancellation.get_token());
    REQUIRE_FALSE(result.has_value());
    CHECK(result.error() == ParameterSpaceError::Cancelled);
}

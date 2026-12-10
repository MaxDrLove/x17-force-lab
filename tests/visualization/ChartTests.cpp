#include "visualization/Chart.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <array>
#include <limits>
#include <string>
#include <vector>

using Catch::Approx;
using namespace x17;
using visualization::Axis;
using visualization::AxisScale;
using visualization::ChartError;
using visualization::ChartKind;
using visualization::ChartViewport;
using visualization::Point;
using visualization::PlotRect;
using visualization::Series;
using visualization::makeConfidenceContour;
using visualization::makeHeatMap;
using visualization::makeHistogram1D;
using visualization::makeHistogram2D;
using visualization::makeLinePlot;
using visualization::makeScatterPlot;

namespace {

Axis linearAxis(std::string label, double minimum, double maximum, std::string unit = {}) {
    return Axis{std::move(label), std::move(unit), minimum, maximum, AxisScale::Linear};
}

Series testSeries(std::string id, std::string label, std::vector<Point> points) {
    return Series{
        .id = std::move(id),
        .label = std::move(label),
        .provenance = core::Provenance::SimulatedData,
        .points = std::move(points)};
}

} // namespace

TEST_CASE("1D histograms include the upper edge in the last bin", "[visualization][histogram]") {
    const std::array values{0.0, 0.25, 0.5, 0.75, 1.0};
    const auto chart = makeHistogram1D(
        "Mass", "Reconstructed mass", values, 4,
        linearAxis("Mass", 0.0, 1.0, "MeV/c²"), "Events", "count",
        core::Provenance::SimulatedData);

    REQUIRE(chart.has_value());
    CHECK(chart->kind == ChartKind::Histogram1D);
    REQUIRE(chart->series.size() == 1);
    REQUIRE(chart->series.front().points.size() == 4);
    CHECK(chart->series.front().points[0] == Point{0.125, 1.0});
    CHECK(chart->series.front().points[1] == Point{0.375, 1.0});
    CHECK(chart->series.front().points[2] == Point{0.625, 1.0});
    CHECK(chart->series.front().points[3] == Point{0.875, 2.0});
    CHECK(chart->series.front().pointWidth == Approx(0.25));
    CHECK(chart->series.front().provenance == core::Provenance::SimulatedData);
}

TEST_CASE("Logarithmic histograms use equal-width log bins", "[visualization][histogram][log]") {
    const std::array values{1.0, 10.0, 100.0};
    const auto chart = makeHistogram1D(
        "Energy", "Log-binned energy", values, 2,
        Axis{"Energy", "MeV", 1.0, 100.0, AxisScale::Logarithmic},
        "Events", "count", core::Provenance::SimulatedData);

    REQUIRE(chart.has_value());
    CHECK(chart->series.front().points[0].x == Approx(std::sqrt(10.0)));
    CHECK(chart->series.front().points[0].y == 1.0);
    CHECK(chart->series.front().points[1].x == Approx(std::sqrt(1000.0)));
    CHECK(chart->series.front().points[1].y == 2.0);
    CHECK(chart->series.front().binEdges == std::vector<double>{1.0, 10.0, 100.0});
    CHECK(chart->series.front().pointWidth == 0.0);
}

TEST_CASE("1D histograms report empty, invalid and out-of-range data", "[visualization][histogram][errors]") {
    const std::array<double, 0> empty{};
    const std::array single{0.5};
    const std::array outside{1.1};
    const std::array notFinite{std::numeric_limits<double>::quiet_NaN()};
    const auto axis = linearAxis("x", 0.0, 1.0);

    CHECK(makeHistogram1D("t", "d", empty, 4, axis, "y", "", core::Provenance::SimulatedData).error() ==
        ChartError::EmptyData);
    CHECK(makeHistogram1D("t", "d", single, 0, axis, "y", "", core::Provenance::SimulatedData).error() ==
        ChartError::InvalidBinCount);
    CHECK(makeHistogram1D("t", "d", outside, 4, axis, "y", "", core::Provenance::SimulatedData).error() ==
        ChartError::DataOutsideAxis);
    CHECK(makeHistogram1D("t", "d", notFinite, 4, axis, "y", "", core::Provenance::SimulatedData).error() ==
        ChartError::NonFiniteInput);
    CHECK(makeHistogram1D("t", "d", single, 4,
        Axis{"x", "", 0.0, 1.0, AxisScale::Logarithmic}, "y", "",
        core::Provenance::SimulatedData).error() == ChartError::InvalidAxisRange);
}

TEST_CASE("2D histograms keep x/y bin order and count edge values", "[visualization][histogram]") {
    const std::array values{
        Point{0.0, 0.0}, Point{0.99, 0.99}, Point{1.0, 1.0}, Point{0.1, 0.9}};
    const auto chart = makeHistogram2D(
        "Energy", "Electron versus positron energy", values, 2, 2,
        linearAxis("Electron", 0.0, 1.0), linearAxis("Positron", 0.0, 1.0),
        core::Provenance::SimulatedData);

    REQUIRE(chart.has_value());
    REQUIRE(chart->grid.has_value());
    CHECK(chart->kind == ChartKind::Histogram2D);
    CHECK(chart->grid->xBins == 2);
    CHECK(chart->grid->yBins == 2);
    CHECK(chart->grid->values == std::vector<double>{1.0, 0.0, 1.0, 2.0});
}

TEST_CASE("2D histograms use logarithmic axis binning", "[visualization][histogram][log]") {
    const std::array values{Point{1.0, 1.0}, Point{10.0, 10.0}, Point{100.0, 100.0}};
    const auto chart = makeHistogram2D(
        "Log grid", "Log-binned data", values, 2, 2,
        Axis{"x", "", 1.0, 100.0, AxisScale::Logarithmic},
        Axis{"y", "", 1.0, 100.0, AxisScale::Logarithmic},
        core::Provenance::SimulatedData);
    REQUIRE(chart.has_value());
    CHECK(chart->grid->values == std::vector<double>{1.0, 0.0, 0.0, 2.0});
}

TEST_CASE("Scatter, line and contour factories preserve series labels and provenance", "[visualization][series]") {
    std::vector<Series> scatterSeries;
    scatterSeries.push_back(testSeries("sim", "Simulation sample", {{1.0, 2.0}, {2.0, 4.0}}));
    scatterSeries.push_back(testSeries("theory", "Theory", {{1.0, 2.5}, {2.0, 3.5}}));
    scatterSeries.back().provenance = core::Provenance::TheoreticalInterpretation;
    const auto scatter = makeScatterPlot(
        "Comparison", "Theory compared to simulated events", std::move(scatterSeries),
        linearAxis("x", 0.0, 3.0), linearAxis("y", 0.0, 5.0));

    REQUIRE(scatter.has_value());
    REQUIRE(scatter->series.size() == 2);
    CHECK(scatter->series[1].provenance == core::Provenance::TheoreticalInterpretation);
    CHECK(scatter->kind == ChartKind::Scatter);

    const auto line = makeLinePlot("Trend", "Line description",
        {testSeries("fit", "Fit", {{0.0, 0.0}, {1.0, 1.0}})},
        linearAxis("x", 0.0, 1.0), linearAxis("y", 0.0, 1.0));
    REQUIRE(line.has_value());
    CHECK(line->kind == ChartKind::Line);

    const auto contour = makeConfidenceContour("Contours", "Confidence intervals",
        {testSeries("68", "68% confidence", {{0.0, 0.0}, {1.0, 0.0}, {1.0, 1.0}})},
        linearAxis("mass", 0.0, 2.0), linearAxis("coupling", 0.0, 2.0));
    REQUIRE(contour.has_value());
    CHECK(contour->kind == ChartKind::ConfidenceContour);
}

TEST_CASE("Heat maps validate dimensions and finite values", "[visualization][heatmap]") {
    const auto x = linearAxis("mass", 0.0, 2.0);
    const auto y = linearAxis("coupling", 0.0, 2.0);
    const auto chart = makeHeatMap(
        "Likelihood", "Likelihood surface", 2, 2, {1.0, 2.0, 3.0, 4.0},
        x, y, core::Provenance::StatisticalResult);
    REQUIRE(chart.has_value());
    CHECK(chart->kind == ChartKind::HeatMap);
    CHECK(chart->grid->provenance == core::Provenance::StatisticalResult);

    CHECK(makeHeatMap("bad", "bad grid", 2, 2, {1.0, 2.0}, x, y,
        core::Provenance::SimulatedData).error() == ChartError::InvalidGrid);
    CHECK(makeHeatMap("bad", "bad value", 1, 1,
        {std::numeric_limits<double>::infinity()}, x, y,
        core::Provenance::SimulatedData).error() == ChartError::NonFiniteInput);
}

TEST_CASE("Chart viewport projects, inverts, zooms, pans and resets linear coordinates", "[visualization][viewport]") {
    const auto chart = makeScatterPlot("Points", "Description",
        {testSeries("points", "Points", {{0.0, 0.0}, {10.0, 10.0}})},
        linearAxis("x", 0.0, 10.0), linearAxis("y", 0.0, 10.0));
    REQUIRE(chart.has_value());
    ChartViewport viewport{*chart};
    const PlotRect plot{10.0, 20.0, 100.0, 100.0};

    const auto projected = viewport.project({5.0, 5.0}, plot);
    REQUIRE(projected.has_value());
    CHECK(projected->x == Approx(60.0));
    CHECK(projected->y == Approx(70.0));
    const auto restored = viewport.unproject(*projected, plot);
    REQUIRE(restored.has_value());
    CHECK(restored->x == Approx(5.0));
    CHECK(restored->y == Approx(5.0));

    REQUIRE(viewport.zoomAt(0.5, 5.0, 5.0).has_value());
    CHECK(viewport.bounds().xMinimum == Approx(2.5));
    CHECK(viewport.bounds().xMaximum == Approx(7.5));
    REQUIRE(viewport.pan(0.1, -0.1).has_value());
    CHECK(viewport.bounds().xMinimum == Approx(3.0));
    CHECK(viewport.bounds().yMinimum == Approx(2.0));
    viewport.reset();
    CHECK(viewport.bounds().xMinimum == Approx(0.0));
    CHECK(viewport.bounds().yMaximum == Approx(10.0));
    CHECK(viewport.zoomAt(0.0, 5.0, 5.0).error() == ChartError::InvalidZoom);
}

TEST_CASE("Chart viewport supports logarithmic axes", "[visualization][viewport][log]") {
    const auto chart = makeScatterPlot("Log points", "Log axes",
        {testSeries("points", "Points", {{1.0, 1.0}, {100.0, 1000.0}})},
        Axis{"x", "", 1.0, 100.0, AxisScale::Logarithmic},
        Axis{"y", "", 1.0, 1000.0, AxisScale::Logarithmic});
    REQUIRE(chart.has_value());
    ChartViewport viewport{*chart};
    const auto projected = viewport.project({10.0, 10.0}, {0.0, 0.0, 100.0, 100.0});
    REQUIRE(projected.has_value());
    CHECK(projected->x == Approx(50.0));
    CHECK(projected->y == Approx(200.0 / 3.0));
    CHECK(viewport.project({0.0, 10.0}, {0.0, 0.0, 100.0, 100.0}).error() ==
        ChartError::DataOutsideAxis);
}

TEST_CASE("Hit testing returns provenance and respects hidden series", "[visualization][interaction]") {
    std::vector<Series> series{
        testSeries("visible", "Visible sample", {{0.0, 0.0}, {1.0, 1.0}}),
        testSeries("hidden", "Hidden sample", {{0.5, 0.5}})};
    const auto chart = makeScatterPlot("Points", "Tooltip test", std::move(series),
        linearAxis("x", 0.0, 1.0), linearAxis("y", 0.0, 1.0));
    REQUIRE(chart.has_value());
    ChartViewport viewport{*chart};
    const PlotRect plot{0.0, 0.0, 100.0, 100.0};
    auto tooltip = visualization::hitTest(*chart, viewport, plot, {50.0, 50.0});
    REQUIRE(tooltip.has_value());
    CHECK(tooltip->seriesLabel == "Hidden sample");
    CHECK(tooltip->provenance == core::Provenance::SimulatedData);

    auto mutableChart = *chart;
    REQUIRE(visualization::setSeriesVisible(mutableChart, "hidden", false).has_value());
    tooltip = visualization::hitTest(mutableChart, ChartViewport{mutableChart}, plot, {50.0, 50.0});
    CHECK_FALSE(tooltip.has_value());
    CHECK(visualization::setSeriesVisible(mutableChart, "missing", false).error() ==
        ChartError::UnknownSeries);
}

TEST_CASE("Heat-map hit testing reports cell coordinates and value", "[visualization][interaction]") {
    const auto chart = makeHeatMap("Grid", "Tooltip test", 2, 2, {1.0, 2.0, 3.0, 4.0},
        linearAxis("x", 0.0, 2.0), linearAxis("y", 0.0, 2.0),
        core::Provenance::StatisticalResult);
    REQUIRE(chart.has_value());
    const auto tooltip = visualization::hitTest(
        *chart, ChartViewport{*chart}, {0.0, 0.0, 100.0, 100.0}, {75.0, 25.0});
    REQUIRE(tooltip.has_value());
    CHECK(tooltip->seriesLabel == "Grid cell");
    CHECK(tooltip->x == Approx(1.5));
    CHECK(tooltip->y == Approx(1.5));
    REQUIRE(tooltip->colorValue.has_value());
    CHECK(*tooltip->colorValue == 4.0);
    CHECK(tooltip->provenance == core::Provenance::StatisticalResult);
}

TEST_CASE("CSV and SVG exports preserve labels, units and provenance", "[visualization][export]") {
    const auto chart = makeScatterPlot("Mass <comparison>", "Description & context",
        {testSeries("sample", "Simulation, sample", {{1.0, 2.0}, {3.0, 4.0}})},
        linearAxis("Mass", 0.0, 4.0, "MeV/c²"), linearAxis("Counts", 0.0, 5.0));
    REQUIRE(chart.has_value());

    const auto csv = visualization::exportCsv(*chart);
    REQUIRE(csv.has_value());
    CHECK(csv->find("Mass <comparison>") != std::string::npos);
    CHECK(csv->find("\"Simulation, sample\"") != std::string::npos);
    CHECK(csv->find("SIMULATION") != std::string::npos);
    CHECK(csv->find("MeV/c²") != std::string::npos);

    const auto svg = visualization::exportSvg(*chart, ChartViewport{*chart}, 640.0, 400.0);
    REQUIRE(svg.has_value());
    CHECK(svg->find("Mass &lt;comparison&gt;") != std::string::npos);
    CHECK(svg->find("Description &amp; context") != std::string::npos);
    CHECK(svg->find("Simulation, sample (SIMULATION)") != std::string::npos);
    CHECK(svg->find("<circle") != std::string::npos);
    CHECK(visualization::exportSvg(*chart, ChartViewport{*chart}, 100.0, 100.0).error() ==
        ChartError::InvalidViewport);

    const std::array values{0.0, 0.5, 1.0};
    const auto histogram = makeHistogram1D("Bins", "Bin edge export", values, 2,
        linearAxis("x", 0.0, 1.0), "Events", "count", core::Provenance::SimulatedData);
    REQUIRE(histogram.has_value());
    const auto histogramCsv = visualization::exportCsv(*histogram);
    REQUIRE(histogramCsv.has_value());
    CHECK(histogramCsv->find("0,0.5,0.5") != std::string::npos);
}

TEST_CASE("SVG export bounds work for high point counts", "[visualization][export][performance]") {
    std::vector<Point> points;
    points.reserve(60'000);
    for (std::size_t index = 0; index < 60'000; ++index) {
        const double value = static_cast<double>(index);
        points.push_back({value, value});
    }
    const auto chart = makeScatterPlot(
        "Large sample", "Deterministically decimated for export",
        {testSeries("large", "Simulation sample", std::move(points))},
        linearAxis("x", 0.0, 60'000.0), linearAxis("y", 0.0, 60'000.0));
    REQUIRE(chart.has_value());
    const auto svg = visualization::exportSvg(*chart, ChartViewport{*chart}, 640.0, 400.0);
    REQUIRE(svg.has_value());

    std::size_t circles = 0;
    for (std::size_t offset = 0; (offset = svg->find("<circle", offset)) != std::string::npos; ++offset) {
        ++circles;
    }
    CHECK(circles <= 50'000);
}

TEST_CASE("Histogram overlays share bins and count entries outside the axis", "[visualization][histogram][overlay]") {
    const std::array truth{-0.5, 0.1, 0.2, 0.6, 1.0, 1.5};
    const std::array detector{0.3, 0.7};
    const std::array inputs{
        visualization::HistogramInput{"truth", "Truth level", core::Provenance::SimulatedData, truth},
        visualization::HistogramInput{"detector", "Detector level", core::Provenance::SimulatedData, detector}};
    const auto chart = visualization::makeHistogramOverlay(
        "Overlay", "Truth and detector", inputs, 2, linearAxis("x", 0.0, 1.0), "Events", "count");
    REQUIRE(chart.has_value());
    CHECK(chart->kind == ChartKind::Histogram1D);
    REQUIRE(chart->series.size() == 2);
    CHECK(chart->series[0].binEdges == chart->series[1].binEdges);
    CHECK(chart->series[0].points[0] == Point{0.25, 2.0});
    CHECK(chart->series[0].points[1] == Point{0.75, 2.0});
    CHECK(chart->series[0].underflow == 1);
    CHECK(chart->series[0].overflow == 1);
    CHECK(chart->series[1].points[0] == Point{0.25, 1.0});
    CHECK(chart->series[1].points[1] == Point{0.75, 1.0});
    CHECK(chart->series[1].underflow == 0);
    CHECK(chart->series[1].overflow == 0);
    CHECK(chart->yAxis.maximum == Approx(2.1));

    const auto svg = visualization::exportSvg(*chart, ChartViewport{*chart}, 640.0, 400.0);
    REQUIRE(svg.has_value());
    CHECK(svg->find("1 below, 1 above axis") != std::string::npos);

    const std::array positive{0.0, 2.0, 50.0};
    const std::array logInput{
        visualization::HistogramInput{"log", "Log axis", core::Provenance::SimulatedData, positive}};
    const auto logChart = visualization::makeHistogramOverlay(
        "Log", "Non-positive values", logInput, 2,
        Axis{"x", "", 1.0, 100.0, AxisScale::Logarithmic}, "Events", "count");
    REQUIRE(logChart.has_value());
    CHECK(logChart->series[0].underflow == 1);
    CHECK(logChart->series[0].points[0].y == 1.0);
    CHECK(logChart->series[0].points[1].y == 1.0);

    const std::array duplicate{inputs[0], inputs[0]};
    CHECK(visualization::makeHistogramOverlay("Dup", "", duplicate, 2, linearAxis("x", 0.0, 1.0), "Events", "count").error() ==
        ChartError::InvalidSeries);
    const std::array nonFinite{std::numeric_limits<double>::quiet_NaN()};
    const std::array nanInput{
        visualization::HistogramInput{"nan", "NaN", core::Provenance::SimulatedData, nonFinite}};
    CHECK(visualization::makeHistogramOverlay("NaN", "", nanInput, 2, linearAxis("x", 0.0, 1.0), "Events", "count").error() ==
        ChartError::NonFiniteInput);
}

TEST_CASE("Series and scale colours are shared by every renderer", "[visualization][colour]") {
    CHECK(visualization::seriesColor(0) == visualization::RgbColor{0x00, 0x78, 0xD4});
    CHECK(visualization::seriesColor(1) == visualization::RgbColor{0xD8, 0x3B, 0x01});
    CHECK(visualization::seriesColor(8) == visualization::seriesColor(0));
    CHECK(visualization::scaleColor(0.0, 0.0, 1.0) == visualization::RgbColor{24, 72, 220});
    CHECK(visualization::scaleColor(1.0, 0.0, 1.0) == visualization::RgbColor{234, 72, 30});
}
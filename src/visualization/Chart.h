#pragma once

#include "core/Provenance.h"

#include <cstddef>
#include <cstdint>
#include <expected>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace x17::visualization {

enum class ChartKind {
    Histogram1D,
    Histogram2D,
    Scatter,
    Line,
    HeatMap,
    ConfidenceContour,
};

enum class AxisScale {
    Linear,
    Logarithmic,
};

enum class ChartError {
    EmptyData,
    InvalidBinCount,
    InvalidAxisRange,
    NonFiniteInput,
    DataOutsideAxis,
    InvalidGrid,
    InvalidViewport,
    InvalidZoom,
    UnknownSeries,
    InvalidSeries,
};

[[nodiscard]] constexpr const char* describe(ChartError error) noexcept {
    switch (error) {
    case ChartError::EmptyData: return "Chart data is empty.";
    case ChartError::InvalidBinCount: return "Histogram bin count must be greater than zero.";
    case ChartError::InvalidAxisRange: return "Axis range or scale is invalid.";
    case ChartError::NonFiniteInput: return "Chart data contains a non-finite value.";
    case ChartError::DataOutsideAxis: return "Chart data falls outside the configured axis range.";
    case ChartError::InvalidGrid: return "Heat-map dimensions do not match its values.";
    case ChartError::InvalidViewport: return "Chart viewport dimensions or coordinates are invalid.";
    case ChartError::InvalidZoom: return "Zoom factor must be finite and greater than zero.";
    case ChartError::UnknownSeries: return "The requested chart series does not exist.";
    case ChartError::InvalidSeries: return "Chart series identifiers and labels must be unique and non-empty.";
    }
    return "Unknown chart error.";
}

struct Axis {
    std::string label;
    std::string unit;
    double minimum{};
    double maximum{1.0};
    AxisScale scale{AxisScale::Linear};
};

struct Point {
    double x{};
    double y{};
    friend bool operator==(const Point&, const Point&) = default;
};

struct Series {
    std::string id;
    std::string label;
    core::Provenance provenance{core::Provenance::SimulatedData};
    bool visible{true};
    std::vector<Point> points;
    double pointWidth{};
    std::vector<double> binEdges;
    /// Histogram entries below / above the x axis (or non-positive on a logarithmic axis).
    std::size_t underflow{};
    std::size_t overflow{};
};

struct GridData {
    std::size_t xBins{};
    std::size_t yBins{};
    std::vector<double> values;
    core::Provenance provenance{core::Provenance::SimulatedData};
};

struct Chart {
    ChartKind kind{ChartKind::Scatter};
    std::string title;
    std::string description;
    Axis xAxis;
    Axis yAxis;
    std::vector<Series> series;
    std::optional<GridData> grid;
};

struct PlotRect {
    double left{};
    double top{};
    double width{};
    double height{};
};

struct ScreenPoint {
    double x{};
    double y{};
};

struct ChartBounds {
    double xMinimum{};
    double xMaximum{1.0};
    double yMinimum{};
    double yMaximum{1.0};
};

struct Tooltip {
    std::string seriesLabel;
    double x{};
    double y{};
    core::Provenance provenance{core::Provenance::SimulatedData};
    std::optional<double> colorValue;
};

struct RgbColor {
    std::uint8_t red{};
    std::uint8_t green{};
    std::uint8_t blue{};
    friend bool operator==(const RgbColor&, const RgbColor&) = default;
};

/// Colour of the series at the given index (shared by SVG export and on-screen rendering).
[[nodiscard]] RgbColor seriesColor(std::size_t index) noexcept;
/// Sequential colour scale for grid values; minimum maps to blue, maximum to red.
[[nodiscard]] RgbColor scaleColor(double value, double minimum, double maximum) noexcept;
/// Axis value at a fraction in [0, 1] of the axis, honouring a logarithmic scale.
[[nodiscard]] double axisValueAt(const Axis& axis, double fraction) noexcept;

/// One data set of an overlaid histogram.
struct HistogramInput {
    std::string id;
    std::string label;
    core::Provenance provenance{core::Provenance::SimulatedData};
    std::span<const double> values;
};

/// Builds a 1D histogram with one series per input, all sharing the same binning.
/// Unlike makeHistogram1D, entries outside the axis are counted in Series::underflow /
/// Series::overflow instead of rejecting the chart. Every input must be non-empty and finite.
[[nodiscard]] std::expected<Chart, ChartError> makeHistogramOverlay(
    std::string title, std::string description, std::span<const HistogramInput> inputs,
    std::size_t binCount, Axis xAxis, std::string yLabel, std::string yUnit);

class ChartViewport {
public:
    explicit ChartViewport(const Chart& chart) noexcept;

    [[nodiscard]] const ChartBounds& bounds() const noexcept { return bounds_; }
    void reset() noexcept { bounds_ = initialBounds_; }
    [[nodiscard]] std::expected<void, ChartError> zoomAt(double factor, double x, double y) noexcept;
    [[nodiscard]] std::expected<void, ChartError> pan(double xFraction, double yFraction) noexcept;
    [[nodiscard]] std::expected<ScreenPoint, ChartError> project(
        Point point, const PlotRect& plot) const noexcept;
    [[nodiscard]] std::expected<Point, ChartError> unproject(
        ScreenPoint point, const PlotRect& plot) const noexcept;

private:
    ChartBounds initialBounds_;
    ChartBounds bounds_;
    AxisScale xScale_{AxisScale::Linear};
    AxisScale yScale_{AxisScale::Linear};
};

[[nodiscard]] std::expected<Chart, ChartError> makeHistogram1D(
    std::string title, std::string description, std::span<const double> values,
    std::size_t binCount, Axis xAxis, std::string yLabel, std::string yUnit,
    core::Provenance provenance);

[[nodiscard]] std::expected<Chart, ChartError> makeHistogram2D(
    std::string title, std::string description, std::span<const Point> values,
    std::size_t xBins, std::size_t yBins, Axis xAxis, Axis yAxis,
    core::Provenance provenance);

[[nodiscard]] std::expected<Chart, ChartError> makeScatterPlot(
    std::string title, std::string description, std::vector<Series> series,
    Axis xAxis, Axis yAxis);

[[nodiscard]] std::expected<Chart, ChartError> makeLinePlot(
    std::string title, std::string description, std::vector<Series> series,
    Axis xAxis, Axis yAxis);

[[nodiscard]] std::expected<Chart, ChartError> makeHeatMap(
    std::string title, std::string description, std::size_t xBins, std::size_t yBins,
    std::vector<double> values, Axis xAxis, Axis yAxis, core::Provenance provenance);

[[nodiscard]] std::expected<Chart, ChartError> makeConfidenceContour(
    std::string title, std::string description, std::vector<Series> contours,
    Axis xAxis, Axis yAxis);

[[nodiscard]] std::expected<void, ChartError> setSeriesVisible(
    Chart& chart, std::string_view seriesId, bool visible) noexcept;

[[nodiscard]] std::optional<Tooltip> hitTest(
    const Chart& chart, const ChartViewport& viewport, const PlotRect& plot,
    ScreenPoint pointer, double maximumDistancePixels = 12.0);

[[nodiscard]] std::expected<std::string, ChartError> exportCsv(const Chart& chart);
[[nodiscard]] std::expected<std::string, ChartError> exportSvg(
    const Chart& chart, const ChartViewport& viewport, double width, double height);

} // namespace x17::visualization

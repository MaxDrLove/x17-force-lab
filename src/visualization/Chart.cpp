#include "visualization/Chart.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <format>
#include <limits>
#include <ranges>
#include <string>
#include <system_error>
#include <utility>

namespace x17::visualization {

namespace {

constexpr std::size_t kMaximumSvgElements = 50'000;
constexpr std::array<std::string_view, 8> kPalette{
    "#0078D4", "#D83B01", "#107C10", "#8764B8",
    "#008272", "#C239B3", "#498205", "#CA5010"};

[[nodiscard]] bool validScale(AxisScale scale) noexcept {
    return scale == AxisScale::Linear || scale == AxisScale::Logarithmic;
}

[[nodiscard]] bool validAxis(const Axis& axis) noexcept {
    return std::isfinite(axis.minimum) && std::isfinite(axis.maximum) &&
        axis.minimum < axis.maximum && validScale(axis.scale) &&
        (axis.scale != AxisScale::Logarithmic || axis.minimum > 0.0);
}

[[nodiscard]] double transformed(double value, AxisScale scale) noexcept {
    return scale == AxisScale::Logarithmic ? std::log10(value) : value;
}

[[nodiscard]] double untransformed(double value, AxisScale scale) noexcept {
    return scale == AxisScale::Logarithmic ? std::pow(10.0, value) : value;
}

[[nodiscard]] double axisValueAtFraction(const Axis& axis, double fraction) noexcept {
    const double minimum = transformed(axis.minimum, axis.scale);
    const double maximum = transformed(axis.maximum, axis.scale);
    return untransformed(minimum + fraction * (maximum - minimum), axis.scale);
}

[[nodiscard]] double axisFraction(const Axis& axis, double value) noexcept {
    const double minimum = transformed(axis.minimum, axis.scale);
    const double maximum = transformed(axis.maximum, axis.scale);
    return (transformed(value, axis.scale) - minimum) / (maximum - minimum);
}

[[nodiscard]] std::size_t binIndex(const Axis& axis, double value, std::size_t binCount) noexcept {
    if (value == axis.maximum) {
        return binCount - 1;
    }
    return std::min(binCount - 1, static_cast<std::size_t>(
        axisFraction(axis, value) * static_cast<double>(binCount)));
}

[[nodiscard]] std::string number(double value, int precision = 17) {
    std::array<char, 64> buffer{};
    const auto [end, error] = std::to_chars(
        buffer.data(), buffer.data() + buffer.size(), value, std::chars_format::general, precision);
    if (error != std::errc{}) {
        return "0";
    }
    return {buffer.data(), end};
}

[[nodiscard]] std::string csvField(std::string_view value) {
    if (value.find_first_of(",\"\r\n") == std::string_view::npos) {
        return std::string{value};
    }
    std::string escaped{"\""};
    for (const char character : value) {
        if (character == '"') {
            escaped += "\"\"";
        } else {
            escaped += character;
        }
    }
    escaped += '"';
    return escaped;
}

[[nodiscard]] std::string xmlText(std::string_view value) {
    std::string escaped;
    for (const char character : value) {
        switch (character) {
        case '&': escaped += "&amp;"; break;
        case '<': escaped += "&lt;"; break;
        case '>': escaped += "&gt;"; break;
        case '"': escaped += "&quot;"; break;
        case '\'': escaped += "&apos;"; break;
        default: escaped += character; break;
        }
    }
    return escaped;
}

[[nodiscard]] std::string_view chartKindLabel(ChartKind kind) noexcept {
    switch (kind) {
    case ChartKind::Histogram1D: return "Histogram 1D";
    case ChartKind::Histogram2D: return "Histogram 2D";
    case ChartKind::Scatter: return "Scatter";
    case ChartKind::Line: return "Line";
    case ChartKind::HeatMap: return "Heat map";
    case ChartKind::ConfidenceContour: return "Confidence contour";
    }
    return "Chart";
}

[[nodiscard]] std::expected<void, ChartError> validateSeries(
    const std::vector<Series>& series, const Axis& xAxis, const Axis& yAxis) {
    if (!validAxis(xAxis) || !validAxis(yAxis)) {
        return std::unexpected(ChartError::InvalidAxisRange);
    }
    if (series.empty()) {
        return std::unexpected(ChartError::EmptyData);
    }
    for (const auto& item : series) {
        if (item.id.empty() || item.label.empty() ||
            !std::isfinite(item.pointWidth) || item.pointWidth < 0.0 ||
            std::ranges::count(series, item.id, &Series::id) != 1) {
            return std::unexpected(ChartError::InvalidSeries);
        }
        if (item.points.empty()) {
            return std::unexpected(ChartError::EmptyData);
        }
        for (const auto& point : item.points) {
            if (!std::isfinite(point.x) || !std::isfinite(point.y)) {
                return std::unexpected(ChartError::NonFiniteInput);
            }
            if ((xAxis.scale == AxisScale::Logarithmic && point.x <= 0.0) ||
                (yAxis.scale == AxisScale::Logarithmic && point.y <= 0.0)) {
                return std::unexpected(ChartError::DataOutsideAxis);
            }
        }
    }
    return {};
}

[[nodiscard]] std::expected<Chart, ChartError> makePointChart(
    ChartKind kind, std::string title, std::string description, std::vector<Series> series,
    Axis xAxis, Axis yAxis) {
    const auto valid = validateSeries(series, xAxis, yAxis);
    if (!valid) {
        return std::unexpected(valid.error());
    }
    return Chart{
        .kind = kind,
        .title = std::move(title),
        .description = std::move(description),
        .xAxis = std::move(xAxis),
        .yAxis = std::move(yAxis),
        .series = std::move(series)};
}

[[nodiscard]] std::string axisLabel(const Axis& axis) {
    return axis.unit.empty() ? axis.label : std::format("{} ({})", axis.label, axis.unit);
}

[[nodiscard]] std::string colorForValue(double value, double minimum, double maximum) {
    const RgbColor color = scaleColor(value, minimum, maximum);
    return std::format("rgb({},{},{})", color.red, color.green, color.blue);
}

[[nodiscard]] std::size_t samplingStep(std::size_t count) noexcept {
    return std::max<std::size_t>(1, count / kMaximumSvgElements + (count % kMaximumSvgElements != 0));
}

} // namespace

RgbColor seriesColor(std::size_t index) noexcept {
    const std::string_view hex = kPalette[index % kPalette.size()];
    const auto channel = [hex](std::size_t offset) noexcept {
        unsigned int value = 0;
        (void)std::from_chars(hex.data() + offset, hex.data() + offset + 2, value, 16);
        return static_cast<std::uint8_t>(value);
    };
    return {channel(1), channel(3), channel(5)};
}

RgbColor scaleColor(double value, double minimum, double maximum) noexcept {
    const double fraction = maximum > minimum && std::isfinite(value)
        ? std::clamp((value - minimum) / (maximum - minimum), 0.0, 1.0)
        : 0.5;
    return {
        static_cast<std::uint8_t>(24.0 + fraction * 210.0),
        static_cast<std::uint8_t>(72.0 + (1.0 - std::abs(fraction - 0.5) * 2.0) * 120.0),
        static_cast<std::uint8_t>(220.0 - fraction * 190.0)};
}

double axisValueAt(const Axis& axis, double fraction) noexcept {
    return axisValueAtFraction(axis, fraction);
}

ChartViewport::ChartViewport(const Chart& chart) noexcept
    : initialBounds_{
        chart.xAxis.minimum, chart.xAxis.maximum, chart.yAxis.minimum, chart.yAxis.maximum},
      bounds_(initialBounds_),
      xScale_(chart.xAxis.scale),
      yScale_(chart.yAxis.scale) {}

std::expected<void, ChartError> ChartViewport::zoomAt(double factor, double x, double y) noexcept {
    if (!std::isfinite(factor) || factor <= 0.0) {
        return std::unexpected(ChartError::InvalidZoom);
    }
    if (!std::isfinite(x) || !std::isfinite(y) ||
        (xScale_ == AxisScale::Logarithmic && x <= 0.0) ||
        (yScale_ == AxisScale::Logarithmic && y <= 0.0)) {
        return std::unexpected(ChartError::NonFiniteInput);
    }

    const double xAnchor = transformed(x, xScale_);
    const double yAnchor = transformed(y, yScale_);
    const double xMinimum = xAnchor + (transformed(bounds_.xMinimum, xScale_) - xAnchor) * factor;
    const double xMaximum = xAnchor + (transformed(bounds_.xMaximum, xScale_) - xAnchor) * factor;
    const double yMinimum = yAnchor + (transformed(bounds_.yMinimum, yScale_) - yAnchor) * factor;
    const double yMaximum = yAnchor + (transformed(bounds_.yMaximum, yScale_) - yAnchor) * factor;
    ChartBounds next{
        untransformed(xMinimum, xScale_), untransformed(xMaximum, xScale_),
        untransformed(yMinimum, yScale_), untransformed(yMaximum, yScale_)};
    if (!std::isfinite(next.xMinimum) || !std::isfinite(next.xMaximum) ||
        !std::isfinite(next.yMinimum) || !std::isfinite(next.yMaximum) ||
        next.xMinimum >= next.xMaximum || next.yMinimum >= next.yMaximum ||
        (xScale_ == AxisScale::Logarithmic && next.xMinimum <= 0.0) ||
        (yScale_ == AxisScale::Logarithmic && next.yMinimum <= 0.0)) {
        return std::unexpected(ChartError::InvalidViewport);
    }
    bounds_ = next;
    return {};
}

std::expected<void, ChartError> ChartViewport::pan(double xFraction, double yFraction) noexcept {
    if (!std::isfinite(xFraction) || !std::isfinite(yFraction)) {
        return std::unexpected(ChartError::NonFiniteInput);
    }
    const double xRange = transformed(bounds_.xMaximum, xScale_) -
        transformed(bounds_.xMinimum, xScale_);
    const double yRange = transformed(bounds_.yMaximum, yScale_) -
        transformed(bounds_.yMinimum, yScale_);
    ChartBounds next{
        untransformed(transformed(bounds_.xMinimum, xScale_) + xFraction * xRange, xScale_),
        untransformed(transformed(bounds_.xMaximum, xScale_) + xFraction * xRange, xScale_),
        untransformed(transformed(bounds_.yMinimum, yScale_) + yFraction * yRange, yScale_),
        untransformed(transformed(bounds_.yMaximum, yScale_) + yFraction * yRange, yScale_)};
    if (!std::isfinite(next.xMinimum) || !std::isfinite(next.xMaximum) ||
        !std::isfinite(next.yMinimum) || !std::isfinite(next.yMaximum) ||
        next.xMinimum >= next.xMaximum || next.yMinimum >= next.yMaximum ||
        (xScale_ == AxisScale::Logarithmic && next.xMinimum <= 0.0) ||
        (yScale_ == AxisScale::Logarithmic && next.yMinimum <= 0.0)) {
        return std::unexpected(ChartError::InvalidViewport);
    }
    bounds_ = next;
    return {};
}

std::expected<ScreenPoint, ChartError> ChartViewport::project(
    Point point, const PlotRect& plot) const noexcept {
    if (!std::isfinite(plot.left) || !std::isfinite(plot.top) ||
        !std::isfinite(plot.width) || !std::isfinite(plot.height) ||
        plot.width <= 0.0 || plot.height <= 0.0) {
        return std::unexpected(ChartError::InvalidViewport);
    }
    if (!std::isfinite(point.x) || !std::isfinite(point.y)) {
        return std::unexpected(ChartError::NonFiniteInput);
    }
    if ((xScale_ == AxisScale::Logarithmic && point.x <= 0.0) ||
        (yScale_ == AxisScale::Logarithmic && point.y <= 0.0)) {
        return std::unexpected(ChartError::DataOutsideAxis);
    }

    const double xMinimum = transformed(bounds_.xMinimum, xScale_);
    const double xMaximum = transformed(bounds_.xMaximum, xScale_);
    const double yMinimum = transformed(bounds_.yMinimum, yScale_);
    const double yMaximum = transformed(bounds_.yMaximum, yScale_);
    const double x = plot.left +
        (transformed(point.x, xScale_) - xMinimum) / (xMaximum - xMinimum) * plot.width;
    const double y = plot.top + plot.height -
        (transformed(point.y, yScale_) - yMinimum) / (yMaximum - yMinimum) * plot.height;
    if (!std::isfinite(x) || !std::isfinite(y)) {
        return std::unexpected(ChartError::InvalidViewport);
    }
    return ScreenPoint{x, y};
}

std::expected<Point, ChartError> ChartViewport::unproject(
    ScreenPoint point, const PlotRect& plot) const noexcept {
    if (!std::isfinite(plot.left) || !std::isfinite(plot.top) ||
        !std::isfinite(plot.width) || !std::isfinite(plot.height) ||
        plot.width <= 0.0 || plot.height <= 0.0 ||
        !std::isfinite(point.x) || !std::isfinite(point.y)) {
        return std::unexpected(ChartError::InvalidViewport);
    }

    const double xMinimum = transformed(bounds_.xMinimum, xScale_);
    const double xMaximum = transformed(bounds_.xMaximum, xScale_);
    const double yMinimum = transformed(bounds_.yMinimum, yScale_);
    const double yMaximum = transformed(bounds_.yMaximum, yScale_);
    const double xFraction = (point.x - plot.left) / plot.width;
    const double yFraction = (plot.top + plot.height - point.y) / plot.height;
    const Point value{
        untransformed(xMinimum + xFraction * (xMaximum - xMinimum), xScale_),
        untransformed(yMinimum + yFraction * (yMaximum - yMinimum), yScale_)};
    if (!std::isfinite(value.x) || !std::isfinite(value.y)) {
        return std::unexpected(ChartError::InvalidViewport);
    }
    return value;
}

std::expected<Chart, ChartError> makeHistogram1D(
    std::string title, std::string description, std::span<const double> values,
    std::size_t binCount, Axis xAxis, std::string yLabel, std::string yUnit,
    core::Provenance provenance) {
    if (values.empty()) {
        return std::unexpected(ChartError::EmptyData);
    }
    if (binCount == 0) {
        return std::unexpected(ChartError::InvalidBinCount);
    }
    if (!validAxis(xAxis)) {
        return std::unexpected(ChartError::InvalidAxisRange);
    }
    if (binCount > std::vector<double>{}.max_size()) {
        return std::unexpected(ChartError::InvalidBinCount);
    }

    std::vector<double> counts(binCount);
    for (const double value : values) {
        if (!std::isfinite(value)) {
            return std::unexpected(ChartError::NonFiniteInput);
        }
        if (value < xAxis.minimum || value > xAxis.maximum ||
            (xAxis.scale == AxisScale::Logarithmic && value <= 0.0)) {
            return std::unexpected(ChartError::DataOutsideAxis);
        }
        ++counts[binIndex(xAxis, value, binCount)];
    }

    const double maximumCount = *std::ranges::max_element(counts);
    Series histogram{
        .id = "histogram",
        .label = "Events",
        .provenance = provenance,
        .points = {},
        .pointWidth = xAxis.scale == AxisScale::Linear
            ? (xAxis.maximum - xAxis.minimum) / static_cast<double>(binCount)
            : 0.0,
        .binEdges = {}};
    histogram.points.reserve(binCount);
    histogram.binEdges.reserve(binCount + 1);
    for (std::size_t index = 0; index <= binCount; ++index) {
        histogram.binEdges.push_back(
            axisValueAtFraction(xAxis, static_cast<double>(index) / static_cast<double>(binCount)));
    }
    for (std::size_t index = 0; index < binCount; ++index) {
        const double center = axisValueAtFraction(
            xAxis, (static_cast<double>(index) + 0.5) / static_cast<double>(binCount));
        histogram.points.push_back({center, counts[index]});
    }
    return Chart{
        .kind = ChartKind::Histogram1D,
        .title = std::move(title),
        .description = std::move(description),
        .xAxis = std::move(xAxis),
        .yAxis = Axis{std::move(yLabel), std::move(yUnit), 0.0, std::max(1.0, maximumCount * 1.05)},
        .series = {std::move(histogram)}};
}

std::expected<Chart, ChartError> makeHistogramOverlay(
    std::string title, std::string description, std::span<const HistogramInput> inputs,
    std::size_t binCount, Axis xAxis, std::string yLabel, std::string yUnit) {
    if (inputs.empty()) {
        return std::unexpected(ChartError::EmptyData);
    }
    if (binCount == 0 || binCount > 100'000) {
        return std::unexpected(ChartError::InvalidBinCount);
    }
    if (!validAxis(xAxis)) {
        return std::unexpected(ChartError::InvalidAxisRange);
    }

    std::vector<double> edges;
    edges.reserve(binCount + 1);
    for (std::size_t index = 0; index <= binCount; ++index) {
        edges.push_back(axisValueAtFraction(xAxis, static_cast<double>(index) / static_cast<double>(binCount)));
    }

    std::vector<Series> series;
    series.reserve(inputs.size());
    double maximumCount = 0.0;
    for (const auto& input : inputs) {
        if (input.id.empty() || input.label.empty() ||
            std::ranges::count(inputs, input.id, &HistogramInput::id) != 1) {
            return std::unexpected(ChartError::InvalidSeries);
        }
        if (input.values.empty()) {
            return std::unexpected(ChartError::EmptyData);
        }
        std::vector<double> counts(binCount);
        std::size_t underflow = 0;
        std::size_t overflow = 0;
        for (const double value : input.values) {
            if (!std::isfinite(value)) {
                return std::unexpected(ChartError::NonFiniteInput);
            }
            if (value < xAxis.minimum || (xAxis.scale == AxisScale::Logarithmic && value <= 0.0)) {
                ++underflow;
            } else if (value > xAxis.maximum) {
                ++overflow;
            } else {
                ++counts[binIndex(xAxis, value, binCount)];
            }
        }
        maximumCount = std::max(maximumCount, *std::ranges::max_element(counts));
        Series histogram{
            .id = input.id,
            .label = input.label,
            .provenance = input.provenance,
            .points = {},
            .pointWidth = xAxis.scale == AxisScale::Linear
                ? (xAxis.maximum - xAxis.minimum) / static_cast<double>(binCount)
                : 0.0,
            .binEdges = edges,
            .underflow = underflow,
            .overflow = overflow};
        histogram.points.reserve(binCount);
        for (std::size_t index = 0; index < binCount; ++index) {
            const double center = axisValueAtFraction(
                xAxis, (static_cast<double>(index) + 0.5) / static_cast<double>(binCount));
            histogram.points.push_back({center, counts[index]});
        }
        series.push_back(std::move(histogram));
    }
    return Chart{
        .kind = ChartKind::Histogram1D,
        .title = std::move(title),
        .description = std::move(description),
        .xAxis = std::move(xAxis),
        .yAxis = Axis{std::move(yLabel), std::move(yUnit), 0.0, std::max(1.0, maximumCount * 1.05)},
        .series = std::move(series)};
}

std::expected<Chart, ChartError> makeHistogram2D(
    std::string title, std::string description, std::span<const Point> values,
    std::size_t xBins, std::size_t yBins, Axis xAxis, Axis yAxis,
    core::Provenance provenance) {
    if (values.empty()) {
        return std::unexpected(ChartError::EmptyData);
    }
    if (xBins == 0 || yBins == 0 ||
        xBins > std::numeric_limits<std::size_t>::max() / yBins) {
        return std::unexpected(ChartError::InvalidBinCount);
    }
    if (!validAxis(xAxis) || !validAxis(yAxis)) {
        return std::unexpected(ChartError::InvalidAxisRange);
    }
    GridData grid{xBins, yBins, std::vector<double>(xBins * yBins), provenance};
    for (const auto& point : values) {
        if (!std::isfinite(point.x) || !std::isfinite(point.y)) {
            return std::unexpected(ChartError::NonFiniteInput);
        }
        if (point.x < xAxis.minimum || point.x > xAxis.maximum ||
            point.y < yAxis.minimum || point.y > yAxis.maximum ||
            (xAxis.scale == AxisScale::Logarithmic && point.x <= 0.0) ||
            (yAxis.scale == AxisScale::Logarithmic && point.y <= 0.0)) {
            return std::unexpected(ChartError::DataOutsideAxis);
        }
        const std::size_t x = binIndex(xAxis, point.x, xBins);
        const std::size_t y = binIndex(yAxis, point.y, yBins);
        ++grid.values[y * xBins + x];
    }
    Chart chart{
        .kind = ChartKind::Histogram2D,
        .title = std::move(title),
        .description = std::move(description),
        .xAxis = std::move(xAxis),
        .yAxis = std::move(yAxis),
        .grid = std::move(grid)};
    return chart;
}

std::expected<Chart, ChartError> makeScatterPlot(
    std::string title, std::string description, std::vector<Series> series,
    Axis xAxis, Axis yAxis) {
    return makePointChart(ChartKind::Scatter, std::move(title), std::move(description),
        std::move(series), std::move(xAxis), std::move(yAxis));
}

std::expected<Chart, ChartError> makeLinePlot(
    std::string title, std::string description, std::vector<Series> series,
    Axis xAxis, Axis yAxis) {
    return makePointChart(ChartKind::Line, std::move(title), std::move(description),
        std::move(series), std::move(xAxis), std::move(yAxis));
}

std::expected<Chart, ChartError> makeHeatMap(
    std::string title, std::string description, std::size_t xBins, std::size_t yBins,
    std::vector<double> values, Axis xAxis, Axis yAxis, core::Provenance provenance) {
    if (xBins == 0 || yBins == 0 ||
        xBins > std::numeric_limits<std::size_t>::max() / yBins) {
        return std::unexpected(ChartError::InvalidGrid);
    }
    if (values.size() != xBins * yBins) {
        return std::unexpected(ChartError::InvalidGrid);
    }
    if (!validAxis(xAxis) || !validAxis(yAxis)) {
        return std::unexpected(ChartError::InvalidAxisRange);
    }
    if (std::ranges::any_of(values, [](double value) { return !std::isfinite(value); })) {
        return std::unexpected(ChartError::NonFiniteInput);
    }
    return Chart{
        .kind = ChartKind::HeatMap,
        .title = std::move(title),
        .description = std::move(description),
        .xAxis = std::move(xAxis),
        .yAxis = std::move(yAxis),
        .grid = GridData{xBins, yBins, std::move(values), provenance}};
}

std::expected<Chart, ChartError> makeConfidenceContour(
    std::string title, std::string description, std::vector<Series> contours,
    Axis xAxis, Axis yAxis) {
    return makePointChart(ChartKind::ConfidenceContour, std::move(title), std::move(description),
        std::move(contours), std::move(xAxis), std::move(yAxis));
}

std::expected<void, ChartError> setSeriesVisible(
    Chart& chart, std::string_view seriesId, bool visible) noexcept {
    const auto found = std::ranges::find(chart.series, seriesId, &Series::id);
    if (found == chart.series.end()) {
        return std::unexpected(ChartError::UnknownSeries);
    }
    found->visible = visible;
    return {};
}

std::optional<Tooltip> hitTest(
    const Chart& chart, const ChartViewport& viewport, const PlotRect& plot,
    ScreenPoint pointer, double maximumDistancePixels) {
    if (!std::isfinite(maximumDistancePixels) || maximumDistancePixels < 0.0 ||
        pointer.x < plot.left || pointer.x > plot.left + plot.width ||
        pointer.y < plot.top || pointer.y > plot.top + plot.height) {
        return std::nullopt;
    }

    if (chart.grid) {
        const auto dataPoint = viewport.unproject(pointer, plot);
        if (!dataPoint) {
            return std::nullopt;
        }
        if (dataPoint->x < chart.xAxis.minimum || dataPoint->x > chart.xAxis.maximum ||
            dataPoint->y < chart.yAxis.minimum || dataPoint->y > chart.yAxis.maximum) {
            return std::nullopt;
        }
        const auto& grid = *chart.grid;
        const std::size_t x = binIndex(chart.xAxis, dataPoint->x, grid.xBins);
        const std::size_t y = binIndex(chart.yAxis, dataPoint->y, grid.yBins);
        const double cellX = axisValueAtFraction(
            chart.xAxis, (static_cast<double>(x) + 0.5) / static_cast<double>(grid.xBins));
        const double cellY = axisValueAtFraction(
            chart.yAxis, (static_cast<double>(y) + 0.5) / static_cast<double>(grid.yBins));
        return Tooltip{"Grid cell", cellX, cellY, grid.provenance,
            grid.values[y * grid.xBins + x]};
    }

    std::optional<Tooltip> nearest;
    double nearestDistanceSquared = maximumDistancePixels * maximumDistancePixels;
    for (const auto& series : chart.series) {
        if (!series.visible) {
            continue;
        }
        const std::size_t step = samplingStep(series.points.size());
        for (std::size_t index = 0; index < series.points.size(); index += step) {
            const auto& point = series.points[index];
            const auto projected = viewport.project(point, plot);
            if (!projected) {
                continue;
            }
            const double dx = projected->x - pointer.x;
            const double dy = projected->y - pointer.y;
            const double distanceSquared = dx * dx + dy * dy;
            if (distanceSquared <= nearestDistanceSquared) {
                nearestDistanceSquared = distanceSquared;
                nearest = Tooltip{series.label, point.x, point.y, series.provenance, std::nullopt};
            }
        }
    }
    return nearest;
}

std::expected<std::string, ChartError> exportCsv(const Chart& chart) {
    if (chart.grid && (chart.grid->xBins == 0 || chart.grid->yBins == 0 ||
        chart.grid->xBins > std::numeric_limits<std::size_t>::max() / chart.grid->yBins ||
        chart.grid->values.size() != chart.grid->xBins * chart.grid->yBins)) {
        return std::unexpected(ChartError::InvalidGrid);
    }
    if (!validAxis(chart.xAxis) || !validAxis(chart.yAxis)) {
        return std::unexpected(ChartError::InvalidAxisRange);
    }

    std::string output{"chart_type,title,series,provenance,x,x_unit,y,y_unit,value,x_min,x_max,point_width\r\n"};
    const std::string kind{chartKindLabel(chart.kind)};
    const auto title = csvField(chart.title);
    if (chart.grid) {
        const auto& grid = *chart.grid;
        for (std::size_t y = 0; y < grid.yBins; ++y) {
            for (std::size_t x = 0; x < grid.xBins; ++x) {
                const double xCenter = axisValueAtFraction(
                    chart.xAxis, (static_cast<double>(x) + 0.5) / static_cast<double>(grid.xBins));
                const double yCenter = axisValueAtFraction(
                    chart.yAxis, (static_cast<double>(y) + 0.5) / static_cast<double>(grid.yBins));
                output += kind + ',' + title + ",Grid," +
                    std::string{core::label(grid.provenance)} + ',' +
                    number(xCenter) + ',' + csvField(chart.xAxis.unit) + ',' +
                    number(yCenter) + ',' + csvField(chart.yAxis.unit) + ',' +
                    number(grid.values[y * grid.xBins + x]) + ",,,\r\n";
            }
        }
        return output;
    }

    for (const auto& series : chart.series) {
        if (!series.visible) {
            continue;
        }
        for (std::size_t index = 0; index < series.points.size(); ++index) {
            const auto& point = series.points[index];
            if (!std::isfinite(point.x) || !std::isfinite(point.y)) {
                return std::unexpected(ChartError::NonFiniteInput);
            }
            const bool hasEdges = series.binEdges.size() == series.points.size() + 1;
            output += kind + ',' + title + ',' + csvField(series.label) + ',' +
                std::string{core::label(series.provenance)} + ',' +
                number(point.x) + ',' + csvField(chart.xAxis.unit) + ',' +
                number(point.y) + ',' + csvField(chart.yAxis.unit) + ",,";
            if (hasEdges) {
                output += number(series.binEdges[index]) + ',' + number(series.binEdges[index + 1]);
            } else {
                output += ',';
            }
            output += ',' + number(series.pointWidth) + "\r\n";
        }
    }
    return output;
}

std::expected<std::string, ChartError> exportSvg(
    const Chart& chart, const ChartViewport& viewport, double width, double height) {
    if (!std::isfinite(width) || !std::isfinite(height) || width < 320.0 || height < 220.0) {
        return std::unexpected(ChartError::InvalidViewport);
    }
    if (!validAxis(chart.xAxis) || !validAxis(chart.yAxis)) {
        return std::unexpected(ChartError::InvalidAxisRange);
    }
    if (chart.grid && (chart.grid->xBins == 0 || chart.grid->yBins == 0 ||
        chart.grid->xBins > std::numeric_limits<std::size_t>::max() / chart.grid->yBins ||
        chart.grid->values.size() != chart.grid->xBins * chart.grid->yBins)) {
        return std::unexpected(ChartError::InvalidGrid);
    }

    const PlotRect plot{72.0, 48.0, width - 104.0, height - 108.0};
    std::string svg = std::format(
        "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"{}\" height=\"{}\" viewBox=\"0 0 {} {}\">",
        number(width), number(height), number(width), number(height));
    svg += "<title>" + xmlText(chart.title) + "</title><desc>" +
        xmlText(chart.description) + "</desc>";
    svg += std::format(
        "<rect width=\"100%\" height=\"100%\" fill=\"white\"/><text x=\"{}\" y=\"26\" "
        "font-family=\"Segoe UI,sans-serif\" font-size=\"16\" font-weight=\"600\">{}</text>",
        number(width / 2.0), xmlText(chart.title));
    svg += "<g stroke=\"#D1D1D1\" stroke-width=\"1\">";
    for (int tick = 0; tick <= 5; ++tick) {
        const double x = plot.left + plot.width * static_cast<double>(tick) / 5.0;
        const double y = plot.top + plot.height * static_cast<double>(tick) / 5.0;
        svg += std::format(
            "<path d=\"M {} {} H {} M {} {} V {}\"/>",
            number(plot.left), number(y), number(plot.left + plot.width),
            number(x), number(plot.top), number(plot.top + plot.height));
    }
    svg += "</g>";
    svg += std::format(
        "<g fill=\"#222\" font-family=\"Segoe UI,sans-serif\" font-size=\"11\">"
        "<text x=\"{}\" y=\"{}\" text-anchor=\"middle\">{}</text>"
        "<text x=\"16\" y=\"{}\" text-anchor=\"middle\" transform=\"rotate(-90 16 {})\">{}</text>"
        "<text x=\"{}\" y=\"{}\">{}</text><text x=\"{}\" y=\"{}\" text-anchor=\"end\">{}</text>"
        "<text x=\"{}\" y=\"{}\">{}</text><text x=\"{}\" y=\"{}\" text-anchor=\"end\">{}</text></g>",
        number(plot.left + plot.width / 2.0), number(height - 18.0), xmlText(axisLabel(chart.xAxis)),
        number(plot.top + plot.height / 2.0), number(plot.top + plot.height / 2.0), xmlText(axisLabel(chart.yAxis)),
        number(plot.left), number(plot.top + plot.height + 16.0), number(viewport.bounds().xMinimum, 6),
        number(plot.left + plot.width), number(plot.top + plot.height + 16.0), number(viewport.bounds().xMaximum, 6),
        number(plot.left - 8.0), number(plot.top + plot.height), number(viewport.bounds().yMinimum, 6),
        number(plot.left - 8.0), number(plot.top + 10.0), number(viewport.bounds().yMaximum, 6));

    svg += std::format(
        "<defs><clipPath id=\"plotClip\"><rect x=\"{}\" y=\"{}\" width=\"{}\" height=\"{}\"/></clipPath></defs>"
        "<g clip-path=\"url(#plotClip)\">",
        number(plot.left), number(plot.top), number(plot.width), number(plot.height));

    if (chart.grid) {
        const auto& grid = *chart.grid;
        const auto [minimum, maximum] = std::ranges::minmax(grid.values);
        const double density = std::sqrt(static_cast<double>(grid.xBins) *
            static_cast<double>(grid.yBins) / static_cast<double>(kMaximumSvgElements));
        const std::size_t blockStep = std::max<std::size_t>(1,
            static_cast<std::size_t>(std::ceil(density)));
        const std::size_t xStep = std::min(grid.xBins, blockStep);
        const std::size_t yStep = std::min(grid.yBins, blockStep);
        for (std::size_t yIndex = 0; yIndex < grid.yBins; yIndex += yStep) {
            for (std::size_t xIndex = 0; xIndex < grid.xBins; xIndex += xStep) {
                const std::size_t xEnd = std::min(xIndex + xStep, grid.xBins);
                const std::size_t yEnd = std::min(yIndex + yStep, grid.yBins);
                long double sum = 0.0L;
                std::size_t cellCount = 0;
                for (std::size_t y = yIndex; y < yEnd; ++y) {
                    for (std::size_t x = xIndex; x < xEnd; ++x) {
                        sum += grid.values[y * grid.xBins + x];
                        ++cellCount;
                    }
                }
                const double x0 = axisValueAtFraction(
                    chart.xAxis, static_cast<double>(xIndex) / static_cast<double>(grid.xBins));
                const double x1 = axisValueAtFraction(
                    chart.xAxis, static_cast<double>(xEnd) / static_cast<double>(grid.xBins));
                const double y0 = axisValueAtFraction(
                    chart.yAxis, static_cast<double>(yIndex) / static_cast<double>(grid.yBins));
                const double y1 = axisValueAtFraction(
                    chart.yAxis, static_cast<double>(yEnd) / static_cast<double>(grid.yBins));
                const auto topLeft = viewport.project({x0, y1}, plot);
                const auto bottomRight = viewport.project({x1, y0}, plot);
                if (!topLeft || !bottomRight || cellCount == 0) {
                    continue;
                }
                svg += std::format(
                    "<rect x=\"{}\" y=\"{}\" width=\"{}\" height=\"{}\" fill=\"{}\"/>",
                    number(topLeft->x), number(topLeft->y),
                    number(std::max(0.0, bottomRight->x - topLeft->x)),
                    number(std::max(0.0, bottomRight->y - topLeft->y)),
                    colorForValue(static_cast<double>(sum / static_cast<long double>(cellCount)),
                        minimum, maximum));
            }
        }
    }

    for (std::size_t seriesIndex = 0; seriesIndex < chart.series.size(); ++seriesIndex) {
        const auto& series = chart.series[seriesIndex];
        if (!series.visible) {
            continue;
        }
        const std::string color{kPalette[seriesIndex % kPalette.size()]};
        if (chart.kind == ChartKind::Histogram1D &&
            series.binEdges.size() == series.points.size() + 1 && seriesIndex > 0) {
            // Overlaid histograms after the first are drawn as step outlines so that both stay visible.
            std::string path;
            for (std::size_t index = 0; index < series.points.size(); ++index) {
                const auto left = viewport.project({series.binEdges[index], series.points[index].y}, plot);
                const auto right = viewport.project({series.binEdges[index + 1], series.points[index].y}, plot);
                if (!left || !right) {
                    continue;
                }
                path += path.empty() ? "M " : " L ";
                path += number(left->x) + ' ' + number(left->y) + " L " + number(right->x) + ' ' + number(right->y);
            }
            if (!path.empty()) {
                svg += std::format(
                    "<path d=\"{}\" fill=\"none\" stroke=\"{}\" stroke-width=\"2\"/>", path, color);
            }
        } else if (chart.kind == ChartKind::Histogram1D &&
            series.binEdges.size() == series.points.size() + 1) {
            const std::size_t step = samplingStep(series.points.size());
            for (std::size_t index = 0; index < series.points.size(); index += step) {
                const auto& point = series.points[index];
                const auto top = viewport.project({point.x, point.y}, plot);
                const auto bottom = viewport.project({point.x, chart.yAxis.minimum}, plot);
                const auto left = viewport.project({series.binEdges[index], chart.yAxis.minimum}, plot);
                const auto right = viewport.project({series.binEdges[index + 1], chart.yAxis.minimum}, plot);
                if (!top || !bottom || !left || !right) {
                    continue;
                }
                svg += std::format(
                    "<rect x=\"{}\" y=\"{}\" width=\"{}\" height=\"{}\" fill=\"{}\" fill-opacity=\"0.82\"/>",
                    number(left->x), number(top->y), number(std::max(0.0, right->x - left->x)),
                    number(std::max(0.0, bottom->y - top->y)), color);
            }
        } else if (chart.kind == ChartKind::Line || chart.kind == ChartKind::ConfidenceContour) {
            const std::size_t step = samplingStep(series.points.size());
            std::string path;
            for (std::size_t index = 0; index < series.points.size(); index += step) {
                const auto projected = viewport.project(series.points[index], plot);
                if (!projected) {
                    continue;
                }
                path += path.empty() ? "M " : " L ";
                path += number(projected->x) + ' ' + number(projected->y);
            }
            if (!path.empty()) {
                svg += std::format(
                    "<path d=\"{}\" fill=\"none\" stroke=\"{}\" stroke-width=\"2\"/>",
                    path, color);
            }
        } else {
            const std::size_t step = samplingStep(series.points.size());
            for (std::size_t index = 0; index < series.points.size(); index += step) {
                const auto projected = viewport.project(series.points[index], plot);
                if (projected) {
                    svg += std::format(
                        "<circle cx=\"{}\" cy=\"{}\" r=\"2.5\" fill=\"{}\"/>",
                        number(projected->x), number(projected->y), color);
                }
            }
        }
    }
    svg += "</g>";

    if (chart.grid) {
        svg += std::format(
            "<text x=\"{}\" y=\"{}\" font-family=\"Segoe UI,sans-serif\" font-size=\"11\">{}</text>",
            number(plot.left), number(height - 2.0),
            xmlText(std::format("{} ({})", chartKindLabel(chart.kind),
                core::label(chart.grid->provenance))));
    } else {
        std::size_t visibleIndex = 0;
        for (std::size_t seriesIndex = 0; seriesIndex < chart.series.size(); ++seriesIndex) {
            const auto& series = chart.series[seriesIndex];
            if (!series.visible) {
                continue;
            }
            ++visibleIndex;
            const std::string color{kPalette[seriesIndex % kPalette.size()]};
            std::string legend = std::format("{} ({})", series.label, core::label(series.provenance));
            if (series.underflow > 0 || series.overflow > 0) {
                legend += std::format(" | {} below, {} above axis", series.underflow, series.overflow);
            }
            const double y = height - 4.0 - static_cast<double>(visibleIndex - 1) * 16.0;
            svg += std::format(
                "<g font-family=\"Segoe UI,sans-serif\" font-size=\"11\"><rect x=\"{}\" y=\"{}\" width=\"10\" height=\"10\" fill=\"{}\"/>"
                "<text x=\"{}\" y=\"{}\">{}</text></g>",
                number(width - 300.0), number(y - 9.0), color,
                number(width - 284.0), number(y), xmlText(legend));
        }
    }
    svg += "</svg>";
    return svg;
}

} // namespace x17::visualization

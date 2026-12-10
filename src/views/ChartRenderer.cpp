#include "pch.h"

#include "ChartRenderer.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <format>
#include <string>

namespace mux = winrt::Microsoft::UI::Xaml;
namespace muxc = winrt::Microsoft::UI::Xaml::Controls;
namespace muxm = winrt::Microsoft::UI::Xaml::Media;
namespace muxs = winrt::Microsoft::UI::Xaml::Shapes;
namespace wf = winrt::Windows::Foundation;

namespace x17::views {

namespace {

constexpr std::size_t kMaximumMarkers = 4000;
constexpr std::size_t kMaximumGridCells = 6400;

[[nodiscard]] muxm::SolidColorBrush brushFor(visualization::RgbColor color, std::uint8_t alpha = 255) {
    return muxm::SolidColorBrush{winrt::Windows::UI::Color{alpha, color.red, color.green, color.blue}};
}

[[nodiscard]] muxs::Line makeLine(
    double x1, double y1, double x2, double y2, const muxm::Brush& brush, double thickness = 1.0) {
    muxs::Line line;
    line.X1(x1);
    line.Y1(y1);
    line.X2(x2);
    line.Y2(y2);
    line.Stroke(brush);
    line.StrokeThickness(thickness);
    return line;
}

[[nodiscard]] muxc::TextBlock makeText(const std::string& text, double fontSize = 11.0) {
    muxc::TextBlock block;
    block.Text(winrt::to_hstring(text));
    block.FontSize(fontSize);
    return block;
}

[[nodiscard]] std::string axisTitle(const visualization::Axis& axis) {
    return std::format("{} ({})", axis.label, axis.unit.empty() ? "dimensionless" : axis.unit);
}

void drawGridCells(
    const muxc::Canvas& data, const visualization::Chart& chart,
    const visualization::ChartViewport& viewport, const visualization::PlotRect& plot) {
    const auto& grid = *chart.grid;
    if (grid.xBins == 0 || grid.yBins == 0 || grid.values.size() != grid.xBins * grid.yBins) {
        return;
    }
    const auto [minimum, maximum] = std::ranges::minmax(grid.values);
    const double density = std::sqrt(static_cast<double>(grid.xBins) *
        static_cast<double>(grid.yBins) / static_cast<double>(kMaximumGridCells));
    const std::size_t block = std::max<std::size_t>(1, static_cast<std::size_t>(std::ceil(density)));
    const bool skipEmpty = chart.kind == visualization::ChartKind::Histogram2D;
    for (std::size_t yIndex = 0; yIndex < grid.yBins; yIndex += block) {
        for (std::size_t xIndex = 0; xIndex < grid.xBins; xIndex += block) {
            const std::size_t xEnd = std::min(xIndex + block, grid.xBins);
            const std::size_t yEnd = std::min(yIndex + block, grid.yBins);
            double sum = 0.0;
            std::size_t cells = 0;
            for (std::size_t y = yIndex; y < yEnd; ++y) {
                for (std::size_t x = xIndex; x < xEnd; ++x) {
                    sum += grid.values[y * grid.xBins + x];
                    ++cells;
                }
            }
            const double value = sum / static_cast<double>(cells);
            if (skipEmpty && value <= 0.0) {
                continue;
            }
            const double x0 = visualization::axisValueAt(
                chart.xAxis, static_cast<double>(xIndex) / static_cast<double>(grid.xBins));
            const double x1 = visualization::axisValueAt(
                chart.xAxis, static_cast<double>(xEnd) / static_cast<double>(grid.xBins));
            const double y0 = visualization::axisValueAt(
                chart.yAxis, static_cast<double>(yIndex) / static_cast<double>(grid.yBins));
            const double y1 = visualization::axisValueAt(
                chart.yAxis, static_cast<double>(yEnd) / static_cast<double>(grid.yBins));
            const auto topLeft = viewport.project({x0, y1}, plot);
            const auto bottomRight = viewport.project({x1, y0}, plot);
            if (!topLeft || !bottomRight) {
                continue;
            }
            muxs::Rectangle cell;
            cell.Width(std::max(0.0, bottomRight->x - topLeft->x) + 0.5);
            cell.Height(std::max(0.0, bottomRight->y - topLeft->y) + 0.5);
            cell.Fill(brushFor(visualization::scaleColor(value, skipEmpty ? 0.0 : minimum, maximum)));
            muxc::Canvas::SetLeft(cell, topLeft->x - plot.left);
            muxc::Canvas::SetTop(cell, topLeft->y - plot.top);
            data.Children().Append(cell);
        }
    }
}

void drawSeries(
    const muxc::Canvas& data, const visualization::Chart& chart,
    const visualization::ChartViewport& viewport, const visualization::PlotRect& plot) {
    for (std::size_t seriesIndex = 0; seriesIndex < chart.series.size(); ++seriesIndex) {
        const auto& series = chart.series[seriesIndex];
        if (!series.visible || series.points.empty()) {
            continue;
        }
        const auto color = visualization::seriesColor(seriesIndex);
        const bool histogram = chart.kind == visualization::ChartKind::Histogram1D &&
            series.binEdges.size() == series.points.size() + 1;
        if (histogram && seriesIndex == 0) {
            const auto fill = brushFor(color);
            for (std::size_t index = 0; index < series.points.size(); ++index) {
                const auto& point = series.points[index];
                if (point.y <= 0.0) {
                    continue;
                }
                const auto top = viewport.project({series.binEdges[index], point.y}, plot);
                const auto bottomRight = viewport.project({series.binEdges[index + 1], chart.yAxis.minimum}, plot);
                if (!top || !bottomRight) {
                    continue;
                }
                muxs::Rectangle bar;
                bar.Width(std::max(0.0, bottomRight->x - top->x));
                bar.Height(std::max(0.0, bottomRight->y - top->y));
                bar.Fill(fill);
                bar.Opacity(0.7);
                muxc::Canvas::SetLeft(bar, top->x - plot.left);
                muxc::Canvas::SetTop(bar, top->y - plot.top);
                data.Children().Append(bar);
            }
        } else if (histogram) {
            muxs::Polyline steps;
            steps.Stroke(brushFor(color));
            steps.StrokeThickness(2.0);
            for (std::size_t index = 0; index < series.points.size(); ++index) {
                const auto left = viewport.project({series.binEdges[index], series.points[index].y}, plot);
                const auto right = viewport.project({series.binEdges[index + 1], series.points[index].y}, plot);
                if (!left || !right) {
                    continue;
                }
                steps.Points().Append(wf::Point{
                    static_cast<float>(left->x - plot.left), static_cast<float>(left->y - plot.top)});
                steps.Points().Append(wf::Point{
                    static_cast<float>(right->x - plot.left), static_cast<float>(right->y - plot.top)});
            }
            data.Children().Append(steps);
        } else if (chart.kind == visualization::ChartKind::Line ||
                   chart.kind == visualization::ChartKind::ConfidenceContour) {
            muxs::Polyline line;
            line.Stroke(brushFor(color));
            line.StrokeThickness(2.0);
            for (const auto& point : series.points) {
                if (const auto projected = viewport.project(point, plot)) {
                    line.Points().Append(wf::Point{
                        static_cast<float>(projected->x - plot.left), static_cast<float>(projected->y - plot.top)});
                }
            }
            data.Children().Append(line);
        } else {
            const auto fill = brushFor(color);
            const std::size_t step = std::max<std::size_t>(1, series.points.size() / kMaximumMarkers +
                (series.points.size() % kMaximumMarkers != 0));
            for (std::size_t index = 0; index < series.points.size(); index += step) {
                const auto projected = viewport.project(series.points[index], plot);
                if (!projected) {
                    continue;
                }
                muxs::Ellipse marker;
                marker.Width(5.0);
                marker.Height(5.0);
                marker.Fill(fill);
                muxc::Canvas::SetLeft(marker, projected->x - plot.left - 2.5);
                muxc::Canvas::SetTop(marker, projected->y - plot.top - 2.5);
                data.Children().Append(marker);
            }
        }
    }
}

[[nodiscard]] muxc::StackPanel makeLegend(const visualization::Chart& chart) {
    muxc::StackPanel legend;
    legend.Spacing(2.0);
    legend.Padding(mux::ThicknessHelper::FromUniformLength(6.0));
    if (const auto background = mux::Application::Current().Resources().TryLookup(
            winrt::box_value(L"CardBackgroundFillColorDefaultBrush"))) {
        legend.Background(background.try_as<muxm::Brush>());
    }
    if (chart.grid) {
        const auto& values = chart.grid->values;
        if (values.empty()) {
            return legend;
        }
        const auto [minimum, maximum] = std::ranges::minmax(values);
        const bool counts = chart.kind == visualization::ChartKind::Histogram2D;
        muxc::StackPanel scale;
        scale.Orientation(muxc::Orientation::Horizontal);
        scale.Spacing(4.0);
        scale.Children().Append(makeText(std::format("{:.4g}", counts ? 0.0 : minimum)));
        for (int step = 0; step <= 4; ++step) {
            const double fraction = static_cast<double>(step) / 4.0;
            muxs::Rectangle swatch;
            swatch.Width(14.0);
            swatch.Height(10.0);
            swatch.Fill(brushFor(visualization::scaleColor(fraction, 0.0, 1.0)));
            scale.Children().Append(swatch);
        }
        scale.Children().Append(makeText(std::format("{:.4g}", maximum)));
        legend.Children().Append(makeText(std::format(
            "{} | {}", counts ? "Events per cell" : "Cell value", core::label(chart.grid->provenance))));
        legend.Children().Append(scale);
        return legend;
    }
    for (std::size_t index = 0; index < chart.series.size(); ++index) {
        const auto& series = chart.series[index];
        if (!series.visible) {
            continue;
        }
        muxc::StackPanel row;
        row.Orientation(muxc::Orientation::Horizontal);
        row.Spacing(6.0);
        muxs::Rectangle swatch;
        swatch.Width(12.0);
        swatch.Height(10.0);
        swatch.VerticalAlignment(mux::VerticalAlignment::Center);
        swatch.Fill(brushFor(visualization::seriesColor(index)));
        row.Children().Append(swatch);
        std::string text = std::format("{} ({})", series.label, core::label(series.provenance));
        if (series.underflow > 0 || series.overflow > 0) {
            text += std::format(" | {} below, {} above axis", series.underflow, series.overflow);
        }
        row.Children().Append(makeText(text));
        legend.Children().Append(row);
    }
    return legend;
}

} // namespace

std::optional<RenderedChart> renderChart(
    const muxc::Canvas& canvas, const visualization::Chart& chart,
    const visualization::ChartViewport& viewport) {
    canvas.Children().Clear();
    const double width = canvas.ActualWidth();
    const double height = canvas.ActualHeight();
    if (width < 280.0 || height < 180.0) {
        return std::nullopt;
    }
    RenderedChart rendered;
    rendered.plot = {58.0, 14.0, width - 80.0, height - 58.0};
    const auto& plot = rendered.plot;
    const muxm::Brush gridBrush{muxm::SolidColorBrush{winrt::Windows::UI::Colors::LightGray()}};
    const muxm::Brush axisBrush{muxm::SolidColorBrush{winrt::Windows::UI::Colors::Gray()}};

    for (int tick = 0; tick <= 5; ++tick) {
        const double fraction = static_cast<double>(tick) / 5.0;
        const double x = plot.left + fraction * plot.width;
        const double y = plot.top + fraction * plot.height;
        canvas.Children().Append(makeLine(x, plot.top, x, plot.top + plot.height, gridBrush));
        canvas.Children().Append(makeLine(plot.left, y, plot.left + plot.width, y, gridBrush));
        const auto xValue = viewport.unproject({x, plot.top + plot.height}, plot);
        const auto yValue = viewport.unproject({plot.left, y}, plot);
        if (xValue && yValue) {
            auto xLabel = makeText(std::format("{:.4g}", xValue->x));
            xLabel.Width(54.0);
            xLabel.TextAlignment(mux::TextAlignment::Center);
            muxc::Canvas::SetLeft(xLabel, x - 27.0);
            muxc::Canvas::SetTop(xLabel, plot.top + plot.height + 4.0);
            canvas.Children().Append(xLabel);

            auto yLabel = makeText(std::format("{:.4g}", yValue->y));
            yLabel.Width(48.0);
            yLabel.TextAlignment(mux::TextAlignment::Right);
            muxc::Canvas::SetLeft(yLabel, 2.0);
            muxc::Canvas::SetTop(yLabel, y - 8.0);
            canvas.Children().Append(yLabel);
        }
    }

    muxc::Canvas data;
    data.Width(plot.width);
    data.Height(plot.height);
    muxm::RectangleGeometry clip;
    clip.Rect(wf::Rect{0.0F, 0.0F, static_cast<float>(plot.width), static_cast<float>(plot.height)});
    data.Clip(clip);
    muxc::Canvas::SetLeft(data, plot.left);
    muxc::Canvas::SetTop(data, plot.top);
    if (chart.grid) {
        drawGridCells(data, chart, viewport, plot);
    }
    drawSeries(data, chart, viewport, plot);
    canvas.Children().Append(data);

    canvas.Children().Append(makeLine(
        plot.left, plot.top + plot.height, plot.left + plot.width, plot.top + plot.height, axisBrush, 1.5));
    canvas.Children().Append(makeLine(plot.left, plot.top, plot.left, plot.top + plot.height, axisBrush, 1.5));

    const bool needsLegend = chart.grid.has_value() || chart.series.size() > 1 ||
        std::ranges::any_of(chart.series, [](const visualization::Series& series) {
            return series.underflow > 0 || series.overflow > 0;
        });
    if (needsLegend) {
        auto legend = makeLegend(chart);
        legend.MaxWidth(std::max(120.0, plot.width * 0.6));
        legend.Measure(wf::Size{static_cast<float>(plot.width), static_cast<float>(plot.height)});
        muxc::Canvas::SetLeft(legend, plot.left + plot.width - legend.DesiredSize().Width - 6.0);
        muxc::Canvas::SetTop(legend, plot.top + 6.0);
        canvas.Children().Append(legend);
    }

    rendered.crosshairVertical = makeLine(plot.left, plot.top, plot.left, plot.top + plot.height, axisBrush);
    rendered.crosshairHorizontal = makeLine(plot.left, plot.top, plot.left + plot.width, plot.top, axisBrush);
    rendered.crosshairVertical.Visibility(mux::Visibility::Collapsed);
    rendered.crosshairHorizontal.Visibility(mux::Visibility::Collapsed);
    canvas.Children().Append(rendered.crosshairVertical);
    canvas.Children().Append(rendered.crosshairHorizontal);

    auto xAxisLabel = makeText(axisTitle(chart.xAxis), 12.0);
    xAxisLabel.Width(plot.width);
    xAxisLabel.TextAlignment(mux::TextAlignment::Center);
    muxc::Canvas::SetLeft(xAxisLabel, plot.left);
    muxc::Canvas::SetTop(xAxisLabel, height - 18.0);
    canvas.Children().Append(xAxisLabel);

    auto yAxisLabel = makeText(axisTitle(chart.yAxis), 12.0);
    muxc::Canvas::SetLeft(yAxisLabel, plot.left);
    muxc::Canvas::SetTop(yAxisLabel, -4.0);
    canvas.Children().Append(yAxisLabel);
    return rendered;
}

winrt::hstring updateCrosshair(
    const RenderedChart& rendered, const visualization::Chart& chart,
    const visualization::ChartViewport& viewport, visualization::ScreenPoint pointer) {
    if (!rendered.crosshairVertical || !rendered.crosshairHorizontal) {
        return {};
    }
    const auto& plot = rendered.plot;
    if (pointer.x < plot.left || pointer.x > plot.left + plot.width ||
        pointer.y < plot.top || pointer.y > plot.top + plot.height) {
        rendered.crosshairVertical.Visibility(mux::Visibility::Collapsed);
        rendered.crosshairHorizontal.Visibility(mux::Visibility::Collapsed);
        return {};
    }
    rendered.crosshairVertical.X1(pointer.x);
    rendered.crosshairVertical.X2(pointer.x);
    rendered.crosshairVertical.Y1(plot.top);
    rendered.crosshairVertical.Y2(plot.top + plot.height);
    rendered.crosshairVertical.Visibility(mux::Visibility::Visible);
    rendered.crosshairHorizontal.X1(plot.left);
    rendered.crosshairHorizontal.X2(plot.left + plot.width);
    rendered.crosshairHorizontal.Y1(pointer.y);
    rendered.crosshairHorizontal.Y2(pointer.y);
    rendered.crosshairHorizontal.Visibility(mux::Visibility::Visible);

    if (const auto tooltip = visualization::hitTest(chart, viewport, plot, pointer)) {
        if (tooltip->colorValue) {
            return winrt::to_hstring(std::format(
                "{} | x = {:.6g} {} | y = {:.6g} {} | value = {:.6g} | {}",
                tooltip->seriesLabel, tooltip->x, chart.xAxis.unit, tooltip->y, chart.yAxis.unit,
                *tooltip->colorValue, core::label(tooltip->provenance)));
        }
        return winrt::to_hstring(std::format(
            "{} | x = {:.6g} {} | y = {:.6g} {} | {}",
            tooltip->seriesLabel, tooltip->x, chart.xAxis.unit,
            tooltip->y, chart.yAxis.unit, core::label(tooltip->provenance)));
    }
    if (const auto value = viewport.unproject(pointer, plot)) {
        return winrt::to_hstring(std::format(
            "x = {:.6g} {} | y = {:.6g} {}", value->x, chart.xAxis.unit, value->y, chart.yAxis.unit));
    }
    return {};
}

} // namespace x17::views

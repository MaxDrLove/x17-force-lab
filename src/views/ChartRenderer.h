#pragma once

// Draws an x17::visualization::Chart on a XAML Canvas: grid, tick labels, data (filled and
// step histograms, lines, points, 2D grid cells), legend and axis titles. View-only code;
// all binning and scaling is done by the visualization module.

#include "visualization/Chart.h"

#include <optional>

namespace x17::views {

struct RenderedChart {
    visualization::PlotRect plot{};
    winrt::Microsoft::UI::Xaml::Shapes::Line crosshairVertical{nullptr};
    winrt::Microsoft::UI::Xaml::Shapes::Line crosshairHorizontal{nullptr};
};

/// Clears the canvas and draws the chart. Returns std::nullopt when the canvas is smaller
/// than 280 x 180 DIPs. The crosshair lines are added collapsed.
[[nodiscard]] std::optional<RenderedChart> renderChart(
    const winrt::Microsoft::UI::Xaml::Controls::Canvas& canvas,
    const visualization::Chart& chart,
    const visualization::ChartViewport& viewport);

/// Shows the crosshair at the pointer and returns the text describing the hovered value,
/// or hides it and returns an empty string when the pointer is outside the plot.
[[nodiscard]] winrt::hstring updateCrosshair(
    const RenderedChart& rendered, const visualization::Chart& chart,
    const visualization::ChartViewport& viewport, visualization::ScreenPoint pointer);

} // namespace x17::views

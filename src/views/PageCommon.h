#pragma once

// Helpers shared by the XAML pages. View-only code: formatting of controller output into
// WinUI elements. No scientific computation happens here.

#include "controllers/DashboardController.h"
#include "controllers/NavigationController.h"

#include <string_view>

namespace x17::views {

/// Colour family of a badge. The badge text always carries the meaning; colour is secondary.
enum class BadgeKind {
    Neutral,
    Hypothesis,
    Data,
    Simulation,
    Compatible,
    Uncertainty,
    Exclusion,
};

[[nodiscard]] BadgeKind badgeKindForProvenance(std::string_view provenanceLabel) noexcept;
[[nodiscard]] BadgeKind badgeKindForStatus(std::string_view statusText) noexcept;

/// Fills the page title and subtitle from the controller's page catalogue.
void applyHeader(const controllers::PageDescriptor& page,
                 const winrt::Microsoft::UI::Xaml::Controls::TextBlock& title,
                 const winrt::Microsoft::UI::Xaml::Controls::TextBlock& subtitle);

/// Shows "planned for phase N" on a module whose features are not implemented yet.
void applyPlannedPhase(const controllers::PageDescriptor& page, const winrt::Microsoft::UI::Xaml::Controls::InfoBar& info);

[[nodiscard]] winrt::Microsoft::UI::Xaml::Controls::Border makeBadge(std::string_view text, BadgeKind kind);

/// Card displaying a labelled value with its provenance badge and an optional note.
[[nodiscard]] winrt::Microsoft::UI::Xaml::Controls::Border makeMetricCard(std::string_view label, const controllers::DisplayValue& value);

[[nodiscard]] winrt::Microsoft::UI::Xaml::Style findStyle(std::wstring_view key);

} // namespace x17::views

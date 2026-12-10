#include "pch.h"

#include "PageCommon.h"

#include <format>

namespace mux = winrt::Microsoft::UI::Xaml;
namespace muxc = winrt::Microsoft::UI::Xaml::Controls;

namespace x17::views {

namespace {

std::wstring_view borderStyleKey(BadgeKind kind) noexcept {
    switch (kind) {
    case BadgeKind::Neutral: return L"X17NeutralBadgeBorderStyle";
    case BadgeKind::Hypothesis: return L"X17HypothesisBadgeBorderStyle";
    case BadgeKind::Data: return L"X17DataBadgeBorderStyle";
    case BadgeKind::Simulation: return L"X17SimulationBadgeBorderStyle";
    case BadgeKind::Compatible: return L"X17CompatibleBadgeBorderStyle";
    case BadgeKind::Uncertainty: return L"X17UncertaintyBadgeBorderStyle";
    case BadgeKind::Exclusion: return L"X17ExclusionBadgeBorderStyle";
    }
    return L"X17NeutralBadgeBorderStyle";
}

std::wstring_view textStyleKey(BadgeKind kind) noexcept {
    switch (kind) {
    case BadgeKind::Neutral: return L"X17NeutralBadgeTextStyle";
    case BadgeKind::Hypothesis: return L"X17HypothesisBadgeTextStyle";
    case BadgeKind::Data: return L"X17DataBadgeTextStyle";
    case BadgeKind::Simulation: return L"X17SimulationBadgeTextStyle";
    case BadgeKind::Compatible: return L"X17CompatibleBadgeTextStyle";
    case BadgeKind::Uncertainty: return L"X17UncertaintyBadgeTextStyle";
    case BadgeKind::Exclusion: return L"X17ExclusionBadgeTextStyle";
    }
    return L"X17NeutralBadgeTextStyle";
}

muxc::TextBlock makeText(std::string_view text, std::wstring_view styleKey) {
    muxc::TextBlock block;
    block.Style(findStyle(styleKey));
    block.Text(winrt::to_hstring(text));
    return block;
}

} // namespace

BadgeKind badgeKindForProvenance(std::string_view provenanceLabel) noexcept {
    if (provenanceLabel == "HYPOTHETICAL") {
        return BadgeKind::Hypothesis;
    }
    if (provenanceLabel == "EXPERIMENTAL DATA") {
        return BadgeKind::Data;
    }
    if (provenanceLabel == "SIMULATION") {
        return BadgeKind::Simulation;
    }
    return BadgeKind::Neutral;
}

BadgeKind badgeKindForStatus(std::string_view statusText) noexcept {
    if (statusText == "Compatible") {
        return BadgeKind::Compatible;
    }
    if (statusText == "Disfavored") {
        return BadgeKind::Uncertainty;
    }
    if (statusText == "Excluded") {
        return BadgeKind::Exclusion;
    }
    return BadgeKind::Neutral;
}

mux::Style findStyle(std::wstring_view key) {
    return mux::Application::Current().Resources().Lookup(winrt::box_value(winrt::hstring{key})).as<mux::Style>();
}

void applyHeader(const controllers::PageDescriptor& page, const muxc::TextBlock& title, const muxc::TextBlock& subtitle) {
    title.Text(winrt::to_hstring(page.title));
    subtitle.Text(winrt::to_hstring(page.subtitle));
}

void applyPlannedPhase(const controllers::PageDescriptor& page, const muxc::InfoBar& info) {
    info.Title(winrt::to_hstring(std::format("Planned for Phase {}", page.plannedPhase)));
    info.Message(L"This module is a navigable placeholder. It performs no calculation and displays no result yet.");
    info.Severity(muxc::InfoBarSeverity::Informational);
    info.IsClosable(false);
    info.IsOpen(true);
}

muxc::Border makeBadge(std::string_view text, BadgeKind kind) {
    muxc::Border badge;
    badge.Style(findStyle(borderStyleKey(kind)));
    badge.Child(makeText(text, textStyleKey(kind)));
    mux::Automation::AutomationProperties::SetName(badge, winrt::to_hstring(text));
    return badge;
}

muxc::Border makeMetricCard(std::string_view label, const controllers::DisplayValue& value) {
    muxc::StackPanel content;
    content.Spacing(4);
    content.Children().Append(makeText(label, L"X17MetricLabelStyle"));
    content.Children().Append(makeText(value.text, L"X17MetricValueStyle"));
    if (!value.provenance.empty()) {
        content.Children().Append(makeBadge(value.provenance, badgeKindForProvenance(value.provenance)));
    }
    if (!value.note.empty()) {
        content.Children().Append(makeText(value.note, L"X17MetricNoteStyle"));
    }

    muxc::Border card;
    card.Style(findStyle(L"X17CardStyle"));
    card.Margin({0, 0, 12, 12});
    card.Child(content);

    std::string accessibleName = std::format("{}: {}", label, value.text);
    if (!value.provenance.empty()) {
        accessibleName += std::format(" ({})", value.provenance);
    }
    mux::Automation::AutomationProperties::SetName(card, winrt::to_hstring(accessibleName));
    return card;
}

} // namespace x17::views

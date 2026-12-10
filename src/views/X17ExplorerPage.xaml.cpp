#include "pch.h"

#include "X17ExplorerPage.xaml.h"
#if __has_include("X17ExplorerPage.g.cpp")
#include "X17ExplorerPage.g.cpp"
#endif

#include "PageCommon.h"
#include "core/Provenance.h"

#include <array>
#include <cmath>
#include <format>
#include <limits>
#include <string>

namespace muxc = winrt::Microsoft::UI::Xaml::Controls;
namespace wgn = winrt::Windows::Globalization::NumberFormatting;

using x17::controllers::X17ParameterInput;
using x17::core::ValidationSeverity;
using x17::diagnostics::ConsistencyStatus;
using x17::models::SpinParity;

namespace winrt::X17ForceLab::implementation {

void X17ExplorerPage::OnNavigatedTo(const Microsoft::UI::Xaml::Navigation::NavigationEventArgs& args) {
    if (const auto* services = x17::views::shellServicesFrom(args.Parameter())) {
        Attach(*services);
    }
}

namespace {

constexpr std::array kSpinParityOrder{SpinParity::Vector, SpinParity::AxialVector, SpinParity::Scalar, SpinParity::Pseudoscalar};

std::string_view fieldDisplayName(std::string_view field) noexcept {
    if (field == "mass") return "Mass";
    if (field == "width") return "Width";
    if (field == "electronCoupling") return "Electron coupling";
    if (field == "protonCoupling") return "Proton coupling";
    if (field == "neutronCoupling") return "Neutron coupling";
    if (field == "branchingRatio") return "Branching ratio";
    return field;
}

std::string describeMessages(const std::vector<x17::core::ValidationMessage>& messages) {
    std::string text;
    for (const auto& m : messages) {
        if (!text.empty()) {
            text += '\n';
        }
        text += std::format("{} \u2014 {}: {}", x17::core::displayName(m.severity), fieldDisplayName(m.field), m.explanation);
    }
    return text;
}

muxc::InfoBarSeverity toInfoBarSeverity(ValidationSeverity severity) noexcept {
    switch (severity) {
    case ValidationSeverity::Valid: return muxc::InfoBarSeverity::Success;
    case ValidationSeverity::Warning: return muxc::InfoBarSeverity::Warning;
    case ValidationSeverity::Invalid: return muxc::InfoBarSeverity::Error;
    }
    return muxc::InfoBarSeverity::Informational;
}

// Empty NumberBox => NaN => "not configured".
std::optional<double> optionalValue(const muxc::NumberBox& box) {
    const double v = box.Value();
    return std::isnan(v) ? std::nullopt : std::optional<double>{v};
}

void setOptionalValue(const muxc::NumberBox& box, const std::optional<double>& value) {
    box.Value(value ? *value : std::numeric_limits<double>::quiet_NaN());
}

x17::views::BadgeKind badgeKind(ConsistencyStatus status) noexcept {
    switch (status) {
    case ConsistencyStatus::Valid: return x17::views::BadgeKind::Compatible;
    case ConsistencyStatus::Warning: return x17::views::BadgeKind::Uncertainty;
    case ConsistencyStatus::Invalid: return x17::views::BadgeKind::Exclusion;
    case ConsistencyStatus::NotEvaluated: return x17::views::BadgeKind::Neutral;
    }
    return x17::views::BadgeKind::Neutral;
}

} // namespace

void X17ExplorerPage::Attach(const x17::views::ShellServices& services) {
    m_services = services;
    x17::views::applyHeader(m_services.controller->navigation().descriptor(x17::controllers::PageId::X17Explorer), PageTitle(), PageSubtitle());
    RangeBadgeHost().Content(x17::views::makeBadge(x17::core::label(x17::core::Provenance::Computed), x17::views::BadgeKind::Neutral));

    m_loading = true;
    SpinParityBox().Items().Clear();
    for (const auto sp : kSpinParityOrder) {
        SpinParityBox().Items().Append(box_value(to_hstring(std::format("{} (J^P = {})", x17::models::displayName(sp), x17::models::jpNotation(sp)))));
    }
    ConfigureNumberBoxes();
    m_loading = false;

    LoadFromController();
}

void X17ExplorerPage::ConfigureNumberBoxes() {
    // Locale-independent formatting ("16.9"), consistent with the rest of the scientific output.
    // Significant-digit rounding keeps small couplings intact (the default rounder would round 1e-4 to 0).
    for (const auto& box : {MassBox(), WidthBox(), BranchingBox(), ElectronBox(), ProtonBox(), NeutronBox()}) {
        wgn::DecimalFormatter formatter(std::vector<hstring>{L"en-US"}, L"US");
        formatter.IntegerDigits(1);
        formatter.FractionDigits(0);
        formatter.IsGrouped(false);
        wgn::SignificantDigitsNumberRounder rounder;
        rounder.SignificantDigits(10);
        formatter.NumberRounder(rounder);
        box.NumberFormatter(formatter);
    }
}

void X17ExplorerPage::LoadFromController() {
    const auto input = m_services.controller->x17Parameters().current();
    m_loading = true;
    const auto it = std::ranges::find(kSpinParityOrder, input.spinParity);
    SpinParityBox().SelectedIndex(static_cast<int32_t>(it - kSpinParityOrder.begin()));
    MassBox().Value(input.massMeV);
    setOptionalValue(WidthBox(), input.widthMeV);
    setOptionalValue(BranchingBox(), input.branchingRatioToElectrons);
    setOptionalValue(ElectronBox(), input.electronCoupling);
    setOptionalValue(ProtonBox(), input.protonCoupling);
    setOptionalValue(NeutronBox(), input.neutronCoupling);
    m_loading = false;
    Refresh();
    RefreshConsistency();
}

X17ParameterInput X17ExplorerPage::ReadInput() {
    X17ParameterInput input;
    const auto index = SpinParityBox().SelectedIndex();
    if (index >= 0 && index < static_cast<int32_t>(kSpinParityOrder.size())) {
        input.spinParity = kSpinParityOrder[static_cast<std::size_t>(index)];
    }
    input.massMeV = MassBox().Value();  // NaN when empty: rejected by validation
    input.widthMeV = optionalValue(WidthBox());
    input.branchingRatioToElectrons = optionalValue(BranchingBox());
    input.electronCoupling = optionalValue(ElectronBox());
    input.protonCoupling = optionalValue(ProtonBox());
    input.neutronCoupling = optionalValue(NeutronBox());
    return input;
}

void X17ExplorerPage::Refresh() {
    if (m_loading || m_services.controller == nullptr) {
        return;
    }
    auto& parameters = m_services.controller->x17Parameters();
    const auto input = ReadInput();
    const auto messages = parameters.validate(input);
    const auto severity = x17::core::overallSeverity(messages);

    const auto preview = parameters.rangePreview(input.massMeV);
    RangeText().Text(to_hstring(preview.text));
    RangeBadgeHost().Visibility(preview.computed ? Microsoft::UI::Xaml::Visibility::Visible : Microsoft::UI::Xaml::Visibility::Collapsed);

    if (messages.empty()) {
        ValidationInfoBar().IsOpen(false);
    } else {
        ValidationInfoBar().Severity(toInfoBarSeverity(severity));
        ValidationInfoBar().Title(severity == ValidationSeverity::Invalid ? L"Invalid parameters" : L"Physics warnings");
        ValidationInfoBar().Message(to_hstring(describeMessages(messages)));
        ValidationInfoBar().IsOpen(true);
    }

    const bool changed = !(input == parameters.current());
    ApplyButton().IsEnabled(changed && severity != ValidationSeverity::Invalid);
}

void X17ExplorerPage::SpinParityBox_SelectionChanged(const IInspectable&, const muxc::SelectionChangedEventArgs&) {
    ApplyInfoBar().IsOpen(false);
    Refresh();
}

void X17ExplorerPage::ParameterBox_ValueChanged(const muxc::NumberBox&, const muxc::NumberBoxValueChangedEventArgs&) {
    ApplyInfoBar().IsOpen(false);
    Refresh();
}

void X17ExplorerPage::ApplyButton_Click(const IInspectable&, const Microsoft::UI::Xaml::RoutedEventArgs&) {
    const auto result = m_services.controller->x17Parameters().apply(ReadInput());
    if (result.applied) {
        ApplyInfoBar().Severity(muxc::InfoBarSeverity::Success);
        ApplyInfoBar().Title(L"Parameters applied");
        ApplyInfoBar().Message(result.resultsInvalidated
            ? L"Stored as HYPOTHETICAL values. Previous fit and hypothesis results were invalidated."
            : L"Stored as HYPOTHETICAL values.");
    } else {
        ApplyInfoBar().Severity(muxc::InfoBarSeverity::Error);
        ApplyInfoBar().Title(L"Parameters not applied");
        ApplyInfoBar().Message(to_hstring(describeMessages(result.messages)));
    }
    ApplyInfoBar().IsOpen(true);
    Refresh();
    RefreshConsistency();
}

void X17ExplorerPage::RecheckButton_Click(const IInspectable&, const Microsoft::UI::Xaml::RoutedEventArgs&) {
    RefreshConsistency();
}

void X17ExplorerPage::RefreshConsistency() {
    if (m_services.controller == nullptr) {
        return;
    }
    const auto report = m_services.controller->validation().consistencyReport();
    ConsistencySummaryText().Text(to_hstring(std::format(
        "Overall: {} \u2014 {} valid, {} warning, {} invalid, {} not evaluated",
        x17::diagnostics::label(report.overall()), report.count(ConsistencyStatus::Valid),
        report.count(ConsistencyStatus::Warning), report.count(ConsistencyStatus::Invalid),
        report.count(ConsistencyStatus::NotEvaluated))));

    auto rows = ConsistencyList().Children();
    rows.Clear();
    for (const auto& check : report.checks) {
        muxc::Grid row;
        row.ColumnSpacing(12);
        muxc::ColumnDefinition badgeColumn;
        badgeColumn.Width(Microsoft::UI::Xaml::GridLengthHelper::FromPixels(120));
        row.ColumnDefinitions().Append(badgeColumn);
        row.ColumnDefinitions().Append(muxc::ColumnDefinition{});

        auto badge = x17::views::makeBadge(x17::diagnostics::label(check.status), badgeKind(check.status));
        badge.VerticalAlignment(Microsoft::UI::Xaml::VerticalAlignment::Top);
        badge.HorizontalAlignment(Microsoft::UI::Xaml::HorizontalAlignment::Left);
        row.Children().Append(badge);

        muxc::StackPanel text;
        text.Spacing(2);
        muxc::TextBlock name;
        name.Style(x17::views::findStyle(L"BodyStrongTextBlockStyle"));
        name.Text(to_hstring(check.name));
        muxc::TextBlock explanation;
        explanation.Style(x17::views::findStyle(L"X17MetricNoteStyle"));
        explanation.TextWrapping(Microsoft::UI::Xaml::TextWrapping::Wrap);
        explanation.Text(to_hstring(check.explanation));
        text.Children().Append(name);
        text.Children().Append(explanation);
        muxc::Grid::SetColumn(text, 1);
        row.Children().Append(text);
        rows.Append(row);
    }
}

void X17ExplorerPage::ResetButton_Click(const IInspectable&, const Microsoft::UI::Xaml::RoutedEventArgs&) {
    const auto result = m_services.controller->x17Parameters().resetToDefaults();
    LoadFromController();
    ApplyInfoBar().Severity(muxc::InfoBarSeverity::Informational);
    ApplyInfoBar().Title(L"Defaults restored");
    ApplyInfoBar().Message(result.resultsInvalidated
        ? L"Vector hypothesis, 16.9 MeV/c\u00B2 (HYPOTHETICAL). Previous fit and hypothesis results were invalidated."
        : L"Vector hypothesis, 16.9 MeV/c\u00B2 (HYPOTHETICAL).");
    ApplyInfoBar().IsOpen(true);
}

} // namespace winrt::X17ForceLab::implementation

#include "pch.h"

#include "AboutPage.xaml.h"
#if __has_include("AboutPage.g.cpp")
#include "AboutPage.g.cpp"
#endif

#include "PageCommon.h"
#include "core/Provenance.h"

#include <WindowsAppSDK-VersionInfo.h>

#include <array>
#include <format>

namespace muxc = winrt::Microsoft::UI::Xaml::Controls;

using x17::core::Provenance;

namespace winrt::X17ForceLab::implementation {

void AboutPage::OnNavigatedTo(const Microsoft::UI::Xaml::Navigation::NavigationEventArgs& args) {
    if (const auto* services = x17::views::shellServicesFrom(args.Parameter())) {
        Attach(*services);
    }
}

namespace {

struct ProvenanceExplanation {
    Provenance provenance;
    std::string_view meaning;
};

constexpr std::array kProvenanceExplanations{
    ProvenanceExplanation{Provenance::ExperimentalData, "Measured data with a documented source."},
    ProvenanceExplanation{Provenance::PublishedParameter, "Value quoted from a publication or reference table."},
    ProvenanceExplanation{Provenance::HypotheticalParameter, "Assumption chosen by the user or by a default; not a measurement."},
    ProvenanceExplanation{Provenance::SimulatedData, "Produced by a simulation run of this software."},
    ProvenanceExplanation{Provenance::StatisticalResult, "Output of a statistical procedure."},
    ProvenanceExplanation{Provenance::TheoreticalInterpretation, "Model-dependent interpretation or theory curve."},
    ProvenanceExplanation{Provenance::PhysicalConstant, "CODATA value or exact SI constant."},
    ProvenanceExplanation{Provenance::Computed, "Deterministic calculation; inherits the status of its inputs."},
};

hstring RuntimeVersionText() {
    try {
        return Microsoft::Windows::ApplicationModel::WindowsAppRuntime::RuntimeInfo::AsString();
    } catch (const hresult_error& e) {
        return L"Unavailable (" + e.message() + L")";
    }
}

} // namespace

void AboutPage::Attach(const x17::views::ShellServices& services) {
    x17::views::applyHeader(services.controller->navigation().descriptor(x17::controllers::PageId::About), PageTitle(), PageSubtitle());

    const auto& build = services.controller->buildInfo();
    VersionText().Text(to_hstring(build.softwareVersion));
    ConfigurationText().Text(to_hstring(build.configuration));
    ArchitectureText().Text(to_hstring(build.architecture));
    CompilerText().Text(to_hstring(build.compiler));
    CppStandardText().Text(to_hstring(build.cppStandard));
    WinAppSdkText().Text(to_hstring(std::format("{}.{}.{} ({})", WINDOWSAPPSDK_RELEASE_MAJOR, WINDOWSAPPSDK_RELEASE_MINOR,
                                                WINDOWSAPPSDK_RELEASE_PATCH, WINDOWSAPPSDK_RELEASE_CHANNEL)));
    RuntimeText().Text(RuntimeVersionText());

    auto list = ProvenanceList().Children();
    list.Clear();
    for (const auto& entry : kProvenanceExplanations) {
        const auto label = x17::core::label(entry.provenance);
        muxc::StackPanel row;
        row.Orientation(muxc::Orientation::Horizontal);
        row.Spacing(12);
        auto badge = x17::views::makeBadge(label, x17::views::badgeKindForProvenance(label));
        badge.MinWidth(170);
        row.Children().Append(badge);
        muxc::TextBlock meaning;
        meaning.Text(to_hstring(entry.meaning));
        meaning.TextWrapping(Microsoft::UI::Xaml::TextWrapping::Wrap);
        meaning.VerticalAlignment(Microsoft::UI::Xaml::VerticalAlignment::Center);
        row.Children().Append(meaning);
        list.Append(row);
    }
}

} // namespace winrt::X17ForceLab::implementation

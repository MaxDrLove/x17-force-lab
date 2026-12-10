#include "pch.h"

#include "NuclearAtlasPage.xaml.h"
#if __has_include("NuclearAtlasPage.g.cpp")
#include "NuclearAtlasPage.g.cpp"
#endif

#include "PageCommon.h"

#include <format>
#include <string>
#include <shobjidl_core.h>
#include <winrt/Windows.Storage.h>
#include <winrt/Windows.Storage.Pickers.h>

namespace winrt::X17ForceLab::implementation {

void NuclearAtlasPage::OnNavigatedTo(const Microsoft::UI::Xaml::Navigation::NavigationEventArgs& args) {
    if (const auto* services = x17::views::shellServicesFrom(args.Parameter())) {
        Attach(*services);
    }
}

void NuclearAtlasPage::Attach(const x17::views::ShellServices& services) {
    m_services = services;
    const auto& page = m_services.controller->navigation().descriptor(x17::controllers::PageId::NuclearAtlas);
    x17::views::applyHeader(page, PageTitle(), PageSubtitle());
    if (const auto& dataset = m_services.controller->nuclearAtlas().dataset()) {
        DatasetStatusInfoBar().IsOpen(false);
        DisplayDataset(*dataset);
    }
}

void NuclearAtlasPage::LoadDatasetButton_Click(
    const IInspectable&, const Microsoft::UI::Xaml::RoutedEventArgs&) {
    LoadPath();
}

void NuclearAtlasPage::LoadPath() {
    const auto path = std::filesystem::path{DatasetPathBox().Text().c_str()};
    const auto loaded = m_services.controller->nuclearAtlas().loadFile(path);
    if (!loaded) {
        DatasetErrorInfoBar().Message(to_hstring(x17::data::describe(loaded.error())));
        DatasetErrorInfoBar().IsOpen(true);
        DatasetSummaryText().Text(L"No dataset loaded.");
        DatasetProvenanceText().Text(L"");
        TransitionsPanel().Children().Clear();
        return;
    }
    DatasetErrorInfoBar().IsOpen(false);
    DatasetStatusInfoBar().IsOpen(false);
    DisplayDataset(*m_services.controller->nuclearAtlas().dataset());
}

winrt::fire_and_forget NuclearAtlasPage::BrowseDatasetButton_Click(
    const IInspectable&, const Microsoft::UI::Xaml::RoutedEventArgs&) {
    const auto weak = get_weak();
    try {
        if (!m_services.nativeWindowHandle) {
            DatasetErrorInfoBar().Message(L"The application window handle is not available.");
            DatasetErrorInfoBar().IsOpen(true);
            co_return;
        }
        winrt::Windows::Storage::Pickers::FileOpenPicker picker;
        picker.FileTypeFilter().Append(L".json");
        picker.as<::IInitializeWithWindow>()->Initialize(reinterpret_cast<HWND>(m_services.nativeWindowHandle));
        const auto file = co_await picker.PickSingleFileAsync();
        if (file) {
            if (const auto self = weak.get()) {
                self->DatasetPathBox().Text(file.Path());
                self->LoadPath();
            }
        }
    } catch (const winrt::hresult_error& error) {
        if (const auto self = weak.get()) {
            self->DatasetErrorInfoBar().Message(error.message());
            self->DatasetErrorInfoBar().IsOpen(true);
        }
    }
}

void NuclearAtlasPage::DisplayDataset(const x17::data::NuclearDataset& dataset) {
    DatasetSummaryText().Text(to_hstring(std::format(
        "{} | dataset version {} | {} transitions",
        dataset.name, dataset.version, dataset.transitions.size())));
    DatasetProvenanceText().Text(to_hstring(std::format(
        "{} | Source: {}", x17::core::label(dataset.provenance), dataset.source)));
    auto children = TransitionsPanel().Children();
    children.Clear();
    for (const auto& transition : dataset.transitions) {
        const auto energy = transition.excitationEnergy
            ? std::format("{:.8g} MeV", transition.excitationEnergy->value())
            : std::string{"Not provided"};
        const auto uncertainty = transition.excitationEnergyUncertainty
            ? std::format(" (uncertainty {:.6g} MeV)", transition.excitationEnergyUncertainty->value())
            : std::string{};
        const auto initialSpin = transition.initialSpinParity.value_or("Not provided");
        const auto finalSpin = transition.finalSpinParity.value_or("Not provided");
        const auto transitionType = transition.transitionType.value_or("Not provided");
        Microsoft::UI::Xaml::Controls::TextBlock row;
        row.Text(to_hstring(std::format(
            "{} | Z={} N={} | Excitation energy: {}{} | J_i={} -> J_f={} | Type: {}",
            transition.isotope, transition.protonNumber, transition.neutronNumber,
            energy, uncertainty, initialSpin, finalSpin, transitionType)));
        row.TextWrapping(Microsoft::UI::Xaml::TextWrapping::Wrap);
        children.Append(row);
    }
}

} // namespace winrt::X17ForceLab::implementation

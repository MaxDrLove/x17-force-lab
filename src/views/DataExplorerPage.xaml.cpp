#include "pch.h"

#include "DataExplorerPage.xaml.h"
#if __has_include("DataExplorerPage.g.cpp")
#include "DataExplorerPage.g.cpp"
#endif

#include "PageCommon.h"
#include "data/EvidenceCatalogue.h"
#include <format>
#include <shobjidl_core.h>
#include <winrt/Windows.Storage.h>
#include <winrt/Windows.Storage.Pickers.h>

namespace mux = winrt::Microsoft::UI::Xaml;

namespace winrt::X17ForceLab::implementation {

void DataExplorerPage::OnNavigatedTo(const Microsoft::UI::Xaml::Navigation::NavigationEventArgs& args) {
    if (const auto* services = x17::views::shellServicesFrom(args.Parameter())) {
        Attach(*services);
    }
}

void DataExplorerPage::Attach(const x17::views::ShellServices& services) {
    m_services = services;
    const auto& page = services.controller->navigation().descriptor(x17::controllers::PageId::DataExplorer);
    x17::views::applyHeader(page, PageTitle(), PageSubtitle());
    Refresh();
}

void DataExplorerPage::Refresh() {
    if (!m_services.controller) return;
    const auto& nuclear = m_services.controller->nuclearAtlas().dataset();
    const auto simulation = m_services.controller->simulation().snapshot();
    auto page = x17::controllers::DataExplorerController::page(
        static_cast<x17::controllers::DataView>(DataViewBox().SelectedIndex()), m_offset,
        nuclear ? &*nuclear : nullptr, simulation.result.get());
    DataErrorInfoBar().IsOpen(!page);
    m_page.reset();
    DataRowsBox().Text(L"");
    ExportDataButton().IsEnabled(false);
    PreviousPageButton().IsEnabled(false);
    NextPageButton().IsEnabled(false);
    if (!page) {
        DataSummaryText().Text(L"No data page produced.");
        DataSourceText().Text(L"");
        DataErrorInfoBar().Message(to_hstring(x17::controllers::describe(page.error())));
        return;
    }
    m_page = std::move(*page);
    DataSummaryText().Text(to_hstring(std::format("{} | {} records total; showing {} at offset {}",
        m_page->title, m_page->totalRows, m_page->rows.size(), m_page->offset)));
    DataSourceText().Text(to_hstring(std::format("{} | Version {} | {}",
        x17::core::label(m_page->provenance), m_page->version, m_page->source)));
    DataRowsBox().Text(to_hstring(x17::controllers::DataExplorerController::text(*m_page)));
    ExportDataButton().IsEnabled(!m_page->rows.empty());
    PreviousPageButton().IsEnabled(m_offset > 0);
    NextPageButton().IsEnabled(m_offset + m_page->rows.size() < m_page->totalRows);
}

void DataExplorerPage::DataViewBox_SelectionChanged(const IInspectable&, const mux::Controls::SelectionChangedEventArgs&) {
    m_offset = 0;
    Refresh();
}
void DataExplorerPage::RefreshButton_Click(const IInspectable&, const mux::RoutedEventArgs&) {
    m_offset = 0;
    Refresh();
}
void DataExplorerPage::PreviousPageButton_Click(const IInspectable&, const mux::RoutedEventArgs&) {
    m_offset = m_offset >= x17::controllers::DataExplorerController::PageSize
        ? m_offset - x17::controllers::DataExplorerController::PageSize : 0;
    Refresh();
}
void DataExplorerPage::NextPageButton_Click(const IInspectable&, const mux::RoutedEventArgs&) {
    if (m_page && m_offset + m_page->rows.size() < m_page->totalRows) {
        m_offset += x17::controllers::DataExplorerController::PageSize;
        Refresh();
    }
}
void DataExplorerPage::ImportButton_Click(const IInspectable&, const mux::RoutedEventArgs&) {
    if (m_services.navigateTo) m_services.navigateTo("nuclear-atlas");
}
void DataExplorerPage::ResearchButton_Click(const IInspectable&, const mux::RoutedEventArgs&) {
    if (m_services.navigateTo) m_services.navigateTo("statistical-analysis");
}
void DataExplorerPage::SimulationButton_Click(const IInspectable&, const mux::RoutedEventArgs&) {
    if (m_services.navigateTo) m_services.navigateTo("event-simulator");
}
winrt::fire_and_forget DataExplorerPage::ExportDataButton_Click(const IInspectable&, const mux::RoutedEventArgs&) {
    ExportAsync(false);
    co_return;
}

void DataExplorerPage::ExportCatalogueButton_Click(const IInspectable&, const mux::RoutedEventArgs&) {
    ExportAsync(true);
}

winrt::fire_and_forget DataExplorerPage::ExportAsync(bool fullCatalogue) {
    const auto weak = get_weak();
    try {
        if (!fullCatalogue && (!m_page || m_page->rows.empty())) co_return;
        if (!m_services.nativeWindowHandle) {
            DataErrorInfoBar().Message(L"The application window handle is not available.");
            DataErrorInfoBar().IsOpen(true);
            co_return;
        }
        const auto text = to_hstring(fullCatalogue ? x17::data::evidenceCatalogueJson()
            : x17::controllers::DataExplorerController::json(*m_page));
        winrt::Windows::Storage::Pickers::FileSavePicker picker;
        picker.FileTypeChoices().Insert(L"Data page JSON", winrt::single_threaded_vector<hstring>({L".json"}));
        picker.SuggestedFileName(fullCatalogue ? L"x17-bundled-evidence.json" : L"x17-data-page.json");
        picker.as<::IInitializeWithWindow>()->Initialize(reinterpret_cast<HWND>(m_services.nativeWindowHandle));
        const auto file = co_await picker.PickSaveFileAsync();
        if (!file) co_return;
        co_await winrt::Windows::Storage::FileIO::WriteTextAsync(file, text);
        if (const auto self = weak.get()) {
            self->m_services.controller->logger().info("data",
                std::string{fullCatalogue ? "Full bundled evidence exported: " : "Displayed data page exported: "} + to_string(file.Name()));
        }
    } catch (const winrt::hresult_error& error) {
        if (const auto self = weak.get()) {
            self->DataErrorInfoBar().Message(error.message());
            self->DataErrorInfoBar().IsOpen(true);
            self->m_services.controller->logger().error("data", "Data export failed: " + to_string(error.message()));
        }
    }
}

} // namespace winrt::X17ForceLab::implementation

#pragma once

#include "DataExplorerPage.g.h"
#include "PageHost.h"
#include "controllers/DataExplorerController.h"
#include <optional>

namespace winrt::X17ForceLab::implementation {

/// Bounded, provenance-preserving inspection of published, imported and simulated records.
struct DataExplorerPage : DataExplorerPageT<DataExplorerPage> {
    DataExplorerPage() = default;

    void OnNavigatedTo(const Microsoft::UI::Xaml::Navigation::NavigationEventArgs& args);
    void Attach(const x17::views::ShellServices& services);
    void DataViewBox_SelectionChanged(const IInspectable&, const Microsoft::UI::Xaml::Controls::SelectionChangedEventArgs&);
    void RefreshButton_Click(const IInspectable&, const Microsoft::UI::Xaml::RoutedEventArgs&);
    void PreviousPageButton_Click(const IInspectable&, const Microsoft::UI::Xaml::RoutedEventArgs&);
    void NextPageButton_Click(const IInspectable&, const Microsoft::UI::Xaml::RoutedEventArgs&);
    void ImportButton_Click(const IInspectable&, const Microsoft::UI::Xaml::RoutedEventArgs&);
    void ResearchButton_Click(const IInspectable&, const Microsoft::UI::Xaml::RoutedEventArgs&);
    void SimulationButton_Click(const IInspectable&, const Microsoft::UI::Xaml::RoutedEventArgs&);
    winrt::fire_and_forget ExportDataButton_Click(const IInspectable&, const Microsoft::UI::Xaml::RoutedEventArgs&);
    void ExportCatalogueButton_Click(const IInspectable&, const Microsoft::UI::Xaml::RoutedEventArgs&);
private:
    winrt::fire_and_forget ExportAsync(bool fullCatalogue);
    void Refresh();
    x17::views::ShellServices m_services{};
    std::size_t m_offset{};
    std::optional<x17::controllers::DataPage> m_page;
};

} // namespace winrt::X17ForceLab::implementation

namespace winrt::X17ForceLab::factory_implementation {

struct DataExplorerPage : DataExplorerPageT<DataExplorerPage, implementation::DataExplorerPage> {};

} // namespace winrt::X17ForceLab::factory_implementation

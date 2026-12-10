#pragma once

#include "NuclearAtlasPage.g.h"
#include "PageHost.h"

namespace winrt::X17ForceLab::implementation {

struct NuclearAtlasPage : NuclearAtlasPageT<NuclearAtlasPage> {
    NuclearAtlasPage() = default;

    void OnNavigatedTo(const Microsoft::UI::Xaml::Navigation::NavigationEventArgs& args);
    void Attach(const x17::views::ShellServices& services);
    void LoadDatasetButton_Click(const IInspectable&, const Microsoft::UI::Xaml::RoutedEventArgs&);
    winrt::fire_and_forget BrowseDatasetButton_Click(const IInspectable&, const Microsoft::UI::Xaml::RoutedEventArgs&);

private:
    void LoadPath();
    void DisplayDataset(const x17::data::NuclearDataset& dataset);
    x17::views::ShellServices m_services{};
};

} // namespace winrt::X17ForceLab::implementation

namespace winrt::X17ForceLab::factory_implementation {

struct NuclearAtlasPage : NuclearAtlasPageT<NuclearAtlasPage, implementation::NuclearAtlasPage> {};

} // namespace winrt::X17ForceLab::factory_implementation

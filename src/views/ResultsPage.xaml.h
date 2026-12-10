#pragma once

#include "ResultsPage.g.h"
#include "PageHost.h"

#include <string_view>

namespace winrt::X17ForceLab::implementation {

struct ResultsPage : ResultsPageT<ResultsPage> {
    ResultsPage() = default;

    void OnNavigatedTo(const Microsoft::UI::Xaml::Navigation::NavigationEventArgs& args);
    void Attach(const x17::views::ShellServices& services);
    void RefreshReportButton_Click(const IInspectable&, const Microsoft::UI::Xaml::RoutedEventArgs&);
    void CopySummaryButton_Click(const IInspectable&, const Microsoft::UI::Xaml::RoutedEventArgs&);
    void ExportFigureButton_Click(const IInspectable&, const Microsoft::UI::Xaml::RoutedEventArgs&);
    winrt::fire_and_forget SaveProjectButton_Click(
        const IInspectable&, const Microsoft::UI::Xaml::RoutedEventArgs&);
    winrt::fire_and_forget LoadProjectButton_Click(
        const IInspectable&, const Microsoft::UI::Xaml::RoutedEventArgs&);
    winrt::fire_and_forget ExportManifestButton_Click(
        const IInspectable&, const Microsoft::UI::Xaml::RoutedEventArgs&);
    winrt::fire_and_forget ExportJsonButton_Click(
        const IInspectable&, const Microsoft::UI::Xaml::RoutedEventArgs&);
    winrt::fire_and_forget ExportCsvButton_Click(
        const IInspectable&, const Microsoft::UI::Xaml::RoutedEventArgs&);

private:
    winrt::fire_and_forget PickAndWriteAsync(
        std::string suggestedName, std::string extension, std::string content, std::string successMessage);
    void RefreshReport();
    void ShowError(std::wstring_view title, const winrt::hstring& message);
    x17::views::ShellServices m_services{};
};

} // namespace winrt::X17ForceLab::implementation

namespace winrt::X17ForceLab::factory_implementation {

struct ResultsPage : ResultsPageT<ResultsPage, implementation::ResultsPage> {};

} // namespace winrt::X17ForceLab::factory_implementation

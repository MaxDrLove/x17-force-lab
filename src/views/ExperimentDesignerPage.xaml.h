#pragma once

#include "ExperimentDesignerPage.g.h"
#include "PageHost.h"

namespace winrt::X17ForceLab::implementation {

struct ExperimentDesignerPage : ExperimentDesignerPageT<ExperimentDesignerPage> {
    ExperimentDesignerPage() = default;

    void OnNavigatedTo(const Microsoft::UI::Xaml::Navigation::NavigationEventArgs& args);
    void Attach(const x17::views::ShellServices& services);
    void AddCandidateButton_Click(const IInspectable&, const Microsoft::UI::Xaml::RoutedEventArgs&);
    void RemoveCandidateButton_Click(const IInspectable&, const Microsoft::UI::Xaml::RoutedEventArgs&);
    void ClearCandidatesButton_Click(const IInspectable&, const Microsoft::UI::Xaml::RoutedEventArgs&);
    void RankCandidatesButton_Click(const IInspectable&, const Microsoft::UI::Xaml::RoutedEventArgs&);
    void StudyDiscoveryButton_Click(const IInspectable&, const Microsoft::UI::Xaml::RoutedEventArgs&);

private:
    void ShowError(x17::optimization::ExperimentDesignerError error);
    void ShowDiscoveryError(x17::optimization::ExperimentDesignerError error);
    [[nodiscard]] std::expected<x17::optimization::ExperimentDesignConstraints,
        x17::optimization::ExperimentDesignerError> ReadConstraints();
    void RefreshCandidateList();
    x17::views::ShellServices m_services{};
};

} // namespace winrt::X17ForceLab::implementation

namespace winrt::X17ForceLab::factory_implementation {

struct ExperimentDesignerPage : ExperimentDesignerPageT<ExperimentDesignerPage, implementation::ExperimentDesignerPage> {};

} // namespace winrt::X17ForceLab::factory_implementation

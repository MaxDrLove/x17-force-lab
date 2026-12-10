#pragma once

#include "MainWindow.g.h"
#include "PageHost.h"

#include <vector>

namespace winrt::X17ForceLab::implementation {

/// Application shell: Mica backdrop, custom TitleBar (back, pane toggle, page search) and
/// NavigationView hosting a Frame. Contains no scientific logic: it routes pages and passes
/// them the controller layer through a ShellContext navigation parameter.
struct MainWindow : MainWindowT<MainWindow> {
    MainWindow() = default;

    /// Must be called once, right after construction, before Activate().
    void Initialize(x17::controllers::ApplicationController& controller);

    void AppTitleBar_BackRequested(const Microsoft::UI::Xaml::Controls::TitleBar& sender, const IInspectable& args);
    void AppTitleBar_PaneToggleRequested(const Microsoft::UI::Xaml::Controls::TitleBar& sender, const IInspectable& args);
    void NavView_ItemInvoked(const Microsoft::UI::Xaml::Controls::NavigationView& sender,
                             const Microsoft::UI::Xaml::Controls::NavigationViewItemInvokedEventArgs& args);
    void ContentFrame_Navigated(const IInspectable& sender, const Microsoft::UI::Xaml::Navigation::NavigationEventArgs& args);
    void ContentFrame_NavigationFailed(const IInspectable& sender, const Microsoft::UI::Xaml::Navigation::NavigationFailedEventArgs& args);
    void SearchBox_TextChanged(const Microsoft::UI::Xaml::Controls::AutoSuggestBox& sender,
                               const Microsoft::UI::Xaml::Controls::AutoSuggestBoxTextChangedEventArgs& args);
    void SearchBox_QuerySubmitted(const Microsoft::UI::Xaml::Controls::AutoSuggestBox& sender,
                                  const Microsoft::UI::Xaml::Controls::AutoSuggestBoxQuerySubmittedEventArgs& args);
    void SearchAccelerator_Invoked(const Microsoft::UI::Xaml::Input::KeyboardAccelerator& sender,
                                   const Microsoft::UI::Xaml::Input::KeyboardAcceleratorInvokedEventArgs& args);

private:
    struct Route {
        x17::controllers::PageId id;
        Windows::UI::Xaml::Interop::TypeName pageType;
    };

    void ConfigureWindow();
    void BuildNavigationMenu();
    void NavigateTo(std::string_view tag);
    void SelectMenuItem(std::string_view tag);
    void ApplyTheme(x17::models::ThemePreference theme);
    [[nodiscard]] const Route* FindRoute(std::string_view tag) const;

    x17::controllers::ApplicationController* m_controller{nullptr};
    X17ForceLab::ShellContext m_shellContext{nullptr};
    std::vector<std::pair<std::string_view, Route>> m_routes;
};

} // namespace winrt::X17ForceLab::implementation

namespace winrt::X17ForceLab::factory_implementation {

struct MainWindow : MainWindowT<MainWindow, implementation::MainWindow> {};

} // namespace winrt::X17ForceLab::factory_implementation

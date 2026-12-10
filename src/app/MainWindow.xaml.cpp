#include "pch.h"

#include "MainWindow.xaml.h"
#if __has_include("MainWindow.g.cpp")
#include "MainWindow.g.cpp"
#endif

#include "ShellContext.h"

#include <winrt/X17ForceLab.h>

#include <algorithm>
#include <string>

namespace mux = winrt::Microsoft::UI::Xaml;
namespace muxc = winrt::Microsoft::UI::Xaml::Controls;

using x17::controllers::NavigationController;
using x17::controllers::NavigationSection;
using x17::controllers::PageDescriptor;
using x17::controllers::PageId;
using x17::models::ThemePreference;

namespace winrt::X17ForceLab::implementation {

namespace {

constexpr int kInitialWidthDip = 1400;
constexpr int kInitialHeightDip = 900;
constexpr int kMinimumWidthDip = 900;
constexpr int kMinimumHeightDip = 600;
constexpr std::string_view kStartPageTag = "dashboard";

// Single place mapping the controller's page catalogue to XAML page types.
Windows::UI::Xaml::Interop::TypeName PageTypeFor(PageId id) {
    switch (id) {
    case PageId::Dashboard: return xaml_typename<X17ForceLab::DashboardPage>();
    case PageId::EventSimulator: return xaml_typename<X17ForceLab::EventSimulatorPage>();
    case PageId::X17Explorer: return xaml_typename<X17ForceLab::X17ExplorerPage>();
    case PageId::IpcStandardModel: return xaml_typename<X17ForceLab::IpcStandardModelPage>();
    case PageId::NuclearAtlas: return xaml_typename<X17ForceLab::NuclearAtlasPage>();
    case PageId::FifthForce: return xaml_typename<X17ForceLab::FifthForcePage>();
    case PageId::ParameterSpace: return xaml_typename<X17ForceLab::ParameterSpacePage>();
    case PageId::StatisticalAnalysis: return xaml_typename<X17ForceLab::StatisticalAnalysisPage>();
    case PageId::ExperimentDesigner: return xaml_typename<X17ForceLab::ExperimentDesignerPage>();
    case PageId::DataExplorer: return xaml_typename<X17ForceLab::DataExplorerPage>();
    case PageId::Results: return xaml_typename<X17ForceLab::ResultsPage>();
    case PageId::Settings: return xaml_typename<X17ForceLab::SettingsPage>();
    case PageId::About: return xaml_typename<X17ForceLab::AboutPage>();
    }
    throw hresult_invalid_argument(L"Unknown page identifier.");
}

int Scale(int dip, UINT dpi) noexcept {
    return MulDiv(dip, static_cast<int>(dpi), USER_DEFAULT_SCREEN_DPI);
}

muxc::NavigationViewItem MakeMenuItem(const PageDescriptor& page) {
    muxc::NavigationViewItem item;
    const auto title = to_hstring(page.title);
    item.Content(box_value(title));
    item.Tag(box_value(to_hstring(page.tag)));
    muxc::FontIcon icon;
    icon.Glyph(to_hstring(page.glyph));
    item.Icon(icon);
    mux::Automation::AutomationProperties::SetName(item, title);
    muxc::ToolTipService::SetToolTip(item, box_value(to_hstring(page.subtitle)));
    return item;
}

} // namespace

void MainWindow::Initialize(x17::controllers::ApplicationController& controller) {
    m_controller = &controller;

    x17::views::ShellServices services;
    services.controller = m_controller;
    HWND hwnd{nullptr};
    if (auto native = this->try_as<::IWindowNative>()) {
        check_hresult(native->get_WindowHandle(&hwnd));
    }
    services.nativeWindowHandle = reinterpret_cast<std::uintptr_t>(hwnd);
    services.applyTheme = [weak = get_weak()](ThemePreference theme) {
        if (auto self = weak.get()) {
            self->ApplyTheme(theme);
        }
    };
    services.navigateTo = [weak = get_weak()](std::string_view tag) {
        if (auto self = weak.get()) {
            self->NavigateTo(tag);
        }
    };
    m_shellContext = make<ShellContext>(std::move(services));

    for (const auto& page : m_controller->navigation().pages()) {
        m_routes.emplace_back(page.tag, Route{page.id, PageTypeFor(page.id)});
    }

    ConfigureWindow();
    BuildNavigationMenu();
    ApplyTheme(m_controller->settings().theme());
    NavigateTo(kStartPageTag);
}

void MainWindow::ConfigureWindow() {
    ExtendsContentIntoTitleBar(true);
    SetTitleBar(AppTitleBar());

    auto appWindow = AppWindow();
    appWindow.TitleBar().PreferredHeightOption(Microsoft::UI::Windowing::TitleBarHeightOption::Tall);

    HWND hwnd{nullptr};
    if (auto native = this->try_as<::IWindowNative>()) {
        check_hresult(native->get_WindowHandle(&hwnd));
    }
    const UINT dpi = hwnd != nullptr ? GetDpiForWindow(hwnd) : USER_DEFAULT_SCREEN_DPI;

    appWindow.Resize({Scale(kInitialWidthDip, dpi), Scale(kInitialHeightDip, dpi)});
    if (auto presenter = appWindow.Presenter().try_as<Microsoft::UI::Windowing::OverlappedPresenter>()) {
        presenter.PreferredMinimumWidth(Scale(kMinimumWidthDip, dpi));
        presenter.PreferredMinimumHeight(Scale(kMinimumHeightDip, dpi));
    }
}

void MainWindow::BuildNavigationMenu() {
    auto menuItems = NavView().MenuItems();
    auto footerItems = NavView().FooterMenuItems();
    menuItems.Clear();
    footerItems.Clear();

    std::optional<NavigationSection> currentSection;
    for (const auto& page : m_controller->navigation().pages()) {
        if (page.section == NavigationSection::Footer) {
            footerItems.Append(MakeMenuItem(page));
            continue;
        }
        if (page.section != currentSection) {
            currentSection = page.section;
            muxc::NavigationViewItemHeader header;
            header.Content(box_value(to_hstring(NavigationController::sectionName(page.section))));
            menuItems.Append(header);
        }
        menuItems.Append(MakeMenuItem(page));
    }
}

const MainWindow::Route* MainWindow::FindRoute(std::string_view tag) const {
    const auto it = std::ranges::find_if(m_routes, [tag](const auto& entry) { return entry.first == tag; });
    return it != m_routes.end() ? &it->second : nullptr;
}

void MainWindow::NavigateTo(std::string_view tag) {
    const Route* route = FindRoute(tag);
    if (route == nullptr) {
        ShellInfoBar().Message(L"Unknown page: " + to_hstring(tag));
        ShellInfoBar().IsOpen(true);
        m_controller->logger().warning("navigation", "Unknown page tag: " + std::string{tag});
        return;
    }
    if (ContentFrame().CurrentSourcePageType().Name == route->pageType.Name) {
        return;
    }
    ContentFrame().Navigate(route->pageType, m_shellContext, mux::Media::Animation::EntranceNavigationTransitionInfo{});
}

void MainWindow::SelectMenuItem(std::string_view tag) {
    const auto wanted = to_hstring(tag);
    auto matches = [&wanted](const IInspectable& candidate) {
        const auto item = candidate.try_as<muxc::NavigationViewItem>();
        return item && unbox_value_or<hstring>(item.Tag(), hstring{}) == wanted;
    };
    for (const auto& candidate : NavView().MenuItems()) {
        if (matches(candidate)) {
            NavView().SelectedItem(candidate);
            return;
        }
    }
    for (const auto& candidate : NavView().FooterMenuItems()) {
        if (matches(candidate)) {
            NavView().SelectedItem(candidate);
            return;
        }
    }
}

void MainWindow::ApplyTheme(ThemePreference theme) {
    auto elementTheme = mux::ElementTheme::Default;
    auto titleBarTheme = Microsoft::UI::Windowing::TitleBarTheme::UseDefaultAppMode;
    switch (theme) {
    case ThemePreference::System:
        break;
    case ThemePreference::Light:
        elementTheme = mux::ElementTheme::Light;
        titleBarTheme = Microsoft::UI::Windowing::TitleBarTheme::Light;
        break;
    case ThemePreference::Dark:
        elementTheme = mux::ElementTheme::Dark;
        titleBarTheme = Microsoft::UI::Windowing::TitleBarTheme::Dark;
        break;
    }
    RootGrid().RequestedTheme(elementTheme);
    AppWindow().TitleBar().PreferredTheme(titleBarTheme);
}

void MainWindow::AppTitleBar_BackRequested(const muxc::TitleBar&, const IInspectable&) {
    if (ContentFrame().CanGoBack()) {
        ContentFrame().GoBack();
    }
}

void MainWindow::AppTitleBar_PaneToggleRequested(const muxc::TitleBar&, const IInspectable&) {
    NavView().IsPaneOpen(!NavView().IsPaneOpen());
}

void MainWindow::NavView_ItemInvoked(const muxc::NavigationView&, const muxc::NavigationViewItemInvokedEventArgs& args) {
    if (const auto container = args.InvokedItemContainer()) {
        const auto tag = unbox_value_or<hstring>(container.Tag(), hstring{});
        if (!tag.empty()) {
            NavigateTo(to_string(tag));
        }
    }
}

void MainWindow::ContentFrame_Navigated(const IInspectable&, const mux::Navigation::NavigationEventArgs& args) {
    ShellInfoBar().IsOpen(false);

    const auto sourceName = args.SourcePageType().Name;
    for (const auto& [tag, route] : m_routes) {
        if (route.pageType.Name == sourceName) {
            SelectMenuItem(tag);
            m_controller->logger().trace("navigation", "Opened page " + std::string{tag});
            break;
        }
    }
    AppTitleBar().IsBackButtonEnabled(ContentFrame().CanGoBack());
}

void MainWindow::ContentFrame_NavigationFailed(const IInspectable&, const mux::Navigation::NavigationFailedEventArgs& args) {
    args.Handled(true);
    ShellInfoBar().Message(L"Could not open page " + args.SourcePageType().Name + L" (HRESULT " +
                           to_hstring(static_cast<int32_t>(args.Exception().value)) + L").");
    ShellInfoBar().IsOpen(true);
    m_controller->logger().error("navigation", "Could not open page " + to_string(args.SourcePageType().Name) +
                                 " (HRESULT " + std::to_string(static_cast<int32_t>(args.Exception().value)) + ")");
}

void MainWindow::SearchBox_TextChanged(const muxc::AutoSuggestBox& sender, const muxc::AutoSuggestBoxTextChangedEventArgs& args) {
    if (args.Reason() != muxc::AutoSuggestionBoxTextChangeReason::UserInput) {
        return;
    }
    auto suggestions = single_threaded_vector<IInspectable>();
    const auto& navigation = m_controller->navigation();
    const auto results = navigation.search(to_string(sender.Text()));
    for (const PageId id : results) {
        suggestions.Append(box_value(to_hstring(navigation.descriptor(id).title)));
    }
    if (results.empty() && !sender.Text().empty()) {
        suggestions.Append(box_value(hstring{L"No matching page"}));
    }
    sender.ItemsSource(suggestions);
}

void MainWindow::SearchBox_QuerySubmitted(const muxc::AutoSuggestBox& sender, const muxc::AutoSuggestBoxQuerySubmittedEventArgs& args) {
    const auto& navigation = m_controller->navigation();

    if (const auto chosen = args.ChosenSuggestion()) {
        const auto title = to_string(unbox_value_or<hstring>(chosen, hstring{}));
        for (const auto& page : navigation.pages()) {
            if (page.title == title) {
                NavigateTo(page.tag);
                sender.Text(L"");
                return;
            }
        }
        return;
    }

    const auto results = navigation.search(to_string(args.QueryText()));
    if (!results.empty()) {
        NavigateTo(navigation.descriptor(results.front()).tag);
        sender.Text(L"");
    }
}

void MainWindow::SearchAccelerator_Invoked(const mux::Input::KeyboardAccelerator&, const mux::Input::KeyboardAcceleratorInvokedEventArgs& args) {
    SearchBox().Focus(mux::FocusState::Programmatic);
    args.Handled(true);
}

} // namespace winrt::X17ForceLab::implementation

#pragma once

#include "AboutPage.g.h"
#include "PageHost.h"

namespace winrt::X17ForceLab::implementation {

struct AboutPage : AboutPageT<AboutPage> {
    AboutPage() = default;

    void OnNavigatedTo(const Microsoft::UI::Xaml::Navigation::NavigationEventArgs& args);
    void Attach(const x17::views::ShellServices& services);
};

} // namespace winrt::X17ForceLab::implementation

namespace winrt::X17ForceLab::factory_implementation {

struct AboutPage : AboutPageT<AboutPage, implementation::AboutPage> {};

} // namespace winrt::X17ForceLab::factory_implementation

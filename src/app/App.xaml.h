#pragma once

#include "App.xaml.g.h"

namespace winrt::X17ForceLab::implementation {

struct App : AppT<App> {
    App();

    void OnLaunched(const Microsoft::UI::Xaml::LaunchActivatedEventArgs& args);

private:
    // Composition root of the MVC application layer; lives as long as the application.
    std::unique_ptr<x17::controllers::ApplicationController> m_controller;
    Microsoft::UI::Xaml::Window m_window{nullptr};
    // Startup problems detected before the controller (and its logger) exist.
    std::vector<std::string> m_startupWarnings;
};

} // namespace winrt::X17ForceLab::implementation

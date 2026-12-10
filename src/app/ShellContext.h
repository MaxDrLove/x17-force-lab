#pragma once

#include "ShellContext.g.h"
#include "PageHost.h"

namespace winrt::X17ForceLab::implementation {

struct ShellContext : ShellContextT<ShellContext> {
    explicit ShellContext(x17::views::ShellServices services) : m_services(std::move(services)) {}

    [[nodiscard]] const x17::views::ShellServices& Services() const noexcept { return m_services; }

private:
    x17::views::ShellServices m_services;
};

} // namespace winrt::X17ForceLab::implementation

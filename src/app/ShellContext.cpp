#include "pch.h"

#include "ShellContext.h"
#if __has_include("ShellContext.g.cpp")
#include "ShellContext.g.cpp"
#endif

namespace x17::views {

const ShellServices* shellServicesFrom(const winrt::Windows::Foundation::IInspectable& navigationParameter) {
    if (const auto context = navigationParameter.try_as<winrt::X17ForceLab::ShellContext>()) {
        return &winrt::get_self<winrt::X17ForceLab::implementation::ShellContext>(context)->Services();
    }
    return nullptr;
}

} // namespace x17::views

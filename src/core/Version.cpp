#include "core/Version.h"

#include <format>

#if !defined(X17_VERSION_MAJOR) || !defined(X17_VERSION_MINOR) || !defined(X17_VERSION_PATCH)
#error "X17_VERSION_MAJOR/MINOR/PATCH must be defined by the build (see Directory.Build.props)."
#endif

namespace x17::core {

BuildInfo buildInfo() {
    BuildInfo info{};
    info.softwareVersion = std::format("{}.{}.{}", X17_VERSION_MAJOR, X17_VERSION_MINOR, X17_VERSION_PATCH);
#ifdef _DEBUG
    info.configuration = "Debug";
#else
    info.configuration = "Release";
#endif
#if defined(_M_ARM64)
    info.architecture = "ARM64";
#elif defined(_M_X64)
    info.architecture = "x64";
#else
    info.architecture = "unknown";
#endif
#ifdef _MSC_FULL_VER
    info.compiler = std::format("MSVC {}.{}.{}", _MSC_VER / 100, _MSC_VER % 100, _MSC_FULL_VER % 100000);
#else
    info.compiler = "unknown compiler";
#endif
#ifdef _MSVC_LANG
    constexpr long lang = _MSVC_LANG;
#else
    constexpr long lang = __cplusplus;
#endif
    const char* name = lang > 202302L ? "C++26 (working draft)" : lang >= 202302L ? "C++23" : lang >= 202002L ? "C++20" : "pre-C++20";
    info.cppStandard = std::format("{} (language macro {})", name, lang);
    return info;
}

} // namespace x17::core

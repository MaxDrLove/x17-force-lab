#pragma once

#include <string>
#include <string_view>

namespace x17::core {

/// Build and toolchain information gathered at compile time (used by About and,
/// later, by SimulationManifest for reproducibility).
struct BuildInfo {
    std::string softwareVersion;      // "major.minor.patch" from Directory.Build.props
    std::string_view configuration;   // "Debug" / "Release"
    std::string_view architecture;    // "x64" / "ARM64"
    std::string compiler;             // e.g. "MSVC 19.51.36231"
    std::string cppStandard;          // e.g. "C++23 (_MSVC_LANG=202302)"
};

[[nodiscard]] BuildInfo buildInfo();

} // namespace x17::core

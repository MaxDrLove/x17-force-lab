# Building X17 Force Lab

## Toolchain (verified on the development machine, Phase 1)

| Tool | Version used | Notes |
|---|---|---|
| Visual Studio | 2026 Community 18.x | Workload *Desktop development with C++*; MSBuild from `MSBuild\Current\Bin\amd64` |
| MSVC toolset | v145 (MSVC 14.51, compiler 19.51) | x64 host/target. ARM64 target tools were **not** installed, so ARM64 configurations exist but are untested |
| Windows SDK | 10.0.26100.0 | `WindowsTargetPlatformVersion` = 10.0 (latest installed) |
| Windows App SDK | 2.7.0 (stable) via NuGet | Framework-dependent, unpackaged; requires the **Windows App Runtime 2.7** on the machine |
| C++/WinRT | 2.0.250303.1 (NuGet) | |
| WIL | 1.0.260126.7 (NuGet) | |
| Catch2 | 3.16.1 via vcpkg (manifest mode) | Unit-test runner |
| nlohmann-json | 3.12.0 via vcpkg (manifest mode) | Versioned nuclear-transition JSON parser |
| vcpkg | the instance bundled with Visual Studio (`VC\vcpkg`), or `%VCPKG_ROOT%` if set | baseline pinned in `vcpkg-configuration.json` |

C++ standard: MSBuild `LanguageStandard = stdcpp23`, which this compiler maps to **`/std:c++23preview`**
(`_MSVC_LANG == 202302`). There is no non-preview `/std:c++23` switch in MSVC 14.51. Warnings: `/W4 /WX`
in all four projects; `/utf-8`, `/permissive-`, `/Zc:__cplusplus`.

## Dependencies

* **NuGet (packages.config)** — `src\packages.X17ForceLab.config` lists the Windows App SDK component packages
  (`Base`, `Foundation`, `InteractiveExperiences`, `Runtime`, `WinUI`), C++/WinRT, WIL, the Windows SDK build
  tools and WebView2. They are restored into `packages\`.
* **vcpkg (manifest)** — `vcpkg.json` (Catch2 and nlohmann-json). Installed automatically into
  `vcpkg_installed\` during the build.

## Commands

```powershell
# Everything: locate MSBuild (vswhere), download nuget.exe to .tools\ if needed, restore, build, test.
.\scripts\build.ps1 [-Configuration Debug|Release] [-Platform x64|ARM64] [-Rebuild] [-SkipTests] [-Run]

# Manual equivalent
.\.tools\nuget.exe restore src\packages.X17ForceLab.config -PackagesDirectory packages
& "<VS>\MSBuild\Current\Bin\amd64\MSBuild.exe" X17ForceLab.sln /p:Configuration=Debug /p:Platform=x64 /m
.\build\bin\x64\Debug\x17tests\x17tests.exe

# UI smoke test (launches the built app, drives it through UI Automation, stops it)
.\scripts\ui-smoke.ps1 [-Configuration Debug|Release]
```

Both scripts run under PowerShell 7 (`pwsh`) and Windows PowerShell 5.1. The VS Code tasks in
`.vscode/tasks.json` call `pwsh`:

* `build: Debug x64 + tests` (the default build task);
* `build: Release x64 + tests`;
* `build: Debug x64 (no tests)`;
* `test: unit tests (Debug x64)`;
* `test: UI smoke (Debug x64)`.

## Output layout

Defined in `Directory.Build.props`:

```
build\obj\<Project>\<Platform>\<Configuration>\     intermediate files
build\bin\<Platform>\<Configuration>\<Project>\     binaries
    X17ForceLab\X17ForceLab.exe (+ .pri, .xbf, Microsoft.WindowsAppRuntime.Bootstrap.dll)
    x17tests\x17tests.exe
src\Generated Files\                                 C++/WinRT projections and XAML compiler output
```

## Running

`X17ForceLab.exe` is an unpackaged, framework-dependent Windows App SDK application: the generated bootstrap
code loads the Windows App Runtime 2.7 framework package at start-up. If the runtime is missing, install it
from the Windows App SDK downloads page (same major.minor version).

## Known build notes

* The XAML compiler writes `*.xaml.g.h` under `Generated Files\<source folder>\`; the app project adds
  `Generated Files\app` and `Generated Files\views` to the include path for that reason.
* All four projects build warning-free with `/W4 /WX` (Debug and Release, x64).
* ARM64: configurations are present in every project and in the solution, but cannot be built on this
  machine until the *MSVC v145 ARM64 build tools* component is installed.
* `Generated Files\` is shared by all configurations. This is the standard location set by Visual
  Studio's `Microsoft.Cpp.AppContainerApplication.props`. A **Rebuild** deletes it first (C++/WinRT
  `CppWinRTClean` target). If an editor's C/C++ indexer is reading the freshly generated headers at that
  moment, the build fails with `MSB3061` ("file in use"). The workspace `.vscode/settings.json` keeps
  the VS Code C/C++ extension's indexer out of `Generated Files`, `build`, `packages` and
  `vcpkg_installed` for that reason. If the error still occurs, wait for indexing to finish and run the
  command again.

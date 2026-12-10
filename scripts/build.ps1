<#
.SYNOPSIS
    Restores dependencies, builds X17 Force Lab and runs the unit tests.

.DESCRIPTION
    1. Locates MSBuild with vswhere (Visual Studio 2022/2026 or Build Tools with the C++ and Windows App SDK workloads).
    2. Downloads nuget.exe into .tools\ if needed and restores the WinUI NuGet packages into packages\.
    3. Builds X17ForceLab.sln (vcpkg installs Catch2 automatically in manifest mode during the build).
    4. Runs build\bin\<Platform>\<Configuration>\x17tests\x17tests.exe when the platform matches the host.

.EXAMPLE
    .\scripts\build.ps1
    .\scripts\build.ps1 -Configuration Release
    .\scripts\build.ps1 -Rebuild -Run
#>
[CmdletBinding()]
param(
    [ValidateSet('Debug', 'Release')]
    [string]$Configuration = 'Debug',

    [ValidateSet('x64', 'ARM64')]
    [string]$Platform = 'x64',

    # Clean and build everything.
    [switch]$Rebuild,

    # Do not run the unit tests after the build.
    [switch]$SkipTests,

    # Launch the application after a successful build (and tests).
    [switch]$Run
)

$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$solution = Join-Path $root 'X17ForceLab.sln'

function Find-MSBuild {
    $vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
    if (-not (Test-Path $vswhere)) {
        throw "vswhere.exe not found ($vswhere). Install Visual Studio or the Visual Studio Build Tools."
    }
    $msbuild = & $vswhere -latest -prerelease -products * -requires Microsoft.Component.MSBuild -find 'MSBuild\**\Bin\amd64\MSBuild.exe' |
        Select-Object -First 1
    if (-not $msbuild) {
        throw 'MSBuild not found by vswhere. Install the "Desktop development with C++" workload.'
    }
    return $msbuild
}

function Get-NuGet {
    $nuget = Join-Path $root '.tools\nuget.exe'
    if (-not (Test-Path $nuget)) {
        New-Item -ItemType Directory -Force (Split-Path $nuget) | Out-Null
        Write-Host 'Downloading nuget.exe ...'
        Invoke-WebRequest -Uri 'https://dist.nuget.org/win-x86-commandline/latest/nuget.exe' -OutFile $nuget
    }
    return $nuget
}

$msbuild = Find-MSBuild
Write-Host "MSBuild: $msbuild"

$nuget = Get-NuGet
Write-Host 'Restoring NuGet packages ...'
& $nuget restore (Join-Path $root 'src\packages.X17ForceLab.config') -PackagesDirectory (Join-Path $root 'packages') -NonInteractive
if ($LASTEXITCODE -ne 0) { throw "NuGet restore failed (exit code $LASTEXITCODE)." }

$target = if ($Rebuild) { 'Rebuild' } else { 'Build' }
Write-Host "Building $Configuration|$Platform ($target) ..."
& $msbuild $solution "/t:$target" "/p:Configuration=$Configuration" "/p:Platform=$Platform" /m /nologo /v:minimal
if ($LASTEXITCODE -ne 0) { throw "Build failed (exit code $LASTEXITCODE)." }

$binDir = Join-Path $root "build\bin\$Platform\$Configuration"
$hostArch = [System.Runtime.InteropServices.RuntimeInformation]::OSArchitecture.ToString()

if (-not $SkipTests) {
    if ($hostArch -ieq $Platform) {
        Write-Host 'Running unit tests ...'
        & (Join-Path $binDir 'x17tests\x17tests.exe')
        if ($LASTEXITCODE -ne 0) { throw "Unit tests failed (exit code $LASTEXITCODE)." }
    } else {
        Write-Warning "Tests not run: $Platform binaries cannot run on this $hostArch host."
    }
}

if ($Run) {
    $exe = Join-Path $binDir 'X17ForceLab\X17ForceLab.exe'
    Write-Host "Launching $exe"
    Start-Process -FilePath $exe
}

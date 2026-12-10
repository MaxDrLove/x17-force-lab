<#
.SYNOPSIS
    UI smoke test of X17 Force Lab through Windows UI Automation.

.DESCRIPTION
    Launches build\bin\<Platform>\<Configuration>\X17ForceLab\X17ForceLab.exe, then checks:
      * the main window title;
      * the 13 navigation items, each page opening without a navigation failure;
      * Dashboard defaults (hypothetical 16.9 MeV/c^2 mass, computed 11.68 fm range, provenance labels);
      * the X17 Explorer -> controller -> Dashboard round trip (edit, validate, apply);
      * the Nuclear Atlas empty state and invalid JSON-path error handling;
      * a user-input scalar Yukawa potential and invalid mediator-mass validation;
      * Yukawa potential curves (range computed from the mediator mass, pairs without a user
        coupling reported instead of drawn, logarithmic |V| and linear signed-V axes, rejection of
        an inverted separation range);
      * rejection of an invalid mass;
      * the approximate IPC spectrum, detector-acceptance input and threshold error;
      * a fixed-background Poisson likelihood, local p-value and integer-count validation;
      * seeded pseudo-experiment false-positive-rate and power estimates;
      * one-click Dashboard research on version-pinned published masses, source/counter-evidence display,
        six sensitivity scenarios, five physics validations, report file export, depth/boundary limits
        and invalid inputs;
      * offline evidence catalogue export, complete record audit, 36 family/correlation fits,
        conditional benchmark coupling sweeps and rejection of fractional scan sizes;
      * joint spectrum JSON import, source-preserving report export, null calibration, rejected
        overlapping inputs and cancellation; synthetic test counts never become a discovery;
      * sourced response-matrix folding with detector losses, true-bin templates, per-bin predictions,
        missing mass coverage, calibration overlap and unsupported shape uncertainties;
      * Data Explorer source separation, missing values, Unicode nuclear import, event pagination and JSON export;
      * session analyses shared with Dashboard/Results, summary copy and actual SVG figure export;
      * the binned peak search with systematic uncertainties: SIMULATION pseudo-data labelled with
        mu and seed, a constrained fit split into stat and syst parts, profiled/fixed/marginalised
        likelihood scans, background-only q0 pseudo-experiments, a look-elsewhere scan with a global
        p-value, cancellation, and rejection of malformed or mismatched USER INPUT counts;
      * a parameter-space scan that keeps regions unevaluated without evidence;
      * experiment-design ranking from explicit user-predicted Poisson yields and constraints;
      * prospective discovery power, exposure caps and false-alarm risk under assumed background shifts;
      * separate control-region precision sizing, transfer comparison and invalid-input report clearing;
      * frozen replication protocol, export-before-unblinding, both multiplicity-adjusted tails,
        complete-input enforcement, navigation persistence and locked result export;
      * Results report availability and project/manifest action states before and after a run;
      * page search and Back navigation;
      * theme selection and local persistence in Settings;
      * a completed Monte Carlo run with seed and simulation provenance;
      * a spin/polarization-model run with the simplified parametric detector, truth/detector
        overlays, an opening-angle chart, a 2D histogram and rejection of an inverted acceptance window;
      * the X17 Explorer physics-consistency panel before and after a simulation;
      * the Settings scientific validation suite (five PASS results with measured values and tolerances);
      * the Settings diagnostic console (hidden by default, level filter, copy to clipboard, clear);
        the user's clipboard data is restored after each copy check;
      * About page version and disclaimer.
    The application is stopped at the end. Exit code 0 when every check passes, 1 otherwise.
    Requires an interactive desktop session (keyboard input is sent to the application window).

.EXAMPLE
    .\scripts\ui-smoke.ps1
    .\scripts\ui-smoke.ps1 -Configuration Release
    .\scripts\ui-smoke.ps1 -ResearchOnly
    .\scripts\ui-smoke.ps1 -DiscoveryOnly
    .\scripts\ui-smoke.ps1 -ReplicationOnly
    .\scripts\ui-smoke.ps1 -ResponseOnly
#>
[CmdletBinding()]
param(
    [ValidateSet('Debug', 'Release')]
    [string]$Configuration = 'Debug',

    [ValidateSet('x64', 'ARM64')]
    [string]$Platform = 'x64',

    [switch]$ResearchOnly,
    [switch]$DiscoveryOnly,
    [switch]$ReplicationOnly,
    [switch]$ResponseOnly
)

$ErrorActionPreference = 'Stop'
if (@($ResearchOnly, $DiscoveryOnly, $ReplicationOnly, $ResponseOnly | Where-Object { $_ }).Count -gt 1) {
    throw 'Choose only one focused UI workflow.'
}
Add-Type -AssemblyName UIAutomationClient, UIAutomationTypes, System.Windows.Forms
Add-Type -TypeDefinition @'
using System;
using System.Runtime.InteropServices;
public static class X17SmokeNativeControls {
    [DllImport("user32.dll", CharSet = CharSet.Unicode)]
    public static extern IntPtr SendMessageW(IntPtr window, uint message, IntPtr wParam, string text);
    [DllImport("user32.dll")]
    [return: MarshalAs(UnmanagedType.Bool)]
    public static extern bool PostMessageW(IntPtr window, uint message, IntPtr wParam, IntPtr lParam);
}
'@

$root = Split-Path -Parent $PSScriptRoot
$exe = Join-Path $root "build\bin\$Platform\$Configuration\X17ForceLab\X17ForceLab.exe"
if (-not (Test-Path $exe)) { throw "Application not built: $exe" }

$AE = [System.Windows.Automation.AutomationElement]
$TS = [System.Windows.Automation.TreeScope]
$CT = [System.Windows.Automation.ControlType]
$script:failures = 0
$script:window = $null

function Check([string]$name, [bool]$condition, [string]$detail = '') {
    $status = if ($condition) { 'PASS' } else { 'FAIL'; $script:failures++ }
    Write-Host ('[{0}] {1}{2}' -f $status, $name, $(if ($detail) { " - $detail" } else { '' }))
}
function Cond($property, $value) { New-Object System.Windows.Automation.PropertyCondition($property, $value) }
function And($a, $b) { New-Object System.Windows.Automation.AndCondition($a, $b) }
function FindByName($type, [string]$name) { $script:window.FindFirst($TS::Descendants, (And (Cond $AE::ControlTypeProperty $type) (Cond $AE::NameProperty $name))) }
function FindAnyByName([string]$name) { $script:window.FindFirst($TS::Descendants, (Cond $AE::NameProperty $name)) }
function Texts() { @($script:window.FindAll($TS::Descendants, (Cond $AE::ControlTypeProperty $CT::Text)) | ForEach-Object { $_.Current.Name }) }
function TextsAfter([string]$label, [int]$count) {
    $all = Texts
    $i = [array]::IndexOf($all, $label)
    if ($i -lt 0) { return , @() }
    # Unary comma: keep a one-element result as an array (PowerShell would unroll it to a string).
    return , @($all[($i + 1)..([Math]::Min($all.Count - 1, $i + $count))])
}
function PageTitle() {
    $t = $script:window.FindFirst($TS::Descendants, (Cond $AE::AutomationIdProperty 'PageTitle'))
    if ($t) { $t.Current.Name } else { '' }
}
function Select-Item($element) {
    $pattern = $null
    if ($element.TryGetCurrentPattern([System.Windows.Automation.SelectionItemPattern]::Pattern, [ref]$pattern)) { $pattern.Select(); return $true }
    if ($element.TryGetCurrentPattern([System.Windows.Automation.InvokePattern]::Pattern, [ref]$pattern)) { $pattern.Invoke(); return $true }
    return $false
}
# Polls the probe until it returns a truthy value or the timeout elapses; returns the last value.
function WaitFor([scriptblock]$probe, [int]$timeoutMs = 10000) {
    $deadline = (Get-Date).AddMilliseconds($timeoutMs)
    do {
        $result = & $probe
        if ($result) { return $result }
        Start-Sleep -Milliseconds 250
    } while ((Get-Date) -lt $deadline)
    return $result
}
function Go([string]$page) {
    if ((PageTitle) -eq $page) { return }
    $item = WaitFor { FindByName $CT::ListItem $page }
    if (-not $item -or -not (Select-Item $item)) { throw "Cannot select navigation item '$page'." }
    if (-not (WaitFor { (PageTitle) -eq $page })) { throw "Navigation to '$page' did not complete (current page: $(PageTitle))." }
}
function Set-Number([string]$automationName, [string]$value) {
    $preferSpinner = $automationName -in @('Number of events', 'Random seed', 'Worker threads')
    $box = if ($preferSpinner) { FindByName $CT::Spinner $automationName } else { $null }
    if ($box) {
        $pattern = $box.GetCurrentPattern([System.Windows.Automation.RangeValuePattern]::Pattern)
        $pattern.SetValue([double]::Parse($value, [System.Globalization.CultureInfo]::InvariantCulture))
    }
    else {
        $box = FindByName $CT::Edit $automationName
        if ($box) {
            $pattern = $box.GetCurrentPattern([System.Windows.Automation.ValuePattern]::Pattern)
            $box.SetFocus()
            $pattern.SetValue($value)
            [System.Windows.Forms.SendKeys]::SendWait('{ENTER}')  # Text-backed fields commit on Enter or focus loss
        }
        else {
            $box = FindByName $CT::Spinner $automationName
            if (-not $box) { throw "Numeric control not found: $automationName" }
            $pattern = $box.GetCurrentPattern([System.Windows.Automation.RangeValuePattern]::Pattern)
            $pattern.SetValue([double]::Parse($value, [System.Globalization.CultureInfo]::InvariantCulture))
        }
    }
    Start-Sleep -Milliseconds 500
}
function Press([string]$automationName) {
    $button = FindByName $CT::Button $automationName
    if (-not $button) { return $false }
    if (-not $button.Current.IsEnabled) { throw "Button is disabled: $automationName" }
    ($button.GetCurrentPattern([System.Windows.Automation.InvokePattern]::Pattern)).Invoke()
    return $true
}
function Read-Text([string]$automationName) {
    $box = FindByName $CT::Edit $automationName
    if (-not $box) { return '' }
    return $box.GetCurrentPattern([System.Windows.Automation.ValuePattern]::Pattern).Current.Value
}
function Read-ReadyFile([string]$path) {
    if (-not (Test-Path -LiteralPath $path)) { return $null }
    try {
        return [System.IO.File]::ReadAllText($path)
    } catch [System.IO.IOException] {
        $code = $_.Exception.GetBaseException().HResult -band 0xFFFF
        if ($code -ne 32 -and $code -ne 33) { throw }
        Write-Verbose "Waiting for asynchronous export to release file: $path"
        return $null
    }
}
function Save-DialogFile([string]$path) {
    $dialog = WaitFor { $script:window.FindFirst($TS::Descendants, (Cond $AE::ClassNameProperty '#32770')) } 20000
    if (-not $dialog) { throw 'Save dialog did not open.' }
    $edit = WaitFor {
        $dialog.FindFirst($TS::Descendants, (And (Cond $AE::AutomationIdProperty '1001') (Cond $AE::ClassNameProperty 'Edit')))
    } 20000
    $save = $dialog.FindFirst($TS::Descendants, (And (Cond $AE::AutomationIdProperty '1') (Cond $AE::ClassNameProperty 'Button')))
    if (-not $edit -or -not $save) { throw 'Save dialog controls not found.' }
    # Native common-dialog controls may be UIA panes without Value/Invoke patterns.
    $pattern = $null
    if ($edit.TryGetCurrentPattern([System.Windows.Automation.ValuePattern]::Pattern, [ref]$pattern)) {
        $pattern.SetValue($path)
    } else {
        $handle = [IntPtr]$edit.Current.NativeWindowHandle
        if ($handle -eq [IntPtr]::Zero -or
            [X17SmokeNativeControls]::SendMessageW($handle, 0x000C, [IntPtr]::Zero, $path) -eq [IntPtr]::Zero) {
            throw 'Cannot set export file name.'
        }
    }
    $pattern = $null
    if ($save.TryGetCurrentPattern([System.Windows.Automation.InvokePattern]::Pattern, [ref]$pattern)) {
        $pattern.Invoke()
    } else {
        $handle = [IntPtr]$save.Current.NativeWindowHandle
        if ($handle -eq [IntPtr]::Zero -or
            -not [X17SmokeNativeControls]::PostMessageW($handle, 0x00F5, [IntPtr]::Zero, [IntPtr]::Zero)) {
            throw 'Cannot invoke export Save button.'
        }
    }
    $closed = WaitFor { -not $script:window.FindFirst($TS::Descendants, (Cond $AE::ClassNameProperty '#32770')) } 20000
    if (-not $closed) { throw 'Save dialog did not close.' }
}
function Set-Text([string]$automationName, [string]$value) {
    $box = FindByName $CT::Edit $automationName
    if (-not $box) { throw "Text control not found: $automationName" }
    $pattern = $box.GetCurrentPattern([System.Windows.Automation.ValuePattern]::Pattern)
    $pattern.SetValue($value)
    Start-Sleep -Milliseconds 300
}

function Test-ResponseSpectra {
    $stem = Join-Path $env:TEMP ("x17-response-smoke-{0}" -f [Guid]::NewGuid().ToString('N'))
    $inputPath = "$stem.json"
    $reportPath = "$stem-report.txt"
    try {
        $fixture = @{
            formatVersion = '1.1'
            independence = @{ disjointSamples = $true; independentSystematics = $true; basis = 'Separate synthetic fixtures, not measurements' }
            datasets = @('response-smoke-A', 'response-smoke-B' | ForEach-Object {
                @{
                    id = $_; sampleId = $_; source = 'Synthetic response UI fixture'; version = 'ui-1'; provenance = 'SIMULATION'
                    modelBasis = 'Asymmetric inefficient response over non-Gaussian synthetic spectra'; metadata = @{}
                    massUnit = 'MeV/c^2'; countsKind = 'unweighted-integer'; binEdges = @(14, 16, 17, 20); counts = @(26, 101, 23)
                    model = @{
                        type = 'response-folded'; relativeUncertainty = @(0, 0, 0, 0, 0)
                        calibration = @{ disjointFromObserved = $true; sampleIds = @("$_-calibration"); basis = 'Separate synthetic calibration sample' }
                        response = @{
                            source = 'Synthetic response matrix'; version = 'matrix-1'; provenance = 'SIMULATION'
                            uncertaintyTreatment = 'fixed-matrix'; trueBinEdges = @(14, 16, 18, 20)
                            probabilities = @(@(0.5, 0.1, 0), @(0.2, 0.6, 0.1), @(0, 0.1, 0.7))
                        }
                        background = @{ source = 'Synthetic background template'; version = 'background-1'; provenance = 'THEORY'; expectedCounts = @(20, 40, 10) }
                        signals = @{
                            source = 'Synthetic signal templates'; version = 'signals-1'; provenance = 'THEORY'
                            templates = @(
                                @{ mass = 16; expectedCounts = @(60, 0, 0) },
                                @{ mass = 17; expectedCounts = @(0, 60, 0) },
                                @{ mass = 18; expectedCounts = @(0, 0, 60) }
                            )
                        }
                    }
                }
            })
        }
        $fixture | ConvertTo-Json -Depth 12 | Set-Content -LiteralPath $inputPath -Encoding utf8
        Go 'Statistical Analysis'
        Set-Text 'Joint fit JSON path' $inputPath
        Set-Number 'Joint fit minimum mass' '16'
        Set-Number 'Joint fit maximum mass' '18'
        Set-Number 'Joint fit mass points' '3'
        Set-Number 'Joint fit toys' '8'
        Set-Number 'Joint fit seed' '17'
        [void](Press 'Run joint spectrum search')
        $done = WaitFor {
            Texts | Where-Object { $_ -like 'Joint spectrum search: COMPLETED | 2 datasets | 3 mass points | best grid mass 17 *' } |
                Select-Object -First 1
        } 60000
        $report = (Read-Text 'Joint spectrum report') -replace '\r\n?', "`n"
        Check 'Joint search folds sourced spectra through the detector response without renormalizing losses' (
            $done -and $report.Contains('MODEL: RESPONSE-FOLDED') -and
            $report.Contains('Nominal accepted signal 48 | signal acceptance 0.8; accepted background 54 / true background 70.') -and
            $report.Contains('14 | 16 | 26 | 6 | 14 | 14 |') -and $report.Contains('16 | 17 | 101 | 36 | 29 | 29 |')
        )
        Check 'Folded report distinguishes count/model provenance and unsupported response uncertainty' (
            $report.Contains('Response: SIMULATION | Synthetic response matrix') -and
            $report.Contains('True background: THEORY | Synthetic background template') -and
            $report.Contains('FIXED RESPONSE WARNING') -and $report.Contains('confirmation NOT ESTABLISHED')
        )
        [void](Press 'Export joint spectrum report')
        Save-DialogFile $reportPath
        $saved = WaitFor {
            $text = Read-ReadyFile $reportPath
            if ($text -and ($text -replace '\r\n?', "`n") -ceq $report) { return $text }
        }
        Check 'Response report export preserves the matrix, all templates and numerical predictions' (
            $saved -and $saved.Contains('"formatVersion": "1.1"') -and $saved.Contains('"uncertaintyTreatment": "fixed-matrix"')
        )
        Go 'Results'
        Check 'Results retains sourced response predictions independently of the workspace hypothesis' (
            ((Texts) -join ' ').Contains('MODEL: RESPONSE-FOLDED') -and ((Texts) -join ' ').Contains('accepted background 54 / true background 70')
        )
        Go 'Statistical Analysis'
        Check 'Response-model report survives navigation' (((Read-Text 'Joint spectrum report') -replace '\r\n?', "`n") -ceq $report)
        Set-Text 'Joint fit JSON path' $inputPath
        Set-Number 'Joint fit minimum mass' '16'
        Set-Number 'Joint fit maximum mass' '18'
        Set-Number 'Joint fit mass points' '5'
        Set-Number 'Joint fit toys' '8'
        [void](Press 'Run joint spectrum search')
        $rejected = WaitFor { ((Texts) -join ' ').Contains('no signal template at requested mass 16.5') }
        Check 'Missing mass templates are rejected rather than interpolated or replaced with Gaussian peaks' (
            $rejected -and (Read-Text 'Joint spectrum report') -eq '' -and
            -not (FindByName $CT::Button 'Export joint spectrum report').Current.IsEnabled
        )
        Set-Number 'Joint fit mass points' '3'
        $fixture.datasets[0].model.response.probabilities[0][0] = 0.95
        $fixture | ConvertTo-Json -Depth 12 | Set-Content -LiteralPath $inputPath -Encoding utf8
        [void](Press 'Run joint spectrum search')
        $rejected = WaitFor { ((Texts) -join ' ').Contains('response column sums must not exceed one') }
        Check 'Invalid response efficiencies fail explicitly without a replacement result' (
            $rejected -and (Read-Text 'Joint spectrum report') -eq ''
        )
        $fixture.datasets[0].model.response.probabilities[0][0] = 0.5
        $fixture.datasets[1].model.calibration.sampleIds = @('response-smoke-A-calibration')
        $fixture | ConvertTo-Json -Depth 12 | Set-Content -LiteralPath $inputPath -Encoding utf8
        [void](Press 'Run joint spectrum search')
        $rejected = WaitFor { ((Texts) -join ' ').Contains('Calibration sample overlap with observed data or another channel is unsupported') }
        Check 'Shared calibration is rejected instead of treating correlated models as independent' ([bool]$rejected)
        $fixture.datasets[1].model.calibration.sampleIds = @('response-smoke-B-calibration')
        $fixture.datasets[0].model.relativeUncertainty[0] = 0.01
        $fixture | ConvertTo-Json -Depth 12 | Set-Content -LiteralPath $inputPath -Encoding utf8
        [void](Press 'Run joint spectrum search')
        $rejected = WaitFor { ((Texts) -join ' ').Contains('Fixed templates support only signal-efficiency and background-normalization uncertainties') }
        Check 'Unimplemented shape uncertainties are rejected rather than silently ignored' (
            $rejected -and (Read-Text 'Joint spectrum report') -eq ''
        )
    }
    finally {
        foreach ($path in @($inputPath, $reportPath)) {
            if (Test-Path -LiteralPath $path) { Remove-Item -LiteralPath $path }
        }
    }
}

function Test-IndependentReplication {
    $stem = Join-Path $env:TEMP ("x17-replication-smoke-{0}" -f [Guid]::NewGuid().ToString('N'))
    $planPath = "$stem-plan.json"
    $dataPath = "$stem-counts.json"
    $frozenPath = "$stem-frozen.json"
    $reportPath = "$stem-report.txt"
    try {
        $plan = @{
            formatVersion = '1.0'; protocolId = 'synthetic-ui-protocol'
            hypothesis = 'Synthetic minimum excess, not an X17 prediction'
            predictionSource = 'Synthetic UI fixture, not experimental data'
            developmentSampleIds = @('ui-development'); familyAlpha = 0.05
            channels = @(
                @{ id = 'A'; sampleId = 'ui-holdout-A'; selectionId = 'selection-1'; selection = 'Two disjoint synthetic regions'
                   exposure = 100; exposureUnit = 'arbitrary-unit'; modelBasis = 'Fixed synthetic transfer, no signal in control'
                   lowerTransfer = 1; upperTransfer = 1; minimumSignalFraction = 3 },
                @{ id = 'B'; sampleId = 'ui-holdout-B'; selectionId = 'selection-1'; selection = 'Two disjoint synthetic regions'
                   exposure = 100; exposureUnit = 'arbitrary-unit'; modelBasis = 'Fixed synthetic transfer, no signal in control'
                   lowerTransfer = 1; upperTransfer = 1; minimumSignalFraction = 3 }
            )
        }
        $data = @{
            formatVersion = '1.0'; protocolId = 'synthetic-ui-protocol'
            independence = @{ disjointFromDevelopment = $true; independentOnOff = $true; fixedExposure = $true
                              basis = 'Synthetic UI fixture, not authenticated independence' }
            channels = @(
                @{ id = 'A'; sampleId = 'ui-holdout-A'; selectionId = 'selection-1'; exposure = 100
                   exposureUnit = 'arbitrary-unit'; source = 'Synthetic counts'; version = 'ui-1'
                   provenance = 'SIMULATION'; countsKind = 'unweighted-integer'; on = 2; off = 6 },
                @{ id = 'B'; sampleId = 'ui-holdout-B'; selectionId = 'selection-1'; exposure = 100
                   exposureUnit = 'arbitrary-unit'; source = 'Synthetic counts'; version = 'ui-1'
                   provenance = 'SIMULATION'; countsKind = 'unweighted-integer'; on = 0; off = 0 }
            )
        }
        $plan | ConvertTo-Json -Depth 10 | Set-Content -LiteralPath $planPath -Encoding utf8
        Go 'Dashboard'
        $opened = Press 'Prepare independent replication'
        $ready = WaitFor { (PageTitle) -eq 'Statistical Analysis' -and (FindAnyByName 'Independent replication protocol') }
        if (-not $ready) { throw 'Replication page is unavailable.' }
        $expander = (FindAnyByName 'Independent replication protocol').GetCurrentPattern(
            [System.Windows.Automation.ExpandCollapsePattern]::Pattern)
        $expander.Expand()
        Check 'Dashboard opens replication with observation import disabled before freeze and export' (
            $opened -and -not (FindByName $CT::Button 'Test independent replication').Current.IsEnabled
        )
        Set-Text 'Replication protocol path' $planPath
        [void](Press 'Freeze replication protocol')
        Check 'Protocol freeze requires an explicit unseen-count declaration' (
            ((Texts) -join ' ').Contains('Confirm that the replication counts have not been inspected') -and
            -not (FindByName $CT::Button 'Export frozen replication protocol').Current.IsEnabled
        )
        (FindByName $CT::CheckBox 'Replication counts unseen').GetCurrentPattern(
            [System.Windows.Automation.TogglePattern]::Pattern).Toggle()
        $plan.channels[0].on = 2
        $plan | ConvertTo-Json -Depth 10 | Set-Content -LiteralPath $planPath -Encoding utf8
        [void](Press 'Freeze replication protocol')
        Check 'Observed counts cannot be smuggled into the frozen prediction file' (
            -not (FindByName $CT::Button 'Export frozen replication protocol').Current.IsEnabled -and
            ((Texts) -join ' ').Contains('Every planned channel must provide exactly')
        )
        $plan.channels[0].Remove('on')
        $plan | ConvertTo-Json -Depth 10 | Set-Content -LiteralPath $planPath -Encoding utf8
        [void](Press 'Freeze replication protocol')
        $frozen = WaitFor { (FindByName $CT::Button 'Export frozen replication protocol').Current.IsEnabled }
        Check 'A valid protocol freezes its inputs but still requires successful export before unblinding' (
            $frozen -and -not (FindByName $CT::Button 'Freeze replication protocol').Current.IsEnabled -and
            -not (FindByName $CT::Edit 'Replication protocol path').Current.IsEnabled -and
            -not (FindByName $CT::Button 'Test independent replication').Current.IsEnabled
        )
        # Changing the source file after freezing must not change the in-memory protocol.
        $plan.familyAlpha = 0.9
        $plan.channels[0].minimumSignalFraction = 0.01
        $plan | ConvertTo-Json -Depth 10 | Set-Content -LiteralPath $planPath -Encoding utf8
        [void](Press 'Export frozen replication protocol')
        $dialog = WaitFor { $script:window.FindFirst($TS::Descendants, (Cond $AE::ClassNameProperty '#32770')) }
        if (-not $dialog -or -not [X17SmokeNativeControls]::PostMessageW(
            [IntPtr]$dialog.Current.NativeWindowHandle, 0x0010, [IntPtr]::Zero, [IntPtr]::Zero)) {
            throw 'Could not cancel the protocol export dialog.'
        }
        $closed = WaitFor {
            -not $script:window.FindFirst($TS::Descendants, (Cond $AE::ClassNameProperty '#32770')) -and
            (FindByName $CT::Button 'Export frozen replication protocol').Current.IsEnabled
        }
        Check 'Cancelling a protocol export does not enable observation import' (
            $closed -and -not (FindByName $CT::Button 'Test independent replication').Current.IsEnabled
        )
        [void](Press 'Export frozen replication protocol')
        Save-DialogFile $frozenPath
        $exportReady = WaitFor { (FindByName $CT::Button 'Test independent replication').Current.IsEnabled }
        $saved = (Read-ReadyFile $frozenPath) | ConvertFrom-Json
        Check 'Protocol export uses the frozen snapshot rather than an edited source file' (
            $exportReady -and $saved.familyAlpha -eq 0.05 -and $saved.channels[0].minimumSignalFraction -eq 3 -and
            $saved.channels.Count -eq 2 -and -not $saved.channels[0].PSObject.Properties['on']
        )
        $data.channels[0].on = 2.5
        $data | ConvertTo-Json -Depth 10 | Set-Content -LiteralPath $dataPath -Encoding utf8
        Set-Text 'Replication observations path' $dataPath
        [void](Press 'Test independent replication')
        Check 'Invalid independent counts show an error without publishing partial results' (
            ((Texts) -join ' ').Contains('must be nonnegative JSON integers') -and
            -not (Read-Text 'Replication report').Contains('Prediction-deficit p') -and
            -not (FindByName $CT::Button 'Export replication report').Current.IsEnabled
        )
        $data.channels[0].on = 2
        $data | ConvertTo-Json -Depth 10 | Set-Content -LiteralPath $dataPath -Encoding utf8
        [void](Press 'Test independent replication')
        $report = WaitFor {
            $value = Read-Text 'Replication report'
            if ($value.Contains('INDEPENDENT REPLICATION |')) { return ($value -replace '\r\n?', "`n") }
        }
        Check 'Independent replication retains null channels and tests excess and deficit with family correction' (
            $report -and $report.Contains('Bonferroni per-test alpha 0.0125') -and
            $report.Contains('Prediction-deficit p 0.00123136 | family-adjusted p 0.00492544') -and
            $report.Contains('MINIMUM SIGNAL PREDICTION REJECTED') -and $report.Contains('Observed on/off 0/0') -and
            $report.Contains('A | SIMULATION') -and $report.Contains('B | SIMULATION') -and
            $report.Contains('confirmation NOT ESTABLISHED')
        )
        Check 'A completed replication cannot replace the protocol or rerun on different counts' (
            -not (FindByName $CT::Button 'Test independent replication').Current.IsEnabled -and
            -not (FindByName $CT::Edit 'Replication observations path').Current.IsEnabled -and
            -not (FindByName $CT::Button 'Freeze replication protocol').Current.IsEnabled
        )
        Go 'Dashboard'
        Check 'Dashboard retains independent replication status without changing the workspace hypothesis' (
            ((Texts) -join ' ').Contains('Independent replication: Completed') -and
            -not ((Texts) -join ' ').Contains('Hypothesis confirmed')
        )
        Go 'Results'
        Check 'Results retains the full replication report and its synthetic provenance' (
            ((Texts) -join ' ').Contains('MINIMUM SIGNAL PREDICTION REJECTED') -and
            ((Texts) -join ' ').Contains('Synthetic counts')
        )
        Go 'Statistical Analysis'
        $expander = (FindAnyByName 'Independent replication protocol').GetCurrentPattern(
            [System.Windows.Automation.ExpandCollapsePattern]::Pattern)
        $expander.Expand()
        Check 'Frozen prediction and completed result survive navigation' (
            ((Read-Text 'Replication report') -replace '\r\n?', "`n") -eq $report -and
            -not (FindByName $CT::Button 'Test independent replication').Current.IsEnabled
        )
        [void](Press 'Export replication report')
        Save-DialogFile $reportPath
        $exported = WaitFor {
            $text = Read-ReadyFile $reportPath
            if ($text -and $text.Contains('VERDICT:')) { return ($text -replace '\r\n?', "`n") }
        }
        Check 'Replication export preserves the exact report with prediction and observation snapshots' (
            $exported -eq $report -and $exported.Contains('FROZEN PLAN JSON') -and
            $exported.Contains('OBSERVATION SNAPSHOT JSON')
        )
    }
    finally {
        foreach ($path in @($planPath, $dataPath, $frozenPath, $reportPath)) {
            if (Test-Path -LiteralPath $path) { Remove-Item -LiteralPath $path }
        }
    }
}

function Test-DiscoveryPlanning {
    Go 'Dashboard'
    $opened = Press 'Plan discovery sensitivity'
    $ready = WaitFor { (PageTitle) -eq 'Experiment Designer' }
    Check 'Dashboard opens prospective discovery planning' ($opened -and $ready)
    $ancestor = FindByName $CT::Button 'Evaluate discovery power'
    $pageScroll = $null
    while ($ancestor) {
        $pattern = $null
        if ($ancestor.TryGetCurrentPattern([System.Windows.Automation.ScrollPattern]::Pattern, [ref]$pattern) -and
            $pattern.Current.VerticallyScrollable) {
            $pageScroll = $pattern
            break
        }
        $ancestor = [System.Windows.Automation.TreeWalker]::ControlViewWalker.GetParent($ancestor)
    }
    if (-not $pageScroll) { throw 'Experiment page scroll pattern is unavailable.' }
    [void](Press 'Evaluate discovery power')
    Check 'Power study requires a selected candidate rather than default experimental rates' (
        (Texts) -contains 'Select a candidate first.' -and (Read-Text 'Discovery power report') -eq ''
    )
    $pageScroll.SetScrollPercent(-1, 0)
    Start-Sleep -Milliseconds 300
    Set-Text 'Isotope label' 'Power test isotope'
    Set-Text 'Transition label' 'Power test transition'
    Set-Text 'Prediction basis' 'Synthetic UI fixture, not experimental data'
    Set-Number 'Beam energy' '10'
    Set-Number 'Detector resolution' '0.2'
    Set-Number 'Angular acceptance' '0.5'
    Set-Number 'Incident event count' '5'
    Set-Number 'H0 predicted yield' '2'
    Set-Number 'H1 predicted yield' '4'
    if (-not (Press 'Add experiment candidate')) { throw 'Add experiment candidate is unavailable.' }
    $candidate = WaitFor {
        $list = FindAnyByName 'Experiment candidate list'
        if ($list) { $list.FindFirst($TS::Descendants, (Cond $AE::ControlTypeProperty $CT::ListItem)) }
    }
    if (-not $candidate -or -not (Select-Item $candidate)) {
        throw "Could not select the power-study candidate. Page text: $((Texts) -join ' | ')"
    }
    Set-Number 'Maximum event count constraint' '40'
    $pageScroll.SetScrollPercent(-1, 100)
    Start-Sleep -Milliseconds 300
    Set-Number 'Discovery alpha' '0.05'
    Set-Number 'Discovery target power' '0.9'
    Set-Number 'Discovery background stress' '50'
    Set-Number 'Control-region target relative error' '0.1'
    Set-Number 'Control-region background yield' '1'
    Set-Number 'Control-region transfer factor' '2'
    Set-Number 'Control-region transfer upper margin' '20'
    [void](Press 'Evaluate discovery power')
    $report = WaitFor {
        $value = Read-Text 'Discovery power report'
        if ($value.StartsWith('PROSPECTIVE DISCOVERY POWER')) { return ($value -replace '\r\n?', "`n") }
    }
    Check 'Power report computes a discrete threshold and capped exposure grid from the selected inputs' (
        $report -and $report.Contains('5 | 5 | 5 | 10 | 0.031828057') -and
        $report.Contains('Exposure cap 40 incident events.') -and
        $report.Contains('estimated incident events needed 200') -and
        $report.Contains('1x the candidate H0 yield') -and
        $report.Contains('on/off false alarm | on/off power') -and
        $report.Contains('using upper transfer 2.4 (+20% hard bound') -and
        $report.Contains('2.5 | 63.245553% | 0.0057341089 | 0.086587456 | WARNING') -and
        [regex]::Matches($report, '(?m)^(5|10|20|40) \|').Count -eq 4 -and
        -not $report.Contains("`n80 |")
    ) (($report -split "`n" | Where-Object { $_ -match '^(5|20) \|' }) -join ' ; ')
    Check 'Power report warns about misspecified background and avoids claiming discovery' (
        $report -and $report.Contains('WARNING: stressed false alarm exceeds alpha') -and
        $report.Contains('not a minimum-exposure guarantee') -and
        $report.Contains('Synthetic UI fixture, not experimental data') -and
        $report.Contains('More exposure cannot repair a wrong background model.')
    )
    Set-Number 'Control-region background yield' '0'
    [void](Press 'Evaluate discovery power')
    Check 'Invalid control-region inputs clear the prior report and expose an error' (
        (Read-Text 'Discovery power report') -eq '' -and
        (Texts) -contains 'Supply both control yield (0 to 1e12, excluding zero) and a positive signal/control transfer. Their derived rates and exposure must be representable.'
    )
    Set-Number 'Control-region background yield' '1'
    Set-Number 'Discovery alpha' '1'
    [void](Press 'Evaluate discovery power')
    Check 'Invalid power settings clear the prior report and expose an error' (
        (Read-Text 'Discovery power report') -eq '' -and
        (Texts) -contains 'Use finite probabilities strictly between 0 and 1 for alpha, target power and control precision, and background stress from 0 to 100 percent.'
    )
    Set-Number 'Discovery alpha' '0.05'
    $pageScroll.SetScrollPercent(-1, 0)
    Start-Sleep -Milliseconds 300
    Set-Number 'Maximum beam energy constraint' '5'
    $pageScroll.SetScrollPercent(-1, 100)
    Start-Sleep -Milliseconds 300
    [void](Press 'Evaluate discovery power')
    Check 'Power study respects the same candidate constraints as ranking' (
        (Read-Text 'Discovery power report') -eq '' -and
        (Texts) -contains 'No candidate satisfies the configured experiment constraints.'
    )
    $pageScroll.SetScrollPercent(-1, 0)
    Start-Sleep -Milliseconds 300
    [void](Press 'Clear experiment candidates')
}

$researchExportPath = Join-Path $env:TEMP ("x17-research-smoke-{0}.txt" -f [Guid]::NewGuid().ToString('N'))
$nuclearFixturePath = Join-Path $env:TEMP ("x17-étude-smoke-{0}.json" -f [Guid]::NewGuid().ToString('N'))
$dataExportPath = Join-Path $env:TEMP ("x17-data-smoke-{0}.json" -f [Guid]::NewGuid().ToString('N'))
$figureExportPath = Join-Path $env:TEMP ("x17-figure-smoke-{0}.svg" -f [Guid]::NewGuid().ToString('N'))
$catalogueExportPath = Join-Path $env:TEMP ("x17-evidence-smoke-{0}.json" -f [Guid]::NewGuid().ToString('N'))
$jointFixturePath = Join-Path $env:TEMP ("x17-joint-étude-smoke-{0}.json" -f [Guid]::NewGuid().ToString('N'))
$jointExportPath = Join-Path $env:TEMP ("x17-joint-report-smoke-{0}.txt" -f [Guid]::NewGuid().ToString('N'))
$process = Start-Process -FilePath $exe -WorkingDirectory $env:TEMP -PassThru
try {
    $deadline = (Get-Date).AddSeconds(30)
    while ($process.MainWindowHandle -eq 0 -and (Get-Date) -lt $deadline) { Start-Sleep -Milliseconds 300; $process.Refresh() }
    Start-Sleep -Seconds 2
    $process.Refresh()
    Check 'Main window opens' ($process.MainWindowHandle -ne 0 -and -not $process.HasExited) "PID $($process.Id)"
    if ($process.MainWindowHandle -eq 0) { throw 'No main window.' }
    Check 'Window title' ($process.MainWindowTitle -eq 'X17 Force Lab') "'$($process.MainWindowTitle)'"
    $script:window = $AE::FromHandle($process.MainWindowHandle)

    if ($ReplicationOnly) { Test-IndependentReplication }
    elseif ($ResponseOnly) { Test-ResponseSpectra }
    elseif ($DiscoveryOnly) { Test-DiscoveryPlanning }
    else {
    if (-not $ResearchOnly) {
    # Navigation: every page opens and shows its own title.
    $names = @($script:window.FindAll($TS::Descendants, (Cond $AE::ControlTypeProperty $CT::ListItem)) | ForEach-Object { $_.Current.Name })
    Check 'Navigation lists 13 pages' ($names.Count -eq 13) "$($names.Count) items"
    foreach ($name in $names) {
        Go $name
        $process.Refresh()
        $failed = Texts | Where-Object { $_ -like 'Could not open page*' }
        Check "Navigate to '$name'" (-not $process.HasExited -and (PageTitle) -eq $name -and -not $failed) "title '$(PageTitle)'"
    }

    Go 'Results'
    $saveProject = FindByName $CT::Button 'Save X17 project'
    $openProject = FindByName $CT::Button 'Open X17 project'
    $manifestExport = FindByName $CT::Button 'Export simulation manifest'
    Check 'Results offers project save/open and report exports' (
        $saveProject -and $saveProject.Current.IsEnabled -and
        $openProject -and $openProject.Current.IsEnabled -and
        (FindByName $CT::Button 'Export report JSON').Current.IsEnabled -and
        (FindByName $CT::Button 'Export report CSV').Current.IsEnabled
    )
    Check 'Manifest export is disabled until a simulation exists' (
        $manifestExport -and -not $manifestExport.Current.IsEnabled
    )
    Check 'Unrun report keeps fit and significance unavailable' (
        ((Texts) -contains 'Not run.') -and ((Texts) -contains 'Not calculated.')
    )

    Go 'Nuclear Atlas'
    Check 'Nuclear Atlas discloses its empty, no-fabricated-data state' (
        (Texts) -contains 'No transition values are bundled. Import a versioned JSON dataset that provides its provenance and source citation.'
    )
    $datasetPath = Join-Path $env:TEMP ("x17-missing-nuclear-dataset-{0}.json" -f [Guid]::NewGuid().ToString('N'))
    Set-Text 'Nuclear dataset JSON path' $datasetPath
    $loadDataset = FindByName $CT::Button 'Load nuclear dataset'
    if ($loadDataset) {
        ($loadDataset.GetCurrentPattern([System.Windows.Automation.InvokePattern]::Pattern)).Invoke()
    }
    Check 'Nuclear Atlas reports an unavailable input file' (
        $loadDataset -and (Texts) -contains 'Unable to open the nuclear data file.'
    )

    # Dashboard defaults.
    Go 'Dashboard'
    $mass = TextsAfter 'X17 Mass' 2
    $range = TextsAfter 'Interaction Range' 2
    Check 'Dashboard default mass is HYPOTHETICAL 16.9 MeV/c²' ($mass[0] -eq '16.9 MeV/c²' -and $mass[1] -eq 'HYPOTHETICAL') ($mass -join ' | ')
    Check 'Dashboard range is COMPUTED 11.68 fm' ($range[0] -eq '11.68 fm' -and $range[1] -eq 'COMPUTED') ($range -join ' | ')
    $fit = TextsAfter 'Fit Status' 1
    Check 'Dashboard reports no fit' ($fit[0] -eq 'Not run') ($fit -join ' | ')

    # X17 Explorer -> controller -> Dashboard.
    Go 'X17 Explorer'
    $rangeLabel = 'Interaction range λ = ħc / (m c²)'
    Set-Number 'X17 mass in MeV per c squared' '17'
    $preview = TextsAfter $rangeLabel 2
    Check 'Explorer live preview for 17 MeV/c²' ($preview[0] -eq '11.61 fm' -and $preview[1] -eq 'COMPUTED') ($preview -join ' | ')
    Set-Number 'Electron coupling' '0.0008'
    $apply = FindByName $CT::Button 'Apply parameters'
    Check 'Apply enabled after a valid change' $apply.Current.IsEnabled
    ($apply.GetCurrentPattern([System.Windows.Automation.InvokePattern]::Pattern)).Invoke()
    Start-Sleep -Milliseconds 300
    $consistency = Texts | Where-Object { $_ -like 'Overall:*' } | Select-Object -First 1
    Check 'Explorer consistency panel grades the applied hypothesis without inventing inputs' (
        $consistency -like 'Overall: Valid*4 valid, 0 warning, 0 invalid, 5 not evaluated' -and
        ((Texts) -contains 'Four-momentum conservation') -and
        ((Texts) -contains 'No simulated events are available.')
    ) $consistency

    Set-Number 'X17 mass in MeV per c squared' '-5'
    $preview = TextsAfter $rangeLabel 2
    Check 'Invalid mass disables Apply' (-not (FindByName $CT::Button 'Apply parameters').Current.IsEnabled)
    Check 'Invalid mass: no computed range' ($preview[0] -eq 'Mass must be strictly positive.' -and $preview[1] -ne 'COMPUTED') ($preview -join ' | ')
    Set-Number 'X17 mass in MeV per c squared' '17'

    Go 'Dashboard'
    $mass = TextsAfter 'X17 Mass' 2
    $range = TextsAfter 'Interaction Range' 2
    $electron = TextsAfter 'Electron Coupling' 2
    Check 'Dashboard shows applied mass' ($mass[0] -eq '17 MeV/c²' -and $mass[1] -eq 'HYPOTHETICAL') ($mass -join ' | ')
    Check 'Dashboard shows recomputed range' ($range[0] -eq '11.61 fm') ($range -join ' | ')
    Check 'Dashboard shows applied coupling' ($electron[0] -eq '0.0008' -and $electron[1] -eq 'HYPOTHETICAL') ($electron -join ' | ')

    # IPC is an explicitly approximate, parametric prototype.
    Go 'IPC / Standard Model'
    Check 'IPC page prominently identifies the approximate model' ((Texts) -contains 'Approximate model')
    $ipcCalculate = FindByName $CT::Button 'Calculate approximate IPC spectrum'
    if ($ipcCalculate) {
        ($ipcCalculate.GetCurrentPattern([System.Windows.Automation.InvokePattern]::Pattern)).Invoke()
    }
    $ipcDeadline = (Get-Date).AddSeconds(10)
    while ((Texts | Where-Object { $_ -like '*Relative yield:*' }).Count -eq 0 -and
           (Get-Date) -lt $ipcDeadline -and -not $process.HasExited) {
        Start-Sleep -Milliseconds 100
    }
    $ipcSummary = @(Texts | Where-Object { $_ -like '*Relative yield:*' })
    $ipcState = (Texts) -join ' | '
    Check 'IPC page produces a THEORY-labelled pair spectrum' (
        $ipcCalculate -and $ipcSummary.Count -gt 0 -and $ipcSummary[0] -like '*THEORY*Approximate model*' -and
        ((Texts) -contains 'Pair invariant mass (MeV/c²)')
    ) $ipcState
    Set-Number 'Detector acceptance' '0.5'
    if ($ipcCalculate) {
        ($ipcCalculate.GetCurrentPattern([System.Windows.Automation.InvokePattern]::Pattern)).Invoke()
    }
    Start-Sleep -Milliseconds 300
    $ipcSummary = @(Texts | Where-Object { $_ -like '*Relative yield:*' })
    Check 'IPC applies the configured detector acceptance' (
        $ipcSummary.Count -gt 0 -and $ipcSummary[0] -like '*0.5 acceptance*'
    ) ($ipcSummary -join ' | ')
    Set-Number 'Transition energy' '1'
    if ($ipcCalculate) {
        ($ipcCalculate.GetCurrentPattern([System.Windows.Automation.InvokePattern]::Pattern)).Invoke()
    }
    Start-Sleep -Milliseconds 200
    Check 'IPC reports below-threshold transitions without a result' (
        (Texts) -contains 'Transition energy must exceed the electron-pair threshold.'
    )
    Set-Number 'Transition energy' '17'
    Go 'Dashboard'

    Go 'Data Explorer'
    $dataRecords = Read-Text 'Data Explorer records'
    Check 'Data Explorer exposes the sourced published records instead of a placeholder' (
        $dataRecords -like '*1504.01527v1*1910.10459v1*2209.10795v2*' -and
        (FindByName $CT::Button 'Export displayed dataset').Current.IsEnabled
    )
    $datasetChoice = FindByName $CT::ComboBox 'Data Explorer dataset'
    $datasetChoice.SetFocus()
    [System.Windows.Forms.SendKeys]::SendWait('{HOME}{DOWN}')
    $emptyNuclear = WaitFor { @(Texts | Where-Object { $_ -like 'No nuclear dataset loaded. Import one in Nuclear Atlas.*' }).Count -gt 0 }
    Check 'Data Explorer keeps missing imported datasets empty' (
        $emptyNuclear -and -not (FindByName $CT::Button 'Export displayed dataset').Current.IsEnabled
    )
    [System.IO.File]::WriteAllText($nuclearFixturePath, @'
{"formatVersion":"1.0","dataset":{"name":"UI test fixture - not experimental data","version":"fixture-1","provenance":"USER INPUT","source":"Synthetic smoke fixture, no real transition measurement"},"transitions":[{"isotope":"2H","protonNumber":1,"neutronNumber":1,"excitationEnergy":{"value":null,"unit":"MeV","uncertainty":null},"initialSpinParity":null,"finalSpinParity":null,"transitionType":null}]}
'@)
    [void](Press 'Open nuclear data import')
    $null = WaitFor { (PageTitle) -eq 'Nuclear Atlas' }
    Set-Text 'Nuclear dataset JSON path' $nuclearFixturePath
    [void](Press 'Load nuclear dataset')
    $loadedNuclear = WaitFor { @(Texts | Where-Object { $_ -like 'UI test fixture - not experimental data | dataset version fixture-1 | 1 transitions' }).Count -gt 0 }
    Check 'Nuclear import accepts Unicode paths without inventing unknown values' (
        $loadedNuclear -and @(Texts | Where-Object { $_ -like '2H | Z=1 N=1 | Excitation energy: Not provided*' }).Count -eq 1
    ) ((Texts | Where-Object { $_ -like '*fixture-1*' -or $_ -like '*field*' -or $_ -like '*Unable to*' }) -join ' | ')
    Go 'Data Explorer'
    $datasetChoice = FindByName $CT::ComboBox 'Data Explorer dataset'
    $datasetChoice.SetFocus()
    [System.Windows.Forms.SendKeys]::SendWait('{HOME}{DOWN}')
    $null = WaitFor { (Read-Text 'Data Explorer records') -like '*2H*Not provided*' }
    [void](Press 'Export displayed dataset')
    Save-DialogFile $dataExportPath
    $dataSaved = WaitFor { Read-ReadyFile $dataExportPath }
    $dataJson = if ($dataSaved) { $dataSaved | ConvertFrom-Json } else { $null }
    Check 'Data Explorer exports only the displayed records with metadata and missing values' (
        $dataJson -and $dataJson.provenance -eq 'USER INPUT' -and $dataJson.totalRecords -eq 1 -and
        $dataJson.exportedRecords -eq 1 -and $dataJson.rows[0][3] -eq 'Not provided' -and
        $dataJson.source -eq 'Synthetic smoke fixture, no real transition measurement'
    )
    }
    Go 'Data Explorer'
    $datasetChoice = FindByName $CT::ComboBox 'Data Explorer dataset'
    $datasetChoice.SetFocus()
    [System.Windows.Forms.SendKeys]::SendWait('{END}')
    $catalogueShown = WaitFor { (Read-Text 'Data Explorer records') -like '*2205.07744v1-450*MEG II*PADME*FASER*2102.01127v2*' }
    Check 'Offline catalogue exposes numerical records, null results and theoretical alternatives' ([bool]$catalogueShown)
    [void](Press 'Export bundled evidence')
    Save-DialogFile $catalogueExportPath
    $catalogueSaved = WaitFor { Read-ReadyFile $catalogueExportPath }
    $catalogue = if ($catalogueSaved) { $catalogueSaved | ConvertFrom-Json } else { $null }
    $gdr = @($catalogue.records | Where-Object { $_.id -eq '2308.06473v1' })
    $padme = @($catalogue.records | Where-Object { $_.id -eq '2505.24797v2' })
    Check 'Full evidence export preserves all numerical records and unknown uncertainties' (
        $catalogue -and $catalogue.records.Count -eq 17 -and $catalogue.exhaustive -eq $false -and
        $gdr.Count -eq 1 -and $null -eq $gdr[0].mass.systematic -and
        $padme.Count -eq 1 -and $null -eq $padme[0].mass -and
        @($padme[0].values | Where-Object { $_.name -eq 'global_p' -and $_.value -eq 0.039 }).Count -eq 1 -and
        @($catalogue.records | Where-Object { $_.rawEventsBundled -ne $false -or -not $_.source }).Count -eq 0
    )
    # Published mass compatibility is separate from illustrative Poisson inputs and cannot establish X17.
    Go 'Dashboard'
    if (-not (WaitFor { FindByName $CT::Button 'Run all bundled analyses' })) { throw 'Dashboard actions did not load.' }
    $researchStarted = Press 'Run all bundled analyses'
    $reportPageOpened = WaitFor { (PageTitle) -eq 'Statistical Analysis' }
    Check 'Dashboard opens the research report page in one click' ($researchStarted -and $reportPageOpened)
    $sourceText = Texts | Where-Object { $_ -like '*Be-8 | 16.70*https://arxiv.org/abs/1504.01527v1*' } | Select-Object -First 1
    Check 'Research shows published masses, pinned sources and NA64 counter-evidence' (
        $sourceText -and $sourceText -like '*He-4 | 16.84*1910.10459v1*C-12 | 17.03*2209.10795v2*' -and
        $sourceText -like '*NA64*1912.11389v2*NOT included in the mass fit*No discovery p-value*' -and
        (Texts) -contains 'Compatibility research, not a proof of X17'
    )
    $researchSummary = WaitFor { Texts | Where-Object { $_ -like 'Recursive research: CONVERGED |*NOT A DISCOVERY.' } | Select-Object -First 1 } 180000
    $researchReport = Read-Text 'Recursive research report'
    $researchExport = FindByName $CT::Button 'Export research report'
    Check 'Recursive research refines published masses and executes all checks in the app' (
        $researchStarted -and $researchSummary -and $researchSummary -like '*6 sensitivity checks*5 / 5 PASS*' -and
        $researchReport -like '*Analytic cross-check: PASS*Correlation sensitivity rho = 1.0*Leave-one-out: omit 2209.10795v2*' -and
        $researchReport -like '*PASS EnergyMomentumConservation*PASS KnownLimitTests*' -and
        $researchExport -and $researchExport.Current.IsEnabled
    ) $researchSummary
    Check 'Research separates executed software checks from blocked experimental analyses' (
        $researchReport.Contains('5 physics checks executed: 5 PASS, 0 WARNING, 0 FAIL') -and
        $researchReport.Contains('Blocked experimental analyses are not skipped software tests') -and
        @([regex]::Matches(($researchReport -replace '\r\n?', "`n"), '(?m)^EXPERIMENTAL DATA REQUIRED - ')).Count -eq 4
    )
    Check 'Dashboard report distinguishes correlated mass differences and conditional lifetime scales' (
        $researchReport.StartsWith('RESEARCH COVERAGE') -and
        $researchReport.Contains('EXPERIMENTAL DATA REQUIRED - A fifth force') -and
        $researchReport.Contains('PAIRWISE MASS DIFFERENCES') -and
        $researchReport.Contains('He-4 (1910.10459v1) - C-12 (2209.10795v2): -0.19') -and
        $researchReport.Contains('CONDITIONAL LIFETIME INTERPRETATION | 2612.11335v1') -and
        $researchReport.Contains('proper decay length c*tau = 1.46898 mm') -and
        $researchReport.Contains('neither the lab flight distance nor the Yukawa force range') -and
        @([regex]::Matches($researchReport, '\|g_e\| ceiling [0-9]')).Count -eq 4
    )
    $auditText = ($researchReport -split 'ALL FAMILY SCENARIOS')[0]
    Check 'Dashboard research compares published FASER controls and reproduces the rounded count result' (
        $researchReport.Contains('FASER PHOTONIC COUNTING REFERENCE') -and
        $researchReport.Contains('Magnet | 34 | 43.6 +/- 18.3 | -9.6') -and
        $researchReport.Contains('sqrt(q0) 0.6118') -and $researchReport.Contains('https://arxiv.org/html/2410.10363v1')
    )
    Check 'Extended research audits every bundled record and reports every family and benchmark scenario' (
        @(Texts | Where-Object { $_ -like 'Bundled evidence: 17 records audited | 36 family/correlation fits | 2 benchmark sweeps of 121 couplings.*' }).Count -eq 1 -and
        @($catalogue.records | Where-Object { -not $auditText.Contains($_.id) }).Count -eq 0 -and
        $researchReport.Contains('NOT FITTED: systematic uncertainty not provided') -and
        $researchReport.Contains('EXCLUDED UNDER ASSUMPTIONS') -and
        $researchReport.Contains('NOT COVERED - NO CONCLUSION') -and
        $researchReport.Contains('X17 / fifth-force confirmation NOT ESTABLISHED')
    ) ((Texts | Where-Object { $_ -like 'Bundled evidence:*' -or $_ -eq 'Evidence exploration summary' }) -join ' | ')
    [void](Press 'Export research report')
    Save-DialogFile $researchExportPath
    $savedResearch = WaitFor {
        $content = Read-ReadyFile $researchExportPath
        if ($content -and ($content -replace '\r\n?', "`n") -ceq ($researchReport -replace '\r\n?', "`n")) { return $content }
        return $null
    } 20000
    Check 'Research report export preserves sources, tests and recursive trace' (
        $savedResearch -and
        ($savedResearch -replace '\r\n?', "`n") -ceq ($researchReport -replace '\r\n?', "`n")
    ) "File exists: $(Test-Path -LiteralPath $researchExportPath); UI characters: $($researchReport.Length); file characters: $($savedResearch.Length)"
    Go 'Dashboard'
    Check 'Dashboard shows independent research status without declaring a discovery' (
        @(Texts | Where-Object { $_ -like '*Published-mass research: Completed*' }).Count -eq 1
    )
    Go 'Results'
    $resultsReady = WaitFor { (PageTitle) -eq 'Results' }
    $researchVisible = WaitFor {
        @(Texts | Where-Object { $_ -like 'Completed | STATISTICAL RESULT from PUBLISHED PARAMETER*PASS KnownLimitTests*FASER PHOTONIC COUNTING REFERENCE*' }).Count -eq 1
    }
    Check 'Results includes the completed research and its actual tests' ($resultsReady -and $researchVisible) "Page: $(PageTitle)"
    $previousClipboardData = [System.Windows.Forms.Clipboard]::GetDataObject()
    try {
        $copyPressed = Press 'Copy scientific summary'
        $summaryCopied = WaitFor { [System.Windows.Forms.Clipboard]::ContainsText() -and [System.Windows.Forms.Clipboard]::GetText().Contains('Published-mass research: Completed') }
        Check 'Results copies the scientific summary including research provenance' ($copyPressed -and $summaryCopied)
    } finally {
        if ($previousClipboardData) { [System.Windows.Forms.Clipboard]::SetDataObject($previousClipboardData, $true) }
        else { [System.Windows.Forms.Clipboard]::Clear() }
    }
    Go 'Statistical Analysis'
    $panel = WaitFor { FindAnyByName 'Observed on-off analysis' }
    if (-not $panel) { throw 'Observed on/off panel not found.' }
    $pattern = $panel.GetCurrentPattern([System.Windows.Automation.ExpandCollapsePattern]::Pattern)
    $pattern.Expand()
    Set-Number 'Observed on count' '6'
    Set-Number 'Observed off count' '2'
    Set-Number 'Observed on-off transfer' '0.5'
    Set-Number 'Observed transfer margin' '20'
    [void](Press 'Test observed excess')
    Check 'Observed on/off result uses both counts and the upper transfer' ([bool](WaitFor {
        (Read-Text 'Observed on-off result').Contains('p (nominal): 0.019661637 | p at upper transfer: 0.036021531')
    }))
    Set-Number 'Observed off count' '1.5'
    [void](Press 'Test observed excess')
    Check 'Fractional observed control count clears the result' ([bool](WaitFor {
        (Read-Text 'Observed on-off result') -eq '' -and
        (Texts) -contains 'Observed counts must be exact, non-negative integers in range.'
    }))
    $pattern.Collapse()
    Set-Number 'Evidence coupling points' '2.5'
    [void](Press 'Run recursive research and tests')
    $invalidGrid = WaitFor { (Texts) -contains 'Use 1e-8 <= minimum epsilon_e < maximum epsilon_e <= 1, and 2 to 1001 integer coupling points.' }
    Check 'Evidence exploration rejects fractional grids without keeping stale conclusions' (
        $invalidGrid -and (Read-Text 'Recursive research report') -eq '' -and
        -not (FindByName $CT::Button 'Export research report').Current.IsEnabled
    )
    Set-Number 'Evidence coupling points' '5'
    Set-Number 'Evidence minimum coupling' '0.01'
    Set-Number 'Evidence maximum coupling' '0.1'
    [void](Press 'Run recursive research and tests')
    $outsideGrid = WaitFor {
        @(Texts | Where-Object { $_ -like 'Bundled evidence: 17 records audited | 36 family/correlation fits | 2 benchmark sweeps of 5 couplings.*' }).Count -eq 1
    } 180000
    $outsideReport = Read-Text 'Recursive research report'
    Check 'Uncovered coupling grid remains undecided rather than confirming a fifth force' (
        $outsideGrid -and ([regex]::Matches($outsideReport, '0 / 5 points excluded UNDER THESE ASSUMPTIONS ONLY').Count -eq 2) -and
        -not $outsideReport.Contains('EXCLUDED UNDER ASSUMPTIONS') -and
        $outsideReport.Contains('NOT COVERED - NO CONCLUSION') -and
        $outsideReport.Contains('confirmation NOT ESTABLISHED')
    )
    Set-Number 'Evidence minimum coupling' '0.00001'
    Set-Number 'Evidence maximum coupling' '0.01'
    Set-Number 'Evidence coupling points' '121'
    Set-Number 'Research depth limit' '1'
    [void](Press 'Run recursive research and tests')
    $depthLimited = WaitFor { Texts | Where-Object { $_ -like 'Recursive research: DEPTH LIMIT*' } | Select-Object -First 1 } 180000
    Check 'Recursive research stops at its depth limit without claiming convergence' (
        $depthLimited -and (Read-Text 'Recursive research report') -like '*NOT CALIBRATED (boundary or depth limit)*'
    ) $depthLimited
    Set-Number 'Research depth limit' '64'
    Set-Number 'Research minimum mass' '18'
    [void](Press 'Run recursive research and tests')
    $boundaryLimited = WaitFor { Texts | Where-Object { $_ -like 'Recursive research: CONVERGED / BOUNDARY WARNING*' } | Select-Object -First 1 } 180000
    Check 'Research warns about an out-of-range best mass and suppresses calibrated p-values' (
        $boundaryLimited -and (Read-Text 'Recursive research report') -like '*NOT CALIBRATED (boundary or depth limit)*'
    ) $boundaryLimited
    Set-Number 'Research minimum mass' '20'
    [void](Press 'Run recursive research and tests')
    $invalidResearch = WaitFor { (Texts) -contains 'No research result published.' }
    Check 'Research rejects an inverted range and clears stale results' (
        $invalidResearch -and (Read-Text 'Recursive research report') -eq '' -and
        -not (FindByName $CT::Button 'Export research report').Current.IsEnabled -and
        @(Texts | Where-Object { $_ -like 'Use 1 <= minimum < maximum <= 1000 MeV/c^2*' }).Count -gt 0
    )
    Set-Number 'Research minimum mass' '15'

    # This fixture is explicitly synthetic; it checks the workflow, never experimental confirmation.
    $jointFixture = @{
        formatVersion = '1.0'
        independence = @{ disjointSamples = $true; independentSystematics = $true; basis = 'Separate synthetic smoke channels' }
        datasets = @(
            foreach ($id in @('smoke-A', 'smoke-B')) {
                @{
                    id = $id; sampleId = $id; source = 'Synthetic UI fixture; not a measurement'; version = 'test-1'
                    provenance = 'SIMULATION'; modelBasis = 'Planted Gaussian-like peak over fixed flat background'
                    metadata = @{ purpose = 'UI test only' }; massUnit = 'MeV/c^2'; countsKind = 'unweighted-integer'
                    binEdges = @(14, 15, 16, 17, 18, 19, 20); counts = @(10, 10, 40, 40, 10, 10)
                    model = @{
                        peakResolution = 0.4; referenceOpeningAngleDegrees = 140
                        expectedSignal = 60; expectedBackground = 60; backgroundSlope = 0
                        relativeUncertainty = @(0, 0, 0, 0, 0)
                    }
                }
            }
        )
    }
    [System.IO.File]::WriteAllText($jointFixturePath, ($jointFixture | ConvertTo-Json -Depth 8))
    Set-Text 'Joint fit JSON path' $jointFixturePath
    Set-Number 'Joint fit minimum mass' '16'
    Set-Number 'Joint fit maximum mass' '18'
    Set-Number 'Joint fit mass points' '5'
    Set-Number 'Joint fit toys' '8'
    [void](Press 'Run joint spectrum search')
    $jointDone = WaitFor {
        Texts | Where-Object { $_ -like 'Joint spectrum search: COMPLETED | 2 datasets | 5 mass points | best grid mass 17 *NOT A CONFIRMATION.' } |
            Select-Object -First 1
    } 60000
    $jointReport = Read-Text 'Joint spectrum report'
    Check 'Joint search imports Unicode paths and profiles a common mass without promoting simulated evidence' (
        $jointDone -and $jointReport.Contains('SIMULATION') -and $jointReport.Contains('INPUT SNAPSHOT') -and
        $jointReport.Contains('Synthetic UI fixture; not a measurement') -and
        $jointReport.Contains('Exact one-sided 95% binomial upper bound') -and
        $jointReport.Contains('confirmation NOT ESTABLISHED')
    ) $jointDone
    [void](Press 'Export joint spectrum report')
    Save-DialogFile $jointExportPath
    $jointSaved = WaitFor {
        $text = Read-ReadyFile $jointExportPath
        if ($text -and ($text -replace '\r\n?', "`n") -ceq ($jointReport -replace '\r\n?', "`n")) { return $text }
        return $null
    } 20000
    Check 'Joint report export preserves counts, uncertainties, metadata and null maxima' ([bool]$jointSaved)
    Go 'Results'
    Check 'Results retains the independent joint search and its scientific limitations' (
        @(Texts | Where-Object { $_ -like 'Completed | STATISTICAL RESULT; declared input provenance*JOINT BINNED SPECTRUM SEARCH*NOT ESTABLISHED*' }).Count -eq 1
    )
    Go 'Statistical Analysis'
    Check 'Joint report survives navigation without needing a rerun' ((Read-Text 'Joint spectrum report') -eq $jointReport)
    Set-Text 'Joint fit JSON path' $jointFixturePath
    Set-Number 'Joint fit minimum mass' '16'
    Set-Number 'Joint fit maximum mass' '18'
    Set-Number 'Joint fit mass points' '5'
    Set-Number 'Joint fit toys' '8'
    $jointFixture.datasets[1].sampleId = 'smoke-A'
    [System.IO.File]::WriteAllText($jointFixturePath, ($jointFixture | ConvertTo-Json -Depth 8))
    [void](Press 'Run joint spectrum search')
    $duplicateRejected = WaitFor { (Texts) -contains 'Duplicate dataset id or sampleId: overlapping samples must not be counted twice.' }
    Check 'Joint search rejects overlapping samples and clears stale report and export' (
        $duplicateRejected -and (Read-Text 'Joint spectrum report') -eq '' -and
        -not (FindByName $CT::Button 'Export joint spectrum report').Current.IsEnabled
    )
    $jointFixture.datasets[1].sampleId = 'smoke-B'
    [System.IO.File]::WriteAllText($jointFixturePath, ($jointFixture | ConvertTo-Json -Depth 8))
    Set-Number 'Joint fit mass points' '101'
    Set-Number 'Joint fit toys' '500'
    [void](Press 'Run joint spectrum search')
    $cancelReady = WaitFor { (FindByName $CT::Button 'Cancel joint spectrum search').Current.IsEnabled }
    if ($cancelReady) { [void](Press 'Cancel joint spectrum search') }
    $jointCancelled = WaitFor { (Texts) -contains 'Joint fit cancelled; no partial result published.' } 60000
    Check 'Joint search cancels its bounded calibration without publishing a partial conclusion' (
        $cancelReady -and $jointCancelled -and (Read-Text 'Joint spectrum report') -eq '' -and
        -not (FindByName $CT::Button 'Export joint spectrum report').Current.IsEnabled
    )

    if (-not $ResearchOnly) {
    Check 'Statistics page discloses illustrative inputs and local-test limits' (
        (Texts) -contains 'Illustrative, single-bin analysis'
    )
    $statisticsEvaluate = FindByName $CT::Button 'Evaluate Poisson hypotheses'
    if ($statisticsEvaluate) {
        ($statisticsEvaluate.GetCurrentPattern([System.Windows.Automation.InvokePattern]::Pattern)).Invoke()
    }
    $statisticsDeadline = (Get-Date).AddSeconds(10)
    while ((Texts | Where-Object { $_ -like '*Exact one-sided local p-value*' }).Count -eq 0 -and
           (Get-Date) -lt $statisticsDeadline -and -not $process.HasExited) {
        Start-Sleep -Milliseconds 100
    }
    $statisticsDetails = @(Texts | Where-Object { $_ -like '*Exact one-sided local p-value*' })
    Check 'Statistics page reports likelihoods and exact local p-value' (
        $statisticsEvaluate -and $statisticsDetails.Count -gt 0
    ) ($statisticsDetails -join ' | ')
    Set-Number 'Observed events' '2.5'
    if ($statisticsEvaluate) {
        ($statisticsEvaluate.GetCurrentPattern([System.Windows.Automation.InvokePattern]::Pattern)).Invoke()
    }
    Start-Sleep -Milliseconds 200
    Check 'Statistics page rejects fractional observed counts' (
        (Texts) -contains 'Observed counts must be exact, non-negative integers in range.'
    )
    Set-Number 'Observed events' '12'
    $pseudoRun = FindByName $CT::Button 'Run seeded pseudo-experiments'
    if ($pseudoRun) {
        ($pseudoRun.GetCurrentPattern([System.Windows.Automation.InvokePattern]::Pattern)).Invoke()
    }
    $pseudoDeadline = (Get-Date).AddSeconds(10)
    while ((Texts | Where-Object { $_ -like '*Empirical false-positive rate*' }).Count -eq 0 -and
           (Get-Date) -lt $pseudoDeadline -and -not $process.HasExited) {
        Start-Sleep -Milliseconds 100
    }
    $pseudoSummary = @(Texts | Where-Object { $_ -like '*Empirical false-positive rate*' })
    $pseudoDetails = @(Texts | Where-Object { $_ -like '*Repeatability is tied to the C++ standard-library implementation.*' })
    Check 'Statistics page estimates seeded false-positive rate and power' (
        $pseudoRun -and $pseudoSummary.Count -gt 0 -and $pseudoDetails.Count -gt 0 -and
        $pseudoDetails[0] -like '*Seed 17*'
    ) ($pseudoSummary + $pseudoDetails -join ' | ')
    Set-Number 'Pseudo-experiment count' '2.5'
    if ($pseudoRun) {
        ($pseudoRun.GetCurrentPattern([System.Windows.Automation.InvokePattern]::Pattern)).Invoke()
    }
    Start-Sleep -Milliseconds 200
    Check 'Statistics page rejects fractional pseudo-experiment counts' (
        (Texts) -contains 'The pseudo-experiment count must be between 1 and 10,000,000.'
    )
    Set-Number 'Pseudo-experiment count' '10000'
    $inference = FindByName $CT::Button 'Evaluate profile and posterior'
    if ($inference) {
        ($inference.GetCurrentPattern([System.Windows.Automation.InvokePattern]::Pattern)).Invoke()
    }
    Start-Sleep -Milliseconds 300
    Check 'Statistics page distinguishes profile, confidence and Bayesian intervals' (
        $inference -and @(Texts | Where-Object {
            $_ -like '*Profile likelihood q*Garwood*Gamma posterior*TOTAL rate*'
        }).Count -gt 0
    )
    Set-Number 'Pseudo-experiment count' '10000000'
    if ($pseudoRun) {
        ($pseudoRun.GetCurrentPattern([System.Windows.Automation.InvokePattern]::Pattern)).Invoke()
    }
    $pseudoCancel = FindByName $CT::Button 'Cancel pseudo-experiments'
    if ($pseudoCancel -and $pseudoCancel.Current.IsEnabled) {
        ($pseudoCancel.GetCurrentPattern([System.Windows.Automation.InvokePattern]::Pattern)).Invoke()
    }
    $pseudoDeadline = (Get-Date).AddSeconds(10)
    while ((Texts) -notcontains 'Pseudo-experiments cancelled; no complete result.' -and
           (Get-Date) -lt $pseudoDeadline) {
        Start-Sleep -Milliseconds 100
    }
    Check 'Statistics workers allow cancellation without publishing partial results' (
        (Texts) -contains 'Pseudo-experiments cancelled; no complete result.'
    )

    # Binned peak search with systematics on SIMULATION pseudo-data (labelled with mu and seed).
    $peakGenerated = Press 'Generate peak-search pseudo-data'
    $peakProvenance = WaitFor { Texts | Where-Object { $_ -like 'SIMULATION pseudo-data: 40 bins, injected * = 1, seed 17, nominal nuisances*' } | Select-Object -First 1 }
    $countsBox = FindByName $CT::Edit 'Observed counts per bin'
    $countsValue = if ($countsBox) { $countsBox.GetCurrentPattern([System.Windows.Automation.ValuePattern]::Pattern).Current.Value } else { '' }
    $countTokens = @($countsValue -split '[,\s]+' | Where-Object { $_ -ne '' })
    Check 'Peak search generates 40 bins of labelled SIMULATION pseudo-data' (
        $peakGenerated -and $peakProvenance -and $countTokens.Count -eq 40 -and
        @($countTokens | Where-Object { $_ -notmatch '^\d+$' }).Count -eq 0
    ) $peakProvenance
    $peakFitted = Press 'Fit signal strength with systematics'
    $peakFit = WaitFor { Texts | Where-Object { $_ -like '*(stat)*(syst)*q0 = *local asymptotic p = *one-sided Z = *(Asimov) = *' } | Select-Object -First 1 }
    $peakFitDetails = Texts | Where-Object { $_ -like 'Total 68.27 % profile-likelihood interval*Post-fit pulls*SIMULATION pseudo-data: 40 bins*no look-elsewhere correction*not a discovery claim.' } | Select-Object -First 1
    Check 'Peak search fit separates statistical and systematic uncertainties' (
        $peakFitted -and $peakFit -and $peakFitDetails
    ) $peakFit
    Set-Number 'Scan points' '21'
    $peakScanned = Press 'Scan signal-strength likelihood'
    $peakScan = WaitFor { Texts | Where-Object { $_ -like 'Likelihood scan: * = *95 % credible upper limit = *' } | Select-Object -First 1 } 120000
    $scanLegend = @(Texts | Where-Object {
        $_ -in 'Nuisances profiled (total) (STATISTICAL RESULT)',
               'Nuisances fixed at best fit (statistical only) (STATISTICAL RESULT)',
               'Nuisances marginalised (Gaussian priors) (STATISTICAL RESULT)' })
    $peakCsv = FindByName $CT::Button 'Export peak search chart CSV'
    Check 'Peak search scans profiled, statistical-only and marginalised likelihoods' (
        $peakScanned -and $peakScan -and $scanLegend.Count -eq 3 -and $peakCsv -and $peakCsv.Current.IsEnabled
    ) $peakScan
    Set-Number 'Peak search pseudo-experiments' '100'
    $peakToysRun = Press 'Run background-only pseudo-experiments'
    $peakToys = WaitFor { Texts | Where-Object { $_ -like 'Empirical p *asymptotic p = *' } | Select-Object -First 1 } 180000
    $peakToyDetails = Texts | Where-Object { $_ -like '* of 100 pseudo-experiments converged*seed 29. SIMULATION*' } | Select-Object -First 1
    Check 'Peak search builds a seeded background-only q0 distribution' (
        $peakToysRun -and $peakToys -and $peakToyDetails -and
        @(Texts | Where-Object { $_ -like 'Discovery test statistic under the background-only hypothesis*Series: Background-only q0 (* pseudo-experiments) (SIMULATION).*' }).Count -eq 1
    ) $peakToys
    Set-Number 'Look-elsewhere mass points' '9'
    $leeRun = Press 'Run look-elsewhere scan'
    $lee = WaitFor { Texts | Where-Object { $_ -like 'Largest local excess at * MeV/c*: local p = *| global p *' } | Select-Object -First 1 } 300000
    Check 'Look-elsewhere scan reports local and global p-values' (
        $leeRun -and $lee -and
        @(Texts | Where-Object { $_ -like '*Series: Local asymptotic p-value (STATISTICAL RESULT)*' }).Count -eq 1 -and
        @(Texts | Where-Object { $_ -like '9 hypothesised masses from 12 to 28 MeV/c*' }).Count -eq 1
    ) $lee
    Set-Number 'Peak search pseudo-experiments' '1000000'
    [void](Press 'Run look-elsewhere scan')
    Start-Sleep -Milliseconds 500
    $peakCancel = FindByName $CT::Button 'Cancel peak-search calculation'
    $peakCancelEnabled = $peakCancel -and $peakCancel.Current.IsEnabled
    if ($peakCancelEnabled) { [void](Press 'Cancel peak-search calculation') }
    $peakCancelled = WaitFor { (Texts) -contains 'Calculation cancelled; no complete result.' } 30000
    Check 'Peak search calculations can be cancelled without partial results' (
        $peakCancelEnabled -and $peakCancelled -and
        (Texts) -contains 'The calculation was cancelled; no complete result is available.'
    )
    Set-Number 'Peak search pseudo-experiments' '500'
    Set-Text 'Observed counts per bin' '1, x'
    [void](Press 'Fit signal strength with systematics')
    Start-Sleep -Milliseconds 300
    Check 'Peak search rejects malformed USER INPUT counts' (
        (Texts) -contains 'Counts typed or edited by the user: USER INPUT, not experimental data from this application.' -and
        (Texts) -contains 'Observed counts must be exact, non-negative integers below 2^53.' -and
        (Texts) -contains 'No peak-search fit produced.'
    )
    Set-Text 'Observed counts per bin' '1, 2, 3'
    [void](Press 'Fit signal strength with systematics')
    Start-Sleep -Milliseconds 300
    Check 'Peak search rejects a bin-count mismatch' (
        (Texts) -contains 'The number of observed counts must equal the number of bins.'
    )

    # Parameter scans produce grid points, not exclusions, without supplied evidence.
    Go 'Parameter Space'
    $scanButton = FindByName $CT::Button 'Run parameter scan'
    if ($scanButton) {
        ($scanButton.GetCurrentPattern([System.Windows.Automation.InvokePattern]::Pattern)).Invoke()
    }
    $scanSummary = @(Texts | Where-Object { $_ -like '*1D scan: 25 grid points*' })
    Check 'Parameter Space creates a 1D grid marked UNKNOWN / NOT EVALUATED' (
        $scanButton -and $scanSummary.Count -gt 0 -and
        $scanSummary[0] -like '*UNKNOWN / NOT EVALUATED*'
    ) ($scanSummary -join ' | ')
    Set-Number 'X minimum' '0'
    if ($scanButton) {
        ($scanButton.GetCurrentPattern([System.Windows.Automation.InvokePattern]::Pattern)).Invoke()
    }
    Check 'Parameter Space rejects a mass scan outside its physical domain' (
        (Texts) -contains 'Axis bounds fall outside the physical domain of the selected parameter.'
    )
    Go 'Dashboard'

    # Search and Back.
    $search = FindByName $CT::Edit 'Search pages'
    $search.GetCurrentPattern([System.Windows.Automation.ValuePattern]::Pattern).SetValue('fifth')
    $search.SetFocus()
    [System.Windows.Forms.SendKeys]::SendWait('{ENTER}')
    $null = WaitFor { (PageTitle) -eq 'Fifth Force' }
    Check "Search 'fifth' opens Fifth Force" ((PageTitle) -eq 'Fifth Force') "title '$(PageTitle)'"
    Check 'Fifth Force discloses the spin-dependent model limitation' (
        (Texts) -contains 'Generic central-potential approximation'
    )
    Set-Number 'Mediator mass' '197.3269804'
    Set-Number 'Particle separation' '1'
    Set-Number 'Mediator electron coupling' '1'
    Set-Number 'Mediator proton coupling' '1'
    $potentialButton = FindByName $CT::Button 'Calculate Yukawa potential'
    if ($potentialButton) {
        ($potentialButton.GetCurrentPattern([System.Windows.Automation.InvokePattern]::Pattern)).Invoke()
    }
    $potentialDetails = @(Texts | Where-Object { $_ -like '*V_ij(1 fm) = -*COMPUTED from USER INPUT*' })
    Check 'Fifth Force calculates a scalar Yukawa potential from user inputs' (
        $potentialButton -and $potentialDetails.Count -gt 0
    ) ($potentialDetails -join ' | ')
    Set-Number 'Mediator mass' '0'
    if ($potentialButton) {
        ($potentialButton.GetCurrentPattern([System.Windows.Automation.InvokePattern]::Pattern)).Invoke()
    }
    Check 'Fifth Force rejects a non-positive mediator mass' (
        (Texts) -contains 'Mediator mass must be strictly positive.'
    )
    # Yukawa potential curves: electron and proton couplings are set, the neutron coupling is not.
    Set-Number 'Mediator mass' '197.3269804'
    $plotCurvesButton = FindByName $CT::Button 'Plot potential curves'
    if ($plotCurvesButton) {
        ($plotCurvesButton.GetCurrentPattern([System.Windows.Automation.InvokePattern]::Pattern)).Invoke()
        Start-Sleep -Milliseconds 800
    }
    $curveTexts = Texts
    $curveSummary = @($curveTexts | Where-Object { $_ -like 'Scalar mediator: static Yukawa potentials | lambda = *' })
    Check 'Fifth Force plots V_ee and V_pp over a range computed from the mediator mass' (
        $plotCurvesButton -and $curveSummary.Count -eq 1 -and
        $curveSummary[0].EndsWith('| lambda = hbar c/(m c^2) = 1 fm | r from 0.01 to 10 fm (empty bounds use 0.01 lambda and 10 lambda) | 2 of 4 pair potentials drawn | COMPUTED from USER INPUT') -and
        @($curveTexts | Where-Object { $_.StartsWith('|V_ee| (attractive) (') }).Count -eq 1 -and
        @($curveTexts | Where-Object { $_.StartsWith('|V_pp| (attractive) (') }).Count -eq 1
    ) ($curveSummary -join ' | ')
    $curveNotes = @($curveTexts | Where-Object { $_.StartsWith('V_pn not drawn: ') })
    Check 'Pairs without a user coupling are reported instead of drawn' (
        $curveNotes.Count -eq 1 -and
        $curveNotes[0].Contains('V_pn not drawn: neutron coupling not set.') -and
        $curveNotes[0].Contains('V_nn not drawn: neutron coupling not set.')
    ) ($curveNotes -join ' | ')
    $potentialScale = FindByName $CT::ComboBox 'Potential axis scale'
    if ($potentialScale) {
        $potentialScale.SetFocus()
        [System.Windows.Forms.SendKeys]::SendWait('{HOME}')
        Start-Sleep -Milliseconds 800
    }
    $linearTexts = Texts
    Check 'Linear potential axis draws the signed potential' (
        $potentialScale -and
        @($linearTexts | Where-Object { $_.StartsWith('V_ee (attractive) (') }).Count -eq 1 -and
        @($linearTexts | Where-Object { $_.StartsWith('|V_ee|') }).Count -eq 0 -and
        $linearTexts -contains 'V_ij(r) (MeV)'
    )
    Set-Number 'Minimum separation' '5'
    Set-Number 'Maximum separation' '2'
    if ($plotCurvesButton) {
        ($plotCurvesButton.GetCurrentPattern([System.Windows.Automation.InvokePattern]::Pattern)).Invoke()
        Start-Sleep -Milliseconds 800
    }
    $rangeTexts = Texts
    Check 'Fifth Force rejects an inverted separation range' (
        $rangeTexts -contains 'The separation range must be finite and strictly positive, with the minimum below the maximum.' -and
        $rangeTexts -contains 'No potential curves produced.'
    )

    Go 'Experiment Designer'
    Check 'Experiment Designer is active and discloses its user-input-only model' (
        (PageTitle) -eq 'Experiment Designer' -and
        (Texts) -contains 'User-supplied predictions only'
    )
    Set-Number 'Incident event count' '100.5'
    $addCandidateButton = FindByName $CT::Button 'Add experiment candidate'
    if ($addCandidateButton) {
        ($addCandidateButton.GetCurrentPattern([System.Windows.Automation.InvokePattern]::Pattern)).Invoke()
    }
    Check 'Experiment Designer rejects fractional event counts' (
        (Texts) -contains 'Event count must be an integer from 1 to 1,000,000,000.'
    )
    Set-Text 'Isotope label' 'Test isotope A'
    Set-Text 'Transition label' 'Test transition A'
    Set-Text 'Prediction basis' 'Smoke-test assumptions; not experimental data'
    Set-Number 'Beam energy' '100'
    Set-Number 'Detector resolution' '0.5'
    Set-Number 'Angular acceptance' '0.8'
    Set-Number 'Incident event count' '1000'
    Set-Number 'H0 predicted yield' '0.001'
    Set-Number 'H1 predicted yield' '0.002'
    if ($addCandidateButton) {
        ($addCandidateButton.GetCurrentPattern([System.Windows.Automation.InvokePattern]::Pattern)).Invoke()
    }
    Check 'Experiment Designer adds a user-supplied candidate' (
        (Texts) -contains '1 candidate(s) added. Rank them to compare the user-supplied predictions.'
    )
    Set-Text 'Isotope label' 'Test isotope B'
    Set-Text 'Transition label' 'Test transition B'
    Set-Number 'Beam energy' '120'
    Set-Number 'H1 predicted yield' '0.004'
    if ($addCandidateButton) {
        ($addCandidateButton.GetCurrentPattern([System.Windows.Automation.InvokePattern]::Pattern)).Invoke()
    }
    Check 'Experiment Designer accepts a second candidate for ranking' (
        (Texts) -contains '2 candidate(s) added. Rank them to compare the user-supplied predictions.'
    )
    $rankCandidatesButton = FindByName $CT::Button 'Rank experiment candidates'
    if ($rankCandidatesButton) {
        ($rankCandidatesButton.GetCurrentPattern([System.Windows.Automation.InvokePattern]::Pattern)).Invoke()
    }
    $designTexts = Texts
    Check 'Experiment Designer ranks candidates by Poisson discovery sensitivity' (
        $rankCandidatesButton -and
        @($designTexts | Where-Object { $_ -like 'Best candidate: Test isotope B*' }).Count -gt 0 -and
        ($designTexts -join "`n") -like '*KL(H1||H0)*'
    ) ($designTexts -join ' | ')
    Set-Number 'Maximum beam energy constraint' '110'
    if ($rankCandidatesButton) {
        ($rankCandidatesButton.GetCurrentPattern([System.Windows.Automation.InvokePattern]::Pattern)).Invoke()
    }
    $constrainedSummary = @(Texts | Where-Object { $_ -like 'Best candidate: Test isotope A*' })
    Check 'Experiment Designer applies configurable constraints before ranking' (
        $constrainedSummary.Count -gt 0 -and $constrainedSummary[0] -like '*1 ranked, 1 rejected by constraints*'
    ) ($constrainedSummary -join ' | ')
    $clearCandidatesButton = FindByName $CT::Button 'Clear experiment candidates'
    if ($clearCandidatesButton) {
        ($clearCandidatesButton.GetCurrentPattern([System.Windows.Automation.InvokePattern]::Pattern)).Invoke()
    }
    if ($rankCandidatesButton) {
        ($rankCandidatesButton.GetCurrentPattern([System.Windows.Automation.InvokePattern]::Pattern)).Invoke()
    }
    Check 'Experiment Designer reports an empty candidate set instead of fabricated results' (
        (Texts) -contains 'Add at least one experiment candidate.'
    )
    $back = $script:window.FindFirst($TS::Descendants, (Cond $AE::AutomationIdProperty 'PART_BackButton'))  # TitleBar back button
    Check 'Back button exposed in English' ($back -and $back.Current.Name -eq 'Back') "'$($back.Current.Name)'"
    if ($back) { ($back.GetCurrentPattern([System.Windows.Automation.InvokePattern]::Pattern)).Invoke() }
    Start-Sleep -Milliseconds 900
    Check 'Back returns to Fifth Force' ((PageTitle) -eq 'Fifth Force') "title '$(PageTitle)'"
    $back = $script:window.FindFirst($TS::Descendants, (Cond $AE::AutomationIdProperty 'PART_BackButton'))
    if ($back) { ($back.GetCurrentPattern([System.Windows.Automation.InvokePattern]::Pattern)).Invoke() }
    Start-Sleep -Milliseconds 900
    Check 'Back returns to Dashboard' ((PageTitle) -eq 'Dashboard') "title '$(PageTitle)'"

    # Settings theme.
    Go 'Settings'
    foreach ($theme in 'Dark', 'Light', 'Use system setting') {
        $radio = FindByName $CT::RadioButton $theme
        $selected = $false
        if ($radio -and (Select-Item $radio)) {
            Start-Sleep -Milliseconds 500
            $selected = $radio.GetCurrentPattern([System.Windows.Automation.SelectionItemPattern]::Pattern).Current.IsSelected
        }
        $process.Refresh()
        Check "Theme '$theme' selectable" ($selected -and -not $process.HasExited)
    }
    Check 'Theme preference is saved without a persistence error' (
        (Texts) -notcontains 'Settings not saved'
    )

    # Event Simulator uses the configured X17 mass and reports simulated-data provenance.
    Go 'Event Simulator'
    $pngExport = WaitFor { FindByName $CT::Button 'Export chart as PNG' }
    Check 'PNG chart export is disabled before a run' ($pngExport -and -not $pngExport.Current.IsEnabled) (
        "page '$(PageTitle)', button found: $([bool]$pngExport)")
    Set-Number 'Number of events' '64'
    Set-Number 'Random seed' '17'
    Set-Number 'Worker threads' '2'
    $run = FindByName $CT::Button 'Run simulation'
    if ($run) { ($run.GetCurrentPattern([System.Windows.Automation.InvokePattern]::Pattern)).Invoke() }
    $simulationDeadline = (Get-Date).AddSeconds(30)
    while ((Texts) -notcontains 'Completed' -and (Get-Date) -lt $simulationDeadline -and -not $process.HasExited) {
        Start-Sleep -Milliseconds 200
    }
    $simulationTexts = Texts
    $simulationSummary = $simulationTexts | Where-Object { $_ -like '*Seed 17*SIMULATION*' } | Select-Object -First 1
    Check 'Event Simulator run completes' ($run -and ($simulationTexts -contains 'Completed')) "status '$($simulationTexts -join ' | ')'"
    Check 'Event Simulator shows seed, configured mass and SIMULATION label' ($simulationSummary -like '*Seed 17*17 MeV/c²*SIMULATION*Isotropic phase-space approximation*') $simulationSummary
    Check 'Event Simulator renders an isotropic polar-cosine chart' ($simulationTexts -contains 'Electron polar cosine | SIMULATION')
    Go 'Results'
    $resultTexts = Texts
    $manifestExport = FindByName $CT::Button 'Export simulation manifest'
    Check 'Completed run appears in report with in-session payload disclosure' (
        ($resultTexts | Where-Object { $_ -like '*Completed | requested 64 | completed 64 | seed 17 | event payload available in this session*' }).Count -gt 0
    )
    Check 'Manifest export becomes available for a completed run' (
        $manifestExport -and $manifestExport.Current.IsEnabled
    )
    Go 'Event Simulator'
    $csvExport = FindByName $CT::Button 'Export chart as CSV'
    $svgExport = FindByName $CT::Button 'Export chart as SVG'
    $pngExport = FindByName $CT::Button 'Export chart as PNG'
    Check 'Chart CSV, SVG and PNG export actions are enabled' (
        $csvExport -and $csvExport.Current.IsEnabled -and
        $svgExport -and $svgExport.Current.IsEnabled -and
        $pngExport -and $pngExport.Current.IsEnabled
    )
    $distribution = FindByName $CT::ComboBox 'Simulation chart'
    if ($distribution) {
        $distribution.SetFocus()
        [System.Windows.Forms.SendKeys]::SendWait('{HOME}{DOWN}{ENTER}')
        Start-Sleep -Milliseconds 500
    }
    Check 'Chart selector displays reconstructed-mass distribution' ((Texts) -contains 'Reconstructed e+e- invariant mass | SIMULATION')
    $scale = FindByName $CT::ComboBox 'X-axis scale'
    if ($scale -and $scale.Current.IsEnabled) {
        $scale.SetFocus()
        [System.Windows.Forms.SendKeys]::SendWait('{HOME}{DOWN}{ENTER}')
        Start-Sleep -Milliseconds 300
    }
    Check 'Logarithmic X-axis selection keeps the positive-mass chart available' (
        $scale -and $scale.Current.IsEnabled -and
        ((Texts) -contains 'Reconstructed e+e- invariant mass | SIMULATION')
    )
    if ($scale -and $scale.Current.IsEnabled) {
        $scale.SetFocus()
        [System.Windows.Forms.SendKeys]::SendWait('{HOME}{ENTER}')
        Start-Sleep -Milliseconds 200
    }
    $seriesToggle = FindByName $CT::CheckBox 'Toggle SIMULATION chart series'
    if ($seriesToggle -and $seriesToggle.Current.IsEnabled) {
        $togglePattern = $seriesToggle.GetCurrentPattern([System.Windows.Automation.TogglePattern]::Pattern)
        $togglePattern.Toggle()
        Start-Sleep -Milliseconds 200
        $togglePattern.Toggle()
    }
    Check 'SIMULATION series selection can be toggled' ($seriesToggle -and $seriesToggle.Current.IsEnabled -and
        $seriesToggle.GetCurrentPattern([System.Windows.Automation.TogglePattern]::Pattern).Current.ToggleState -eq
            [System.Windows.Automation.ToggleState]::On)
    foreach ($chartControlName in 'Zoom chart in', 'Zoom chart out', 'Reset chart view') {
        $chartControl = FindByName $CT::Button $chartControlName
        if ($chartControl -and $chartControl.Current.IsEnabled) {
            ($chartControl.GetCurrentPattern([System.Windows.Automation.InvokePattern]::Pattern)).Invoke()
        }
    }
    Check 'Chart zoom and reset controls respond' (
        (FindByName $CT::Button 'Zoom chart in').Current.IsEnabled -and
        (FindByName $CT::Button 'Zoom chart out').Current.IsEnabled -and
        (FindByName $CT::Button 'Reset chart view').Current.IsEnabled
    )

    Set-Number 'Number of events' '300000'
    Set-Number 'Random seed' '18'
    Set-Number 'Worker threads' '1'
    $run = FindByName $CT::Button 'Run simulation'
    if ($run) { ($run.GetCurrentPattern([System.Windows.Automation.InvokePattern]::Pattern)).Invoke() }
    $cancel = FindByName $CT::Button 'Cancel simulation'
    $cancelEnabled = $cancel -and $cancel.Current.IsEnabled
    if ($cancelEnabled) { ($cancel.GetCurrentPattern([System.Windows.Automation.InvokePattern]::Pattern)).Invoke() }
    $cancelDeadline = (Get-Date).AddSeconds(30)
    while ((Texts) -notcontains 'Cancelled' -and (Get-Date) -lt $cancelDeadline -and -not $process.HasExited) {
        Start-Sleep -Milliseconds 200
    }
    Check 'Event Simulator cancellation is available and reported' ($cancelEnabled -and ((Texts) -contains 'Cancelled'))

    # Spin/polarization model with the simplified parametric detector.
    $angularModel = FindByName $CT::ComboBox 'Angular model'
    $polarization = FindByName $CT::ComboBox 'Polarization state'
    $detectorToggle = FindAnyByName 'Apply detector response'
    $parentDirection = FindByName $CT::ComboBox 'Parent direction'
    $parentEnergy = FindByName $CT::Spinner 'Parent kinetic energy'
    Check 'Event Simulator offers angular-model, polarization, parent and detector settings' (
        $null -ne $angularModel -and $null -ne $polarization -and $null -ne $detectorToggle -and
        $null -ne $parentDirection -and $null -ne $parentEnergy
    ) ('angular={0} polarization={1} detector={2} direction={3} energy={4}' -f ($null -ne $angularModel), ($null -ne $polarization),
        ($null -ne $detectorToggle), ($null -ne $parentDirection), ($null -ne $parentEnergy))
    Check 'Truth-level run reports that no detector response was applied' (
        (Texts) -contains 'Detector: none | truth-level kinematics only'
    )
    Check 'Polarization and detector fields are disabled in isotropic truth-level mode' (
        $polarization -and -not $polarization.Current.IsEnabled -and
        -not (FindByName $CT::Spinner 'Per-lepton efficiency').Current.IsEnabled
    )
    if ($angularModel) {
        $angularModel.SetFocus()
        [System.Windows.Forms.SendKeys]::SendWait('{HOME}{DOWN}{ENTER}')
        Start-Sleep -Milliseconds 500
    }
    Check 'Selecting the spin model enables polarization for the spin-1 hypothesis' (
        $polarization.Current.IsEnabled -and
        ((Texts | Where-Object { $_ -like '*Spin 1: the rest-frame electron distribution depends on the polarization state.*' }).Count -gt 0)
    )
    $polarization.SetFocus()
    [System.Windows.Forms.SendKeys]::SendWait('{HOME}{DOWN}{ENTER}')
    Start-Sleep -Milliseconds 300
    $toggleState = 'not found'
    if ($detectorToggle) {
        $togglePattern = $detectorToggle.GetCurrentPattern([System.Windows.Automation.TogglePattern]::Pattern)
        $togglePattern.Toggle()
        Start-Sleep -Milliseconds 500
        $toggleState = $togglePattern.Current.ToggleState
    }
    Check 'Detector toggle enables the detector fields' ((FindByName $CT::Spinner 'Per-lepton efficiency').Current.IsEnabled) "toggle $toggleState"
    Set-Number 'Per-lepton efficiency' '0.9'
    Set-Number 'Energy resolution' '2'
    Set-Number 'Polar acceptance minimum' '170'
    Set-Number 'Polar acceptance maximum' '10'
    Set-Number 'Number of events' '4000'
    Set-Number 'Random seed' '19'
    Set-Number 'Worker threads' '2'
    $run = FindByName $CT::Button 'Run simulation'
    if ($run) { ($run.GetCurrentPattern([System.Windows.Automation.InvokePattern]::Pattern)).Invoke() }
    Start-Sleep -Milliseconds 700
    Check 'Inverted detector acceptance window is rejected before a run' (
        ((Texts) -contains 'Simulation not started') -and
        ((Texts | Where-Object { $_ -like 'Detector parameters are invalid*' }).Count -gt 0)
    )
    Set-Number 'Polar acceptance minimum' '0'
    Set-Number 'Polar acceptance maximum' '180'
    if ($run) { ($run.GetCurrentPattern([System.Windows.Automation.InvokePattern]::Pattern)).Invoke() }
    $spinDeadline = (Get-Date).AddSeconds(60)
    $spinSummary = $null
    while (-not $spinSummary -and (Get-Date) -lt $spinDeadline -and -not $process.HasExited) {
        Start-Sleep -Milliseconds 250
        $spinSummary = Texts | Where-Object { $_ -like '*Seed 19*SIMULATION*Spin model:*' } | Select-Object -First 1
    }
    $spinTexts = Texts
    Check 'Spin-model run completes with its sampling model in the summary' (
        ($spinTexts -contains 'Completed') -and
        ($spinSummary -like '*Seed 19*SIMULATION*Spin model: Vector (1-) boson, Longitudinal (m = 0)*parent at rest*angular acceptance-rejection*')
    ) $spinSummary
    $detectorSummary = $spinTexts | Where-Object { $_ -like 'Detector: Parametric detector (simplified) | reconstructed*' } | Select-Object -First 1
    $lost = if ($detectorSummary -match 'Lost to efficiency (\d+)') { [int]$Matches[1] } else { 0 }
    Check 'Detector summary reports reconstructed events and efficiency losses' ($detectorSummary -and $lost -gt 0) $detectorSummary
    Check 'Distribution overlays truth and detector levels' (
        ($spinTexts -contains 'Reconstructed e+e- invariant mass | SIMULATION') -and
        (($spinTexts | Where-Object { $_ -like 'Truth level (all generated events) (SIMULATION)*' }).Count -gt 0) -and
        (($spinTexts | Where-Object { $_ -like 'Detector level (reconstructed events) (SIMULATION)*' }).Count -gt 0) -and
        (($spinTexts | Where-Object { $_ -like '*Outline: simplified parametric detector level*' }).Count -gt 0)
    )
    $distribution = FindByName $CT::ComboBox 'Simulation chart'
    if ($distribution) {
        $distribution.SetFocus()
        [System.Windows.Forms.SendKeys]::SendWait('{HOME}{DOWN}{DOWN}{ENTER}')
        Start-Sleep -Milliseconds 500
    }
    Check 'Opening-angle distribution is available' ((Texts) -contains 'e+e- opening angle | SIMULATION')
    if ($distribution) {
        $distribution.SetFocus()
        [System.Windows.Forms.SendKeys]::SendWait('{END}{ENTER}')
        Start-Sleep -Milliseconds 700
    }
    $twoDTexts = Texts
    Check '2D mass vs opening-angle histogram uses detector-level events' (
        ($twoDTexts -contains 'Invariant mass vs opening angle (Detector level) | SIMULATION') -and
        (($twoDTexts | Where-Object { $_ -like 'Events per cell*' }).Count -gt 0)
    )
    if ($distribution) {
        $distribution.SetFocus()
        [System.Windows.Forms.SendKeys]::SendWait('{HOME}{ENTER}')
        Start-Sleep -Milliseconds 300
    }

    Go 'Data Explorer'
    $datasetChoice = FindByName $CT::ComboBox 'Data Explorer dataset'
    $datasetChoice.SetFocus()
    [System.Windows.Forms.SendKeys]::SendWait('{HOME}{DOWN}{DOWN}')
    $eventsShown = WaitFor { @(Texts | Where-Object { $_ -like '*4000 records total; showing 100 at offset 0' }).Count -eq 1 }
    [void](Press 'Next data page')
    $nextEvents = WaitFor { @(Texts | Where-Object { $_ -like '*4000 records total; showing 100 at offset 100' }).Count -eq 1 }
    Check 'Data Explorer paginates actual simulation events with seed and provenance' (
        $eventsShown -and $nextEvents -and ((Read-Text 'Data Explorer records') -replace '\r\n?', "`n") -like "*`n100`t*" -and
        @(Texts | Where-Object { $_ -like 'SIMULATION | Version Session data | SIMULATION; seed *' }).Count -eq 1
    )
    Go 'Results'
    [void](Press 'Export results figure SVG')
    Save-DialogFile $figureExportPath
    $figureSaved = WaitFor { Read-ReadyFile $figureExportPath }
    Check 'Results exports a real simulation figure with event count and provenance' (
        $figureSaved -and $figureSaved -like '*<svg*' -and $figureSaved -like '*4000 recorded events of 4000*SIMULATION*'
    )

    # Physics consistency of the last simulation, then the scientific validation suite.
    Go 'X17 Explorer'
    $consistency = Texts | Where-Object { $_ -like 'Overall:*' } | Select-Object -First 1
    $conservation = Texts | Where-Object { $_ -like 'Truth level, 4000 events: max |p_e- + p_e+ - p_X| / E_X =*' } | Select-Object -First 1
    Check 'Consistency panel checks the last simulation at truth level' (
        $consistency -like 'Overall: Valid*6 valid, 0 warning, 0 invalid, 3 not evaluated' -and $conservation
    ) "$consistency | $conservation"

    Go 'Settings'
    Check 'Settings reports measured CPU resources and discloses unavailable GPU backend' (
        @(Texts | Where-Object { $_ -like 'Backend: CPU*GPU backend: unavailable*Process working set:*Retained simulation events: 4000*' }).Count -eq 1
    )
    $runValidation = FindByName $CT::Button 'Run validation suite'
    Check 'Settings offers the scientific validation suite' (
        $runValidation -and $runValidation.Current.IsEnabled -and
        ((Texts) -contains 'The validation suite has not been run in this session.')
    )
    if ($runValidation) { ($runValidation.GetCurrentPattern([System.Windows.Automation.InvokePattern]::Pattern)).Invoke() }
    $validationDeadline = (Get-Date).AddSeconds(180)
    $validationSummary = $null
    while (-not $validationSummary -and (Get-Date) -lt $validationDeadline -and -not $process.HasExited) {
        Start-Sleep -Milliseconds 250
        $validationSummary = Texts | Where-Object { $_ -like 'Completed: * PASS, * WARNING, * FAIL' } | Select-Object -First 1
    }
    $validationTexts = Texts
    $measurements = @($validationTexts | Where-Object { $_ -like '* = * (PASS <= *, FAIL > *)' })
    foreach ($line in $measurements) { Write-Host "    $line" }
    $validationNames = 'EnergyMomentumConservation', 'InvariantMassRecovery', 'LorentzInvariance', 'MonteCarloConvergence', 'KnownLimitTests'
    Check 'Validation suite reports five PASS results with measured values and tolerances' (
        $validationSummary -eq 'Completed: 5 PASS, 0 WARNING, 0 FAIL' -and $measurements.Count -eq 5 -and
        @($validationNames | Where-Object { $validationTexts -contains $_ }).Count -eq 5 -and
        (($validationTexts | Where-Object { $_ -like '*m_X = 17 MeV/c^2*seed 17*' }).Count -gt 0)
    ) $validationSummary

    # Diagnostic console: hidden by default, then the session log filtered by level, copied and cleared.
    Check 'Diagnostic console is hidden by default' (
        -not (FindByName $CT::Button 'Copy diagnostic log') -and
        @(Texts | Where-Object { $_ -like '*Z  validation: Validation suite completed:*' }).Count -eq 0
    )
    $consoleToggle = FindAnyByName 'Show diagnostic console'
    if ($consoleToggle) {
        ($consoleToggle.GetCurrentPattern([System.Windows.Automation.TogglePattern]::Pattern)).Toggle()
        Start-Sleep -Milliseconds 800
    }
    $logTexts = Texts
    $logCount = $logTexts | Where-Object { $_ -like '* at Info or above, newest first.*' } | Select-Object -First 1
    Write-Host "    $logCount"
    $logLines = @(
        $logTexts | Where-Object { $_ -like '*Z  app: X17 Force Lab 0.1.0 started (*' }
        $logTexts | Where-Object { $_ -like '*Z  parameters: Hypothetical parameters applied: *' }
        $logTexts | Where-Object { $_ -like '*Z  fifth-force: Yukawa potential curves computed: Scalar mediator: static Yukawa potentials; 2 of 4 pairs drawn; lambda = 1 fm; r from 0.01 to 10 fm' }
        $logTexts | Where-Object { $_ -like '*Z  simulation: Run completed: 4000 events in *' }
        $logTexts | Where-Object { $_ -like '*Z  statistics: Peak-search fit: mu_hat = *, SIMULATION pseudo-data: 40 bins*' } | Select-Object -First 1
        $logTexts | Where-Object { $_ -like '*Z  statistics: Look-elsewhere scan completed: best mass *seed 29 (SIMULATION pseudo-data: 40 bins*' }
        $logTexts | Where-Object { $_ -like '*Z  validation: PASS EnergyMomentumConservation: *' }
        $logTexts | Where-Object { $_ -like '*Z  validation: Validation suite completed: 5 PASS, 0 WARNING, 0 FAIL' }
    )
    foreach ($line in $logLines) { Write-Host "    $line" }
    Check 'Diagnostic console shows the session log at Info and above' (
        $logCount -and $logLines.Count -eq 8 -and
        @($logTexts | Where-Object { $_ -like '*Z  navigation: Opened page *' }).Count -eq 0
    ) $logCount
    # The Light and system-setting selections above each change the theme once; revisiting Settings
    # must not record (or re-save) a theme change the user did not make.
    $themeLines = @($logTexts | Where-Object { $_ -like '*Z  settings: Theme set to *' })
    Check 'Only user theme changes are logged' (
        @($themeLines | Where-Object { $_ -like '*Theme set to light and saved' }).Count -eq 1 -and
        @($themeLines | Where-Object { $_ -like '*Theme set to system setting and saved' }).Count -eq 1 -and
        @($themeLines | Where-Object { $_ -like '*Theme set to dark and saved' }).Count -le 1
    ) "$($themeLines.Count) theme entries"
    $levelFilter = FindByName $CT::ComboBox 'Minimum log level'
    if ($levelFilter) {
        # Home selects the first level of the closed ComboBox; Enter would open the drop-down,
        # which duplicates every text element in the UI Automation tree.
        $levelFilter.SetFocus()
        [System.Windows.Forms.SendKeys]::SendWait('{HOME}')
        Start-Sleep -Milliseconds 800
    }
    $traceTexts = Texts
    $traceCount = $traceTexts | Where-Object { $_ -like '* at Trace or above, newest first.*' } | Select-Object -First 1
    Check 'Trace level reveals navigation entries' (
        @($traceTexts | Where-Object { $_ -like '* at Trace or above, newest first.*' }).Count -eq 1 -and
        @($traceTexts | Where-Object { $_ -like '*Z  navigation: Opened page settings' }).Count -gt 0
    ) $traceCount
    $previousClipboardData = [System.Windows.Forms.Clipboard]::GetDataObject()
    try {
        $copyLog = FindByName $CT::Button 'Copy diagnostic log'
        if ($copyLog) {
            ($copyLog.GetCurrentPattern([System.Windows.Automation.InvokePattern]::Pattern)).Invoke()
        }
        $logCopied = WaitFor {
            [System.Windows.Forms.Clipboard]::ContainsText() -and
            [System.Windows.Forms.Clipboard]::GetText().StartsWith('X17 Force Lab 0.1.0 (')
        }
        $copied = [System.Windows.Forms.Clipboard]::GetText()
        Check 'Copy exports the filtered log to the clipboard' (
            $logCopied -and
            @(Texts | Where-Object { $_ -like 'Copied * entries to the clipboard.' }).Count -eq 1 -and
            $copied.Contains(') diagnostic log; minimum level Trace; ') -and
            $copied.Contains('Z [INFO] validation: Validation suite completed: 5 PASS, 0 WARNING, 0 FAIL') -and
            $copied.Contains('Z [TRACE] navigation: Opened page ')
        )
    } finally {
        if ($previousClipboardData) { [System.Windows.Forms.Clipboard]::SetDataObject($previousClipboardData, $true) }
        else { [System.Windows.Forms.Clipboard]::Clear() }
    }
    $clearLog = FindByName $CT::Button 'Clear diagnostic log'
    if ($clearLog) {
        ($clearLog.GetCurrentPattern([System.Windows.Automation.InvokePattern]::Pattern)).Invoke()
        Start-Sleep -Milliseconds 800
    }
    $clearedCount = Texts | Where-Object { $_ -like '* at Trace or above, newest first.*' } | Select-Object -First 1
    Check 'Clear removes every retained entry' ($clearedCount -like '0 entries at Trace or above, newest first. 0 of the * entries recorded this session are retained*') $clearedCount

    # About.
    Go 'About'
    $version = TextsAfter 'Version' 1
    Check 'About shows version 0.1.0' ($version[0] -eq '0.1.0') ($version -join ' | ')
    Check 'About shows the disclaimer' ((Texts) -contains 'X17 is a hypothetical particle. This software is intended for computational modelling, simulation and hypothesis testing. Simulation output does not constitute experimental evidence.')

    Go 'Settings'
    $darkTheme = FindByName $CT::RadioButton 'Dark'
    if ($darkTheme) { [void](Select-Item $darkTheme) }
    Start-Sleep -Milliseconds 500
    Check 'Dark theme selected for restart persistence check' (
        $darkTheme -and $darkTheme.GetCurrentPattern([System.Windows.Automation.SelectionItemPattern]::Pattern).Current.IsSelected
    )
    $null = $process.CloseMainWindow()
    if (-not $process.WaitForExit(10000)) {
        Stop-Process -Id $process.Id
        $process.WaitForExit()
    }

    $process = Start-Process -FilePath $exe -WorkingDirectory $env:TEMP -PassThru
    $restartDeadline = (Get-Date).AddSeconds(30)
    while ($process.MainWindowHandle -eq 0 -and (Get-Date) -lt $restartDeadline) {
        Start-Sleep -Milliseconds 300
        $process.Refresh()
    }
    Start-Sleep -Seconds 2
    $process.Refresh()
    $script:window = $AE::FromHandle($process.MainWindowHandle)
    $null = WaitFor { FindByName $CT::ListItem 'Settings' }
    Go 'Settings'
    $darkTheme = WaitFor { FindByName $CT::RadioButton 'Dark' }
    $darkSelected = $false
    if ($darkTheme) {
        $darkSelected = $darkTheme.GetCurrentPattern(
            [System.Windows.Automation.SelectionItemPattern]::Pattern).Current.IsSelected
    }
    Check 'Theme preference survives application restart' (
        $process.MainWindowHandle -ne 0 -and -not $process.HasExited -and $darkSelected
    ) "page '$(PageTitle)', Dark option found: $([bool]$darkTheme), selected: $darkSelected"
    Test-DiscoveryPlanning
    }
    Test-ResponseSpectra
    Test-IndependentReplication
    }
}
finally {
    $process.Refresh()
    if (-not $process.HasExited) { Stop-Process -Id $process.Id }
    if (Test-Path -LiteralPath $researchExportPath) { Remove-Item -LiteralPath $researchExportPath }
    if (Test-Path -LiteralPath $nuclearFixturePath) { Remove-Item -LiteralPath $nuclearFixturePath }
    if (Test-Path -LiteralPath $dataExportPath) { Remove-Item -LiteralPath $dataExportPath }
    if (Test-Path -LiteralPath $figureExportPath) { Remove-Item -LiteralPath $figureExportPath }
    if (Test-Path -LiteralPath $catalogueExportPath) { Remove-Item -LiteralPath $catalogueExportPath }
    if (Test-Path -LiteralPath $jointFixturePath) { Remove-Item -LiteralPath $jointFixturePath }
    if (Test-Path -LiteralPath $jointExportPath) { Remove-Item -LiteralPath $jointExportPath }
}

Write-Host ''
if ($script:failures -eq 0) { Write-Host 'UI smoke test: all checks passed.'; exit 0 }
Write-Host "UI smoke test: $($script:failures) check(s) failed."
exit 1

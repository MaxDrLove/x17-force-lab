# Validation

Automated tests cover the implemented physics, controllers and UI workflows listed below. Numbers
in this file were copied from real runs. Passing them does not establish a physical discovery.

## How to run

```powershell
.\scripts\build.ps1                                  # build Debug|x64 and run the unit tests
.\build\bin\x64\Debug\x17tests\x17tests.exe          # unit tests only (Catch2; any Catch2 CLI option works)
.\build\bin\x64\Debug\x17tests\x17tests.exe "[physics]"   # one tag
.\scripts\ui-smoke.ps1 [-Configuration Release]      # UI Automation smoke test of the built app
```

## Full x64 validation and experimental coverage (2026-12-10)

Both Debug and Release x64 solution builds completed with **0 warnings and 0 errors**, using the
installed dependencies without a package restore. In each configuration, the full unit suite
with `--rng-seed 17` passed **76,760 assertions in 188 cases**.

The complete `.\scripts\ui-smoke.ps1` suite passed **173 checks in each configuration**, run
sequentially with `-Configuration Debug` and `-Configuration Release`. It covers all 13
navigation pages, simulation, scientific analyses, exports and theme persistence across restart.
The user's existing settings were restored after each UI test. ARM64 was not tested on this x64
machine.

The research coverage guide now distinguishes the actual PASS/WARNING/FAIL totals of the five
executed physics validations from four **EXPERIMENTAL DATA REQUIRED** categories. Controller
and UI regression checks verify that successful software checks do not mark those experimental
questions as answered. The UI check normalizes the CR-only line endings returned by the WinUI
report field. Missing spectra, calibration, independent observations and force measurements
remain required; none were replaced with simulated evidence.

## Sourced detector-response and spectrum templates

Debug and Release x64 builds passed. The final **clean Release build** passed the full suite:
**76,755 assertions in 188 cases**, seed 17. Debug passed the targeted
`[statistics],[controllers],[persistence]` selection: **3,969 assertions in 90 cases**.
A clean rebuild was used after MSVC incremental-link diagnostics (`LNK4209` and an internal
`C1001` error); the final clean build completed without these diagnostics. No compiler setting
or scientific-model workaround was introduced.

Seven new cases exercise matrix orientation, asymmetric migration and loss, nonuniform bins,
non-exponential backgrounds, mass-dependent templates, mixed parametric/folded channels,
deterministic null toys with normalization nuisances, source-preserving export and invalid inputs.
The budget test accepts exactly 200,000 response cells and rejects excess cells both within one
matrix and across channels. Missing grid masses, calibration/observation overlap, shared
calibration, impossible efficiencies, zero-background bins and unsupported shape uncertainties
are rejected explicitly.

For the constructed matrix and true spectra in the response-format example, the mass-17 signal
is `[6,36,6]`, background `[14,29,11]` and signal acceptance 0.8. The input `[26,101,23]` recovers
signal strength 2 within the existing optimizer's EDM tolerance; nominal matrix products are
checked independently to 1e-13. A separate case keeps the same accepted yields with acceptance
`8e-11` by scaling the true yields, verifying that detector inefficiency is not confused with
the Gaussian out-of-range cutoff.

The UI runs passed:

```powershell
.\scripts\ui-smoke.ps1 -Configuration Release -ResponseOnly
.\scripts\ui-smoke.ps1 -Configuration Debug -ResponseOnly
.\scripts\ui-smoke.ps1 -Configuration Release -ResearchOnly
```

Each focused response run passed **11 checks**, including startup, numerical predictions,
distinct count/model provenance, exact report export, Results/navigation retention, missing
mass templates, invalid efficiency, overlapping calibration and unsupported uncertainties.
The final Release research workflow also passed the existing catalogue, recursive research,
FASER, single-count, joint-fit, cancellation and frozen-replication checks, plus the response
workflow. The complete UI suite and ARM64 configurations were not rerun.

All response inputs used for these checks are synthetic. Neither these tests nor the fixed-matrix
bootstrap validate a real detector, authenticate calibration independence, propagate missing
shape/covariance uncertainty or establish X17/a fifth force.

## Independent replication with a frozen prediction

The x64 Debug and Release solution builds passed. In each configuration, the selection
`[statistics],[controllers],[persistence]` passed **3,860 assertions in 83 cases** with seed 17.
This is a targeted regression run, not a new full-suite result.

The six new replication cases verify analytic binomial probabilities in both directions,
inclusive threshold decisions, Bonferroni correction over the complete family, plan-order
reporting, empty channels, and an excess that is nevertheless below an overstrong minimum
prediction. Independent binomial enumeration checks rejection probabilities throughout the
declared transfer interval. Input checks cover development/holdout overlap, selection/exposure
mismatches, missing channels, duplicate JSON fields, invalid counts and numerical underflow
(an explicit error, not a zero p-value). Controller/export checks retain the original plan
after its source file changes and prohibit replacing the first completed result.

The UI workflows passed sequentially:

```powershell
.\scripts\ui-smoke.ps1 -Configuration Release -ResearchOnly
.\scripts\ui-smoke.ps1 -Configuration Debug -ReplicationOnly
```

The Release research workflow includes the existing catalogue, recursive research, FASER,
observed-count and joint-spectrum checks, followed by the new replication workflow.
The focused Debug replication run passed all **15 checks**, including startup. Both exercised
the unseen-count declaration, count-free plan validation, export-before-import gate (including
cancelling export), immutable source snapshot, invalid-data error without partial probabilities,
both test directions, null-channel retention, navigation and exact report export.
The complete UI suite and other configuration/platform permutations were not rerun.

With synthetic counts 2/6, transfer exactly 1 and a minimum signal/background of 3, the deficit
p-value is 0.00123136. In the two-channel UI fixture its Bonferroni-adjusted value is 0.00492544,
while the second channel's 0/0 counts yield both p-values equal to 1. These tests verify a
conditional statistical calculation and session lock, not experimental independence,
certified preregistration, detector calibration or discovery.

## Prospective discovery planning

### Finite-control comparison and published FASER reference

Debug and Release x64 builds passed. With seed 17 the selection
`[statistics],[experiment-design],[controllers],[persistence]` passed **3,839 assertions in 86 cases**
in both. It checks observed binomial tails, exact discrete rejection at the threshold, independent
enumeration of false-alarm probability and power, upper transfer bounds, invalid counts and
out-of-budget rows. With 6 signal-region events, 2 controls and transfer 0.5, the observed tail is
0.019661637; evaluating at the upper transfer 0.6 gives 0.036021531.
The entire Release suite also passed: **76,456 assertions in 175 cases**. The `-DiscoveryOnly` UI
workflow passed in Debug and Release, and `-ResearchOnly` passed in Release, including observed-count
entry and report export.

The published FASER control residuals (data minus predicted background) are -3.7, +11.1, -9.6 and
-4.9 events for preshower, calorimeter, magnet and other, respectively. The signal-region cross-check
gives sqrt(q0) = 0.6118, not evidence for a new particle. The focused UI workflows cover the export
of the sourced report, the observed count test, stale-result clearing, and planning with an upper
transfer margin. In the synthetic five-incident-event case with a 20% hard margin the nominal
fixed-background power is 0.54207029, versus 0.086587456 with finite control.

### Earlier fixed-background planner

Debug and Release x64 solution builds passed. The affected selection
`[statistics],[experiment-design],[controllers],[persistence]` passed with seed 17 in each:
**3,743 assertions in 80 cases**. Four new cases (107 assertions) check exact Poisson power
against directly summed probabilities, the smallest conservative rejection threshold, empty and
identical hypotheses, scaling, fixed-threshold background stress, exposure caps and invalid inputs.
The existing candidate ranking, pseudo-experiment, research and persistence cases remain in this selection.

The focused UI workflow passed in both configurations:

```powershell
.\scripts\ui-smoke.ps1 -Configuration Debug -DiscoveryOnly
.\scripts\ui-smoke.ps1 -Configuration Release -DiscoveryOnly
```

It exercises the Dashboard route, required candidate selection, input-based count thresholds,
the capped exposure table, background warnings, rejection of invalid alpha with stale-report
clearing, and reuse of candidate constraints. At the synthetic fixture's 20-event exposure,
the expected background and excess are both 20; alpha 0.05 gives count threshold 29,
nominal false-alarm probability 0.034333522 and power 0.97062042. Raising the actual background
by the assumed 50% while retaining that threshold gives false-alarm probability 0.59691754.
These are checks on a constructed Poisson example, not X17 predictions or measurements.

### Earlier control-region sizing extension

In the initial sizing-only implementation the control estimate was separate from the power calculation. With the
synthetic UI fixture (acceptance 0.5, control background yield 1/event, signal/control transfer 2,
target relative precision 10%), the report gives a transferred background equal to 1x candidate H0,
requires 200 incident events to reach the requested control-count precision, and shows expected
control counts and Poisson counting errors at each tested exposure. The smoke check also verifies
that these fields are accessible and that the report labels the control estimate as excluded from the
discovery fit and power calibration. This fixture is not experimental data.

Debug and Release x64 solution builds passed. The affected
`[statistics],[experiment-design],[controllers],[persistence]` selection passed with
**3,781 assertions in 81 cases** in each configuration. Regression coverage includes invalid paired
inputs, non-finite/zero inputs, overflow in the transferred yield, and an unrepresentably small target
precision. The focused Dashboard-to-Experiment-Designer UI workflow passed in both configurations,
with 9 checks per run, including invalid control-input rejection and clearing the previous report.
The PowerShell UI-smoke script parsed without syntax errors.

## Earlier Dashboard research coverage and performance

The x64 Debug and Release solutions built successfully. The `[research]` selection passed in
Debug (1,395 assertions in 16 cases); the entire Release suite passed (76,253 assertions in
165 cases). The focused `-Configuration Release -ResearchOnly` UI run opened the report from
the Dashboard, checked the signed He-4/C-12 contrast, lifetime conversion, four coupling ceilings
and force-measurement caveat, then compared the exported text to the displayed report.

On the development machine, the median wall time per default `exploreEvidence({})` call was
713 microseconds before and 131 microseconds after the change (Release x64, nine batches of
300 calls per version). The sum of the 36 fitted masses and chi-squares accumulated over all
calls was identical in the two runs. This measures catalogue exploration only, not UI rendering,
engine validation or time to a scientific result. The six baseline sensitivity checks remain;
each of the 36 alternative fits no longer repeats six discarded sensitivity calculations.

## Earlier verification — joint binned-spectrum search

Both x64 Debug and Release solution builds succeeded. The affected-code selection
`[statistics],[controllers],[persistence],[nuclear-atlas]` passed in both configurations:

```text
Filters: [statistics],[controllers],[persistence],[nuclear-atlas]
Randomness seeded to: 17
===============================================================================
All tests passed (3553 assertions in 75 test cases)
```

The focused `-ResearchOnly` UI workflow passed **22 checks, zero failures** in both configurations,
including the six new joint-search checks. Each run exited with code 0:

```text
UI smoke test: all checks passed.
```

```powershell
.\build\bin\x64\Debug\x17tests\x17tests.exe "[statistics],[controllers],[persistence],[nuclear-atlas]" --rng-seed 17 --colour-mode none
.\build\bin\x64\Release\x17tests\x17tests.exe "[statistics],[controllers],[persistence],[nuclear-atlas]" --rng-seed 17 --colour-mode none
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\scripts\ui-smoke.ps1 -Configuration Debug -ResearchOnly
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\scripts\ui-smoke.ps1 -Configuration Release -ResearchOnly
```

| Verification | Retained output | Exit code |
|---|---|---|
| Debug x64 build | [Build log](../build/joint-Debug-build.log) | 0 |
| Release x64 build | [Build log](../build/joint-Release-build.log) | 0 |
| Debug affected C++ regressions | [Test log](../build/joint-Debug-tests.log) | 0 |
| Release affected C++ regressions | [Test log](../build/joint-Release-tests.log) | 0 |
| Debug research/joint UI workflows | [UI log](../build/joint-Debug-ui.log) | 0 |
| Release research/joint UI workflows | [UI log](../build/joint-Release-ui.log) | 0 |

`GlobalFitTests.cpp` adds six cases: an analytic sum of independent Poisson channel likelihoods
with a deficit channel at zero signal; recovery of a planted common peak without combining
incompatible channel peaks at different masses; zero-exceedance finite
upper limits; deterministic distinct toy streams and auxiliary constraints; null data remaining
null; rejection of invalid/missing/overlapping input; bounded work and cancellation in multiple
phases; file-loading/controller/report propagation without changing the configured hypothesis;
and unsuccessful reruns clearing old results. These are grouped cases, not six scientific claims.

UI Automation exercises Unicode spectrum paths, common-mass fit and calibration, exact text-file
export, Results integration, navigation persistence, duplicate-sample rejection with stale-result
clearing, and cancellation without a partial result. The fixture is explicitly SIMULATION and is
deleted after the run. The observed summary for this constructed peak was:

```text
Joint spectrum search: COMPLETED | 2 datasets | 5 mass points | best grid mass 17 MeV/c^2 | 0 / 8 null maxima >= observed. NOT A CONFIRMATION.
```

Zero out of eight toy exceedances does not establish zero true tail probability; the model-conditional
95% upper bound is about 0.312. These runs test mathematics, parsing and workflow, **not real X17
evidence or five-sigma sensitivity**. The first integration build caught a misplaced test-case brace;
the corrected final builds/results above supersede it. No user-owned application was stopped.

The joint engine supports only disjoint spectra and independent systematic constraints, a shared
grid mass and separate nonnegative channel yields. It does not implement a general correlated
experimental likelihood or identify a fifth force. This increment used targeted regression suites;
older complete-suite/UI results below are historical, not reruns of the new code.

## Previous verification — offline evidence catalogue and extended exploration

Both x64 solution builds succeeded. The affected-code regression selection
`[statistics],[controllers],[persistence],[nuclear-atlas]` passed in Debug and Release:

```text
Filters: [statistics],[controllers],[persistence],[nuclear-atlas]
Randomness seeded to: 17
===============================================================================
All tests passed (3455 assertions in 69 test cases)
```

Both complete UI smoke runs passed **132 checks, zero failures**, including actual file exports and
restart persistence, with exit code 0:

```text
UI smoke test: all checks passed.
```

These are targeted C++ regressions plus complete UI workflows, not a new complete Catch2 run.
The earlier complete-suite result is retained in the next section.

```powershell
.\build\bin\x64\Debug\x17tests\x17tests.exe "[statistics],[controllers],[persistence],[nuclear-atlas]" --rng-seed 17 --colour-mode none
.\build\bin\x64\Release\x17tests\x17tests.exe "[statistics],[controllers],[persistence],[nuclear-atlas]" --rng-seed 17 --colour-mode none
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\scripts\ui-smoke.ps1 -Configuration Debug
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\scripts\ui-smoke.ps1 -Configuration Release
```

| Verification | Retained output | Exit code |
|---|---|---|
| Debug x64 solution build | [Build log](../build/evidence-Debug-build.log) | 0 |
| Release x64 solution build | [Build log](../build/evidence-Release-build.log) | 0 |
| Debug x64 affected-code regressions | [Test log](../build/evidence-Debug-tests.log) | 0 |
| Release x64 affected-code regressions | [Test log](../build/evidence-Release-tests.log) | 0 |
| Debug x64 complete UI smoke | [UI log](../build/evidence-Debug-ui.log) | 0 |
| Release x64 complete UI smoke | [UI log](../build/evidence-Release-ui.log) | 0 |

Four new research cases cover numerical catalogue export with null uncertainties, all four published
Table I rows including the weak 450 keV row, contrary findings, audit coverage of every record,
one-record-per-family selection, all 36 scenarios, restricted boundary/depth probabilities,
logarithmic coupling grids, open exclusion boundaries, uncovered hypotheses, invalid inputs and
cancellation during fits and coupling scans. Controller regressions exercise the complete pipeline,
all 17 audit entries, two default 121-point scans, catalogue inspection and fractional-grid rejection.

Five additional UI checks exercise catalogue inspection, full numerical JSON export, the complete
exploration summary, invalid-grid rejection without stale results, and an uncovered coupling grid
that does not become a confirmation. Both application launch and restart use the temporary directory
as working directory, verifying that catalogue access does not rely on the source checkout as the
working directory. This is not a network-isolation test; the catalogue is compiled data with no
runtime fetch.

The observed default summary is:

```text
Bundled evidence: 17 records audited | 36 family/correlation fits | 2 benchmark sweeps of 121 couplings. Confirmation NOT ESTABLISHED; see every result and exclusion assumption in the report.
```

During validation, a fixed UI Automation name hid the changing summary text; it was removed, leaving
the actual text accessible. Export checks now poll while WinRT holds the output file, retrying only
Windows sharing/lock errors 32/33 and propagating other I/O errors. Adding a fourth data view exposed
an old smoke-test assumption that simulated events were the last option; the test now explicitly
selects the event view. No application validation was relaxed.

These checks validate bundled-record processing, not completeness of public evidence, scientific
confirmation or a joint raw-data likelihood. See [PHYSICS.md](PHYSICS.md#offline-evidence-catalogue-and-extended-exploration)
for all sources, unavailable payloads and model assumptions.

## Previous verification — sourced research and completed page workflows

The final x64 solution builds succeeded in Debug and Release. Both complete Catch2 runs used seed 17
and ended with:

```text
Randomness seeded to: 17
===============================================================================
All tests passed (74980 assertions in 153 test cases)
```

Both full UI smoke runs passed **127 checks, zero failures**, including restart, and exited with code 0:

```text
UI smoke test: all checks passed.
```

The focused regression selection `[statistics],[controllers],[persistence],[nuclear-atlas]` also
passed in both configurations: **65 cases, 2,375 assertions**. Full-suite and UI commands:

```powershell
.\build\bin\x64\Debug\x17tests\x17tests.exe --rng-seed 17 --colour-mode none
.\build\bin\x64\Release\x17tests\x17tests.exe --rng-seed 17 --colour-mode none
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\scripts\ui-smoke.ps1 -Configuration Debug
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\scripts\ui-smoke.ps1 -Configuration Release
```

| Verification | Retained output | Exit code |
|---|---|---|
| Debug x64 solution build | [Build log](../build/sections-Debug-final-build.log) | 0 |
| Release x64 solution build | [Build log](../build/sections-Release-final-build.log) | 0 |
| Debug x64 complete Catch2 suite | [Test log](../build/sections-Debug-full-tests.log) | 0 |
| Release x64 complete Catch2 suite | [Test log](../build/sections-Release-full-tests.log) | 0 |
| Debug x64 UI smoke | [UI log](../build/sections-Debug-ui.log) | 0 |
| Release x64 UI smoke | [UI log](../build/sections-Release-ui.log) | 0 |
| Debug x64 focused regressions | [Test log](../build/sections-Debug-tests.log) | 0 |
| Release x64 focused regressions | [Test log](../build/sections-Release-tests.log) | 0 |

### Added coverage

* `tests/statistics/SystematicsTests.cpp`: 12 cases covering systematic response, analytic Poisson
  limits, the physical signal boundary, stat/syst separation, constrained parameter recovery,
  profiled/fixed/marginal scans, quadrature versus direct integration, a closed-form credible limit,
  seeded null toys, look-elsewhere calibration, invalid inputs and cancellation.
* `tests/statistics/MassResearchTests.cpp`: 8 cases covering an independently known Gaussian
  solution, correlated errors, incompatible measurements retained rather than tuned away,
  depth/boundary limits, version-pinned sources and six sensitivity scenarios, invalid data,
  cancellation and chi-square survival probabilities. Converged numerical results must agree with
  the analytic minimum within the requested tolerance.
* `tests/unit/ControllerTests.cpp`: background research plus physics validations; cancellation and
  invalid inputs; data-source separation, missing cells and exact 100/100/50 event pagination;
  JSON export; research propagation to reports without changing the configured hypothesis;
  simulation figure content and unavailable-payload handling.
* `tests/data/NuclearAtlasTests.cpp`: imported `USER INPUT` remains user input, never a published
  measurement; nullable physics values continue to require the documented schema.
* UI Automation: research launch, source and counter-evidence display, analytic and physics checks,
  depth and boundary warnings, invalid range, worker cancellation, and actual TXT export through the
  native save dialog. Text comparison normalizes line endings only.
* UI Automation: Unicode nuclear import using a clearly labelled synthetic fixture, displayed-page
  JSON metadata/missing values, simulation pagination, Dashboard and Results session status,
  clipboard summary, actual SVG file contents, CPU/memory disclosure and existing navigation,
  logging, theme and simulation regressions.

The default published-mass research displayed:

```text
Recursive research: CONVERGED | mass 16.928122 +/- 0.164128 MeV/c² | 27 refinements, 6 sensitivity checks | Physics validations: 5 / 5 PASS. NOT A DISCOVERY.
```

This is conditional common-mass compatibility under the chosen covariance assumptions, not a joint
raw-spectrum fit or experimental confirmation. Boundary and depth-limited runs suppress the calibrated
compatibility probability. Zero toy exceedances are reported as an estimate with finite Monte Carlo
resolution, explicitly not a `1/N` upper bound.

### Verification issues resolved

An initial UI fixture incorrectly used `excitationEnergy: null`; it now uses the required object with
nullable `value` and `uncertainty`. The application parser was not weakened. An old diagnostic-copy
check failed when restoring an empty/non-text clipboard through `Set-Clipboard`; both copy workflows
now restore the clipboard data object in `finally`. Page-search and dialog readiness use polling
instead of assuming fixed timing.

The initial Debug executable could not be relinked while a user-owned instance was open. That instance
was not terminated by the tests; after it exited, the full Debug build succeeded. Release testing
encountered an internal MSVC LTCG failure; removing only the test target's `.ipdb` and `.iobj` caches
and rebuilding serially resolved it without disabling optimization or changing physics code.
The final builds and logs above supersede those failed attempts.

Workspace-wide binned global fitting, automatic crash recovery, a central job queue and a GPU backend
remain unimplemented. These test results do not certify those features, transport-accurate detector
physics or ARM64.

## Phase 1 results

| Run | Configuration | Output |
|---|---|---|
| `x17tests.exe` | Debug x64 | `All tests passed (5197 assertions in 24 test cases)` |
| `x17tests.exe` | Release x64 | `All tests passed (5197 assertions in 24 test cases)` |
| `scripts\ui-smoke.ps1` | Debug x64 | 35 checks, `UI smoke test: all checks passed.` |
| Solution build | Debug x64, Release x64 | 0 warnings, 0 errors with `/W4 /WX` (4 projects) |

## Phase 3 results

The `TwoBodyDecay` tests cover a 16.9 MeV hypothetical parent at rest and in flight, checking
four-momentum conservation and e+e- invariant-mass recovery before detector smearing. Error cases cover
sub-threshold and zero-energy parents, non-finite parent values, and invalid directions. See
`tests/physics/TwoBodyDecayTests.cpp` for the analytic references and tolerances.

The final Phase 3 builds completed for Debug x64 and Release x64 with 0 warnings, 0 errors, and exit
code 0. Both test runs ended with `All tests passed (5233 assertions in 28 test cases)` and test-runner
exit code 0. The Release UI smoke test passed all 35 checks. Detailed output is retained in:

| Verification | Retained output | Exit code |
|---|---|---|
| Debug x64 build | [Build log](../build/phase3-Debug-x64-build.log) | 0 |
| Release x64 build | [Build log](../build/phase3-Release-x64-build.log) | 0 |
| Debug x64 unit tests | [Catch2 output](../build/phase3-Debug-x64-tests.log) | 0 |
| Release x64 unit tests | [Catch2 output](../build/phase3-Release-x64-tests.log) | 0 |
| Release x64 UI smoke test | [UI output](../build/phase3-Release-x64-ui.log) | 0 |

## Phase 4 results

The Monte Carlo engine generates indexed X17-to-e⁺e⁻ events using a labeled isotropic phase-space
approximation. Per-event seeds make event vectors identical with one or multiple worker threads for a
fixed runtime. Cancellation status and completed-event counts are explicit.

Debug x64 and Release x64 builds completed with 0 warnings, 0 errors and exit code 0. Both test
executables ended with `All tests passed (10380 assertions in 32 test cases)` and test-runner exit code
0. The Release UI smoke suite passed all 35 checks:

| Verification | Retained output | Exit code |
|---|---|---|
| Debug x64 build | [Build log](../build/phase4-Debug-x64-build.log) | 0 |
| Release x64 build | [Build log](../build/phase4-Release-x64-build.log) | 0 |
| Debug x64 unit tests | [Catch2 output](../build/phase4-Debug-x64-tests.log) | 0 |
| Release x64 unit tests | [Catch2 output](../build/phase4-Release-x64-tests.log) | 0 |
| Release x64 UI smoke test | [UI output](../build/phase4-Release-x64-ui.log) | 0 |

ARM64 has not been built or tested, because the ARM64 MSVC tools are not installed on the development
machine.

### Event Simulator integration results — 2026-12-08

The Event Simulator now launches runs through `SimulationController` on a background worker and updates
the view from dispatcher-timer snapshots. Controller tests cover completion, result provenance,
workspace event totals and cancellation. The UI smoke test verifies both a completed run (seed 17,
configured 17 MeV/c² mass) and user cancellation. Debug and Release x64 builds and test runs completed
successfully; each unit-test run passed 36 cases and 10,406 assertions. Both UI smoke runs passed all
37 checks.

| Verification | Retained output | Exit code |
|---|---|---|
| Debug x64 build | [Build log](../build/phase4-ui-integration-Debug-x64-build.log) | 0 |
| Debug x64 unit tests | [Catch2 output](../build/phase4-ui-integration-Debug-x64-tests.log) | 0 |
| Debug x64 UI smoke test | [UI output](../build/phase4-ui-integration-Debug-x64-ui.log) | 0 |
| Release x64 build | [Build log](../build/phase4-ui-integration-Release-x64-build.log) | 0 |
| Release x64 unit tests | [Catch2 output](../build/phase4-ui-integration-Release-x64-tests.log) | 0 |
| Release x64 UI smoke test | [UI output](../build/phase4-ui-integration-Release-x64-ui.log) | 0 |

## Phase 5 results — scientific charts

The portable chart module is covered by the Catch2 suite, including histogram generation, logarithmic
binning, viewport transforms and interaction, hit testing, provenance, CSV/SVG serialization and
deterministic SVG downsampling. The Event Simulator smoke test also changes from the electron
polar-cosine chart to reconstructed mass, sends selection input to the logarithmic-scale option for its
positive range, toggles the SIMULATION series, and invokes zoom/reset controls.

Debug x64 and Release x64 builds completed with 0 warnings and 0 errors. Both unit-test runs passed all
49 cases (10,503 assertions), and both UI smoke runs passed all 44 checks.

| Verification | Retained output | Exit code |
|---|---|---|
| Debug x64 build | [Build log](../build/phase5-chart-final-Debug-x64-build.log) | 0 |
| Debug x64 unit tests | [Catch2 output](../build/phase5-chart-final-Debug-x64-tests.log) | 0 |
| Debug x64 UI smoke test | [UI output](../build/phase5-chart-final-Debug-x64-ui.log) | 0 |
| Release x64 build | [Build log](../build/phase5-chart-final-Release-x64-build.log) | 0 |
| Release x64 unit tests | [Catch2 output](../build/phase5-chart-final-Release-x64-tests.log) | 0 |
| Release x64 UI smoke test | [UI output](../build/phase5-chart-final-Release-x64-ui.log) | 0 |

The UI smoke test checks that CSV and SVG export actions are enabled; it does not exercise saving through
the native file picker. Serialization itself is covered by unit tests. ARM64 remains untested because the
ARM64 MSVC tools are not installed on the development machine.

## Phase 6 results — parametric IPC prototype

The IPC tests cover finite threshold-bounded spectra, the uniform-sphere form factor path, E0 versus
E1/M1 amplitude parameterizations, detector-acceptance scaling and explicit invalid-input failures.
The UI smoke test runs the default THEORY-labelled spectrum, changes acceptance, checks a below-threshold
error, and verifies that the page continues to disclose its approximate status.

Debug and Release x64 builds completed with 0 warnings and 0 errors. Both test runs passed 54 cases
(10,734 assertions); both UI smoke runs passed 48 checks.

| Verification | Retained output | Exit code |
|---|---|---|
| Debug x64 build | [Build log](../build/phase6-ipc-Debug-x64-build.log) | 0 |
| Debug x64 unit tests | [Catch2 output](../build/phase6-ipc-Debug-x64-tests.log) | 0 |
| Debug x64 UI smoke test | [UI output](../build/phase6-ipc-Debug-x64-ui.log) | 0 |
| Release x64 build | [Build log](../build/phase6-ipc-Release-x64-build.log) | 0 |
| Release x64 unit tests | [Catch2 output](../build/phase6-ipc-Release-x64-tests.log) | 0 |
| Release x64 UI smoke test | [UI output](../build/phase6-ipc-Release-x64-ui.log) | 0 |

These results validate the code and UI behavior, not the physical accuracy of the parametric IPC
approximation. No absolute conversion coefficient or experimental comparison is claimed.

## Phase 7 results — initial frequentist statistics

The statistics engine tests cover multi-bin Poisson log-likelihoods, zero-mean limits, fixed-hypothesis
likelihood ratios, exact Poisson upper tails, Pearson chi-square values and p-values, degrees of freedom,
and invalid inputs. The Statistical Analysis UI smoke tests run the fixed-background example and reject
a fractional observed count.

Debug and Release x64 builds completed with 0 warnings and 0 errors. Both test runs passed 61 cases
(10,769 assertions), and both UI smoke runs passed 51 checks.

| Verification | Retained output | Exit code |
|---|---|---|
| Debug x64 build | [Build log](../build/phase7-statistics-Debug-x64-build.log) | 0 |
| Debug x64 unit tests | [Catch2 output](../build/phase7-statistics-Debug-x64-tests.log) | 0 |
| Debug x64 UI smoke test | [UI output](../build/phase7-statistics-Debug-x64-ui.log) | 0 |
| Release x64 build | [Build log](../build/phase7-statistics-Release-x64-build.log) | 0 |
| Release x64 unit tests | [Catch2 output](../build/phase7-statistics-Release-x64-tests.log) | 0 |
| Release x64 UI smoke test | [UI output](../build/phase7-statistics-Release-x64-ui.log) | 0 |

At this initial checkpoint, Bayesian inference, profile likelihood, pseudo-experiments, confidence
intervals, systematics and global look-elsewhere corrections remained unimplemented. See the continued
Phase 7 results below for the later pseudo-experiment increment.

## Phase 7 continued results — pseudo-experiments and tail accuracy

The portable engine now finds the smallest integer rejection threshold satisfying a prespecified local
Poisson-tail alpha, generates seeded ensembles under fixed H0 and H1 means, and reports empirical
false-positive rate and power with binomial Monte Carlo standard errors. Its reproducibility disclosure
notes that `std::poisson_distribution` sequences are implementation-specific. The UI smoke tests verify
the seeded estimates and reject fractional experiment counts. A regression test also verifies that a
representable chi-square survival probability near \(e^{-500}\) is not rounded to zero.

Debug and Release x64 builds completed with 0 warnings and 0 errors. Both test runs passed 63 cases
(10,797 assertions), and both UI smoke runs passed 53 checks. With the default UI example (10,000 trials
per hypothesis, seed 17), the observed empirical false-positive rate was 0.0402 ± 0.00196 and empirical
power was 0.2344 ± 0.00424; these are one finite-simulation result, not calibrated or global significance.

| Verification | Retained output | Exit code |
|---|---|---|
| Debug x64 build | [Build log](../build/phase7-pseudo-Debug-x64-build.log) | 0 |
| Debug x64 unit tests | [Catch2 output](../build/phase7-pseudo-Debug-x64-tests.log) | 0 |
| Debug x64 UI smoke test | [UI output](../build/phase7-pseudo-Debug-x64-ui.log) | 0 |
| Release x64 build | [Build log](../build/phase7-pseudo-Release-x64-build.log) | 0 |
| Release x64 unit tests | [Catch2 output](../build/phase7-pseudo-Release-x64-tests.log) | 0 |
| Release x64 UI smoke test | [UI output](../build/phase7-pseudo-Release-x64-ui.log) | 0 |

### Retained final-build verification — 2026-12-08

The current solution was built again with MSBuild `/t:Build` for Debug x64 and Release x64 (incremental
builds, not clean rebuilds). Both completed with 0 warnings, 0 errors and exit code 0. The unit tests
were then run against each configuration's resulting executable:

```powershell
.\build\bin\x64\Debug\x17tests\x17tests.exe --rng-seed 17 --durations yes --colour-mode none
.\build\bin\x64\Release\x17tests\x17tests.exe --rng-seed 17 --durations yes --colour-mode none
```

Both test logs contain the individual test names, including all 11 FourVector cases, and end with:

```text
All tests passed (5197 assertions in 24 test cases)

Test runner exit code: 0
```

The exit-code line records `$LASTEXITCODE` immediately after the test runner completed; the preceding
output is from Catch2. The logs are retained locally under `build/`:

| Verification | Retained output | Exit code |
|---|---|---|
| Debug x64 build | [Build log](../build/verified-Debug-x64-build.log) | 0 |
| Release x64 build | [Build log](../build/verified-Release-x64-build.log) | 0 |
| Debug x64 unit tests | [Catch2 output](../build/verified-Debug-x64-tests.log) | 0 |
| Release x64 unit tests | [Catch2 output](../build/verified-Release-x64-tests.log) | 0 |
| Release x64 UI smoke test | [UI output](../build/verified-Release-x64-ui.log) | 0 |

The Release UI smoke test was also rerun: all 35 checks passed, including navigation, English control
labels, parameter editing and validation, themes, and the scientific disclaimer. Its application
process was closed by the test and confirmed to have exited.

## Phase 8 results — parameter-space scans

`ParameterSpaceExplorer` generates endpoint-inclusive one- through seven-dimensional grids, enforces
physical bounds for mass, width and branching ratio, rejects duplicate axes and grids above 100,000
points, and supports cancellation and progress callbacks. Every point defaults to UNKNOWN / NOT
EVALUATED. A supplied assessment can classify a point only when it carries a non-empty evidence label.
The UI exposes 1D–3D scans and intentionally has no experimental constraints, so it never reports an
allowed, disfavored or excluded region. These scans are parameter grids, not fits or exclusion results.

Debug and Release x64 builds and unit tests passed with 73 test cases and 10,869 assertions. Both UI
smoke runs passed all 57 checks. The new tests cover endpoint sampling and unknown defaults,
multidimensional Cartesian grids, evidence-gated classifications, invalid domains and grid limits, and
pre-requested cancellation. The UI smoke test also verifies the default 1D grid and invalid-mass range.

| Verification | Retained output | Exit code |
|---|---|---|
| Debug x64 build and unit tests | [Build/test log](../build/phase8-Debug-x64-build-tests.log) | 0 |
| Debug x64 UI smoke test | [UI output](../build/phase8-Debug-x64-ui.log) | 0 |
| Release x64 build and unit tests | [Build/test log](../build/phase8-Release-x64-build-tests.log) | 0 |
| Release x64 UI smoke test | [UI output](../build/phase8-Release-x64-ui.log) | 0 |

## Phase 9 results — nuclear transition data

`NuclearAtlas` imports version 1.x JSON datasets with dataset-level provenance and citation. The parser
validates required fields, accepted provenance labels, MeV units, finite non-negative energies and
uncertainties, isotope mass-number consistency with proton/neutron counts, a 10 MiB file limit, and a
10,000-transition limit. Unknown energy, spin-parity and transition-type values remain empty; no nuclear
records are bundled. The page accepts a user-supplied path and reports missing or invalid files.

Debug and Release x64 builds and unit tests passed with 78 test cases and 10,915 assertions. Both UI
smoke runs passed all 59 checks. Parser tests cover metadata/provenance, populated and nullable fields,
unsupported versions, malformed/empty datasets, missing citations, invalid units, inconsistent
nucleon counts, successful file loading and missing-file handling.

| Verification | Retained output | Exit code |
|---|---|---|
| Debug x64 build and unit tests | [Build/test log](../build/phase9-Debug-x64-build-tests.log) | 0 |
| Debug x64 UI smoke test | [UI output](../build/phase9-Debug-x64-ui.log) | 0 |
| Release x64 build and unit tests | [Build/test log](../build/phase9-Release-x64-build-tests.log) | 0 |
| Release x64 UI smoke test | [UI output](../build/phase9-Release-x64-ui.log) | 0 |

## Phase 10 results — generic mediators and static Yukawa potential

The generic mediator models expose scalar, pseudoscalar, vector and axial-vector spin/parity
properties. The static central Yukawa calculation supports scalar/vector exchange, validates
mass, width, couplings and separation, reports range/potential overflow explicitly, and rejects
spin-dependent pseudoscalar/axial-vector cases. Tests compare scalar/vector signs and magnitudes to
the formula, and cover missing couplings, invalid inputs, overflow and zero coupling. UI smoke checks
verify the spin-dependence disclosure, a computed user-input scalar potential and non-positive mass
validation. This is a calculation from user inputs, not experimental evidence.

Debug and Release x64 builds and unit tests passed with 83 test cases and 10,946 assertions. Both UI
smoke runs passed all 62 checks.

| Verification | Retained output | Exit code |
|---|---|---|
| Debug x64 build and unit tests | [Build/test log](../build/phase10-Debug-x64-build-tests.log) | 0 |
| Debug x64 UI smoke test | [UI output](../build/phase10-Debug-ui.log) | 0 |
| Release x64 build and unit tests | [Build/test log](../build/phase10-Release-x64-build-tests.log) | 0 |
| Release x64 UI smoke test | [UI output](../build/phase10-Release-ui.log) | 0 |

## Phase 11 results — virtual experiment design

The Experiment Designer ranks up to 1000 user-supplied configurations using predicted H0/H1 yields.
It computes accepted Poisson means from yield, incident event count and angular acceptance, both
directional KL divergences, expected log-likelihood ratios and asymptotic discovery/exclusion
sensitivities. Users choose the objective and may filter candidates with beam-energy, resolution,
acceptance and event-count constraints. The engine requires a prediction-basis note but does not
validate it or derive physical rates; no experimental data or response model is bundled. UI checks
cover candidate entry, fractional event-count rejection, ranking, constraint filtering and the empty
candidate state.

Debug and Release x64 builds and unit tests passed with 88 test cases and 10,983 assertions. Both UI
smoke runs passed all 70 checks.

| Verification | Retained output | Exit code |
|---|---|---|
| Debug x64 build and unit tests | [Build/test log](../build/phase11-Debug-x64-build-tests.log) | 0 |
| Debug x64 UI smoke test | [UI output](../build/phase11-Debug-ui.log) | 0 |
| Release x64 build and unit tests | [Build/test log](../build/phase11-Release-x64-build-tests.log) | 0 |
| Release x64 UI smoke test | [UI output](../build/phase11-Release-ui.log) | 0 |

## Phase 12 results — persistence, reports and export

The versioned `.x17project` reader/writer validates required fields, units, provenance, candidate
counts, integer event counts and size limits. Restore validation is transactional for invalid projects;
it rejects a restore while a simulation is running, and clears any prior in-memory event payload before
restoring historical run metadata. External dataset files and simulation event records are not loaded.
The Results page exports configuration, scientific-report JSON/CSV and actual simulation metadata;
unavailable analyses remain explicitly unavailable. Theme persistence is verified across an app restart.

Debug and Release x64 builds and unit tests passed with 92 test cases and 11,039 assertions. Both UI
smoke runs passed all 78 checks, including report availability, manifest and PNG export enablement,
settings save and theme restoration after relaunch.

| Verification | Retained output | Exit code |
|---|---|---|
| Debug x64 build and unit tests | [Build/test log](../build/phase12-Debug-x64-build-tests.log) | 0 |
| Debug x64 UI smoke test | [UI output](../build/phase12-Debug-ui.log) | 0 |
| Release x64 build and unit tests | [Build/test log](../build/phase12-Release-x64-build-tests.log) | 0 |
| Release x64 UI smoke test | [UI output](../build/phase12-Release-ui.log) | 0 |

## Simulator extension results — spin/parity decays and parametric detector

Release x64 build and unit tests passed with 113 test cases and 72,033 assertions. The Release UI smoke
run passed all 89 checks, including the spin-model run with the parametric detector, the truth/detector
overlays, the opening-angle chart, the 2D histogram and the rejected inverted acceptance window. The
Debug build, unit tests and UI smoke test also passed during development; their output was not retained.

| Verification | Retained output | Exit code |
|---|---|---|
| Release x64 build and unit tests | [Build/test log](../build/simext-Release-x64-build-tests.log) | 0 |
| Release x64 UI smoke test | [UI output](../build/simext-Release-ui.log) | 0 |

## Physics consistency and scientific validation results

Debug x64 build and unit tests passed with 120 test cases and 72,201 assertions. The Debug UI smoke run
passed all 93 checks, including the consistency panel before and after a simulation and a complete run
of the validation suite from Settings.

Measured validation values (Vector hypothesis, seed 17; tolerances in [PHYSICS.md](PHYSICS.md) §15.2):

| Validation | Unit test, m_X = 16.9 MeV/c² (1 and 4 workers) | UI smoke run, m_X = 17 MeV/c² | Status |
|---|---|---|---|
| Energy-momentum conservation | 3.82355 × 10⁻¹⁵ | 3.182 × 10⁻¹⁵ | PASS |
| Invariant-mass recovery | 7.56791 × 10⁻¹⁵ | 8.568 × 10⁻¹⁵ | PASS |
| Lorentz invariance | 1.15005 × 10⁻¹⁵ | 1.150 × 10⁻¹⁵ | PASS |
| Monte Carlo convergence (largest \|z\|) | 1.97995 | 1.98 | PASS |
| Known limits | 2.21639 × 10⁻¹⁶ | 2.216 × 10⁻¹⁶ | PASS |

In the unit test, the largest convergence deviation is 1.98 σ (axial vector m = 0, N = 10⁴); every other sample is below
1.6 σ. In the UI run, the truth-level conservation check of the 4,000-event spin-model simulation (parent
at rest) measured 0.

| Verification | Retained output | Exit code |
|---|---|---|
| Debug x64 build and unit tests | [Build/test log](../build/diag-Debug-build.log) | 0 |
| Debug x64 UI smoke test | [UI output](../build/diag-Debug-ui.log) | 0 |

## Diagnostic logging results

Debug x64 build and unit tests passed with 125 test cases and 73,245 assertions. The Debug UI smoke run
passed all 99 checks. In that run the diagnostic console reported, at Info level,
`19 entries at Info or above, newest first. 53 of the 53 entries recorded this session are retained
(capacity 2000; 0 overwritten).` and showed, among others:

```text
2026-12-10 03:11:39.352Z  app: X17 Force Lab 0.1.0 started (Debug, x64; MSVC 19.52.37029; C++23 (language macro 202302))
2026-12-10 03:12:49.559Z  simulation: Run completed: 4000 events in 0.054 s (7.375e+04 events/s)
2026-12-10 03:12:54.295Z  validation: Validation suite completed: 5 PASS, 0 WARNING, 0 FAIL
```

The first UI run of this module found a defect: WinUI raised the Settings theme `SelectionChanged`
event for the programmatic selection after the page's loading guard was reset, so every visit to
Settings re-saved the theme and logged `Theme set to … and saved` without a user action (22 Info
entries in that run). An unchanged theme is now ignored unless a previous save failed; the check
"Only user theme changes are logged" covers it (2 theme entries for the 2 changes).

| Verification | Retained output | Exit code |
|---|---|---|
| Debug x64 build and unit tests | [Build/test log](../build/log-Debug-build.log) | 0 |
| Debug x64 UI smoke test | [UI output](../build/log-Debug-ui.log) | 0 |

## Yukawa potential curve results

`FifthForceController::potentialCurves` samples V_ee, V_pp, V_pn and V_nn on a geometric separation
grid (200 points by default, both ends exact) from the user's mediator model, mass, width and couplings;
`potentialChart` turns them into a line chart with a linear or logarithmic axis for r and for the
potential (|V| on the logarithmic axis, the sign stated in the legend). Debug x64 build and unit tests
passed with 128 test cases and 73,743 assertions (the three cases listed under `tests/unit/` below).
The Debug UI smoke run passed all 103 checks. With m = 197.3269804 MeV/c², scalar mediator,
g_e = g_p = 1 and no neutron coupling, the page reported:

```text
Scalar mediator: static Yukawa potentials | lambda = hbar c/(m c^2) = 1 fm | r from 0.01 to 10 fm (empty bounds use 0.01 lambda and 10 lambda) | 2 of 4 pair potentials drawn | COMPUTED from USER INPUT
V_pn not drawn: neutron coupling not set.
V_nn not drawn: neutron coupling not set.
```

and the diagnostic console recorded
`2026-12-10 03:26:10.253Z  fifth-force: Yukawa potential curves computed: Scalar mediator: static Yukawa potentials; 2 of 4 pairs drawn; lambda = 1 fm; r from 0.01 to 10 fm`.
Switching the potential axis to linear redrew `V_ee (attractive)` without recomputing, and an inverted
range (5 fm to 2 fm) was rejected with no curve drawn.

The first UI run of this module failed two unrelated checks ("PNG chart export is disabled before a
run" and "Theme preference survives application restart") while `settings.ini` held the saved Dark
theme (`2`): both looked for controls a fixed 900 ms after navigation or restart. They now poll for
the control for up to 10 s and print what they found; the rerun passed both.

| Verification | Retained output | Exit code |
|---|---|---|
| Debug x64 build and unit tests | [Build/test log](../build/yukawa-Debug-build.log) | 0 |
| Debug x64 UI smoke test | [UI output](../build/yukawa-Debug-ui.log) | 0 |

## Unit tests (`tests/`, Catch2 3.16.1)

### Core — `tests/core/LoggerTests.cpp` (5 test cases)

| Test case | Reference | Tolerance |
|---|---|---|
| Logger keeps the most recent entries in a ring buffer | capacity 3, entries `1`…`5`: `3`, `4`, `5` remain oldest first (sequences 3–5), 2 overwritten, last sequence 5; `clear` leaves 0 entries and 0 overwritten, keeps last sequence 5, and the next entry gets sequence 6 | exact |
| Logger applies the recording level and the query level | minimum Info: Trace and Debug are not recorded (last sequence 0); `entries(Warning)` → warning, error, critical; `entries(Critical)` → critical; after `setMinimumLevel(Trace)` a Trace entry is recorded; `parseLogLevel`: `warn` → Warning, `Critical`, `TRACE`; `verbose` rejected | exact |
| Log entries are formatted with UTC millisecond timestamps | 2025-01-02 03:04:05.067890 UTC → `2025-01-02 03:04:05.067Z [ERROR] simulation: Run failed`; empty category → `2025-01-02 03:04:05.067Z [INFO] Run failed` | exact string |
| Logger accepts concurrent writers and notifies the sink in sequence order | 8 threads × 500 Debug entries, capacity 1,000: last sequence 4,000, 4,000 sink calls in sequence order, 1,000 retained with consecutive sequences ending at 4,000, 3,000 overwritten | exact |
| Controllers record parameters, runs and validation results in the application log | mass −1 → Warning `Parameters rejected: mass: Mass must be strictly positive.`; m = 17 MeV/c², g_e = 4 → Info `Hypothetical parameters applied: Vector (1⁻), m_X = 17 MeV/c^2, width not set, g_e 4,` and Warning `electronCoupling: g²/4π = 1.27 > 1`; 0 events → Warning `Run not started: Event count must be greater than zero.`; 200 events, seed 3, 2 workers → `Run started: …; isotropic phase-space approximation; parent T = 0 MeV, along +z; truth level (no detector)` then `Run completed: 200 events in …` (status Completed); suite with 2 workers → `Validation suite started: m_X = 17 MeV/c^2, Vector, seed 17, 2 worker threads`, 5 `PASS` lines, last Info entry `Validation suite completed: 5 PASS, 0 WARNING, 0 FAIL` | exact prefixes |

### Diagnostics — `tests/diagnostics/DiagnosticsTests.cpp` (7 test cases)

| Test case | Reference | Tolerance |
|---|---|---|
| Consistency engine grades hypothesis parameters with explanations | default 16.9 MeV/c²: 3 Valid, 6 Not evaluated, overall Valid, every check explained; m = −1 or NaN → Invalid; m = 0.9 → below threshold Invalid; m = 2mₑ → Warning; Γ = −0.1 Invalid, Γ = 20 > m Warning, Γ = 0 Valid; BR 1.5 Invalid, BR 1 Valid; g_p = 3 Valid, g_n = 4 Warning naming g_n, g_e = ∞ Invalid | exact statuses |
| Consistency engine compares the partial width with the total width and BR | V, 16.9 MeV/c², g_e = 10⁻³: Γ = Γ_ee/2 Invalid, Γ = 2Γ_ee Valid, BR 0.5 Valid, BR 0.6 Warning; no Γ or m below threshold → Not evaluated | exact statuses |
| Consistency engine checks conservation, mass recovery and finiteness of events | 400 events, T_X = 30 MeV, isotropic lab directions, seed 11: all Valid; +1 keV on one electron energy → conservation Invalid; m_ee × (1 + 10⁻⁸) → Warning; NaN m_ee → mass recovery and finite output Invalid | exact statuses |
| Validation status uses the stated tolerances | 10⁻¹² → PASS, 10⁻¹⁰ and 10⁻⁹ → WARNING, 2 × 10⁻⁹, NaN, ∞ → FAIL (PASS ≤ 10⁻¹², FAIL > 10⁻⁹) | exact |
| Validation suite passes every validation and is reproducible | 16.9 MeV/c², Vector, seed 17: five results in order, all PASS, measured ≤ pass tolerance, monotone progress; 4 vs. 1 workers | identical measured values |
| Validation suite rejects invalid options and honours cancellation | m = 0.9 or 0 workers → `InvalidOptions`; stop requested → `Cancelled` (suite and single validation) | exact |
| Validation controller checks the workspace and runs the suite on a worker | default workspace Valid; A, 17.5 MeV/c², g_e = 10⁻³, Γ = 10⁻⁹ MeV → partial width Invalid; after a 300-event run, conservation Valid; suite options from the workspace; background suite completes with 5 results and formatted tolerances | exact |

### Physics — `tests/physics/DecayModelTests.cpp` (6 test cases)

| Test case | Reference | Tolerance |
|---|---|---|
| Spin-1 polarized angular weights average to an isotropic distribution | V and A, M = 16.9 MeV/c²: W_L(c) + 2 W_T(c) is constant for c ∈ [−1, 1] in steps of 1/8; every weight in [0, 1] | absolute 10⁻¹⁴ |
| Angular weights follow the documented helicity formulas | β = 0.8, c = 0.3: V_L = 1 − β²c², V_T = 1 − β²(1 − c²)/2, A_L = 1 − c², A_T = (1 + c²)/2; unpolarized and spin-0 isotropic | absolute 10⁻¹⁵ |
| Spin-0 bosons reject a polarization state | S Longitudinal, P Transverse → `PolarizationNotApplicable`; unknown J^P → `InvalidParameter` | exact |
| Partial widths to e+ e- follow the tree-level formulas and limits | g = 10⁻³, M = 16.9: Γ_V = g²Mβ(1+2r)/(12π), Γ_A = g²Mβ³/(12π), Γ_S = g²Mβ³/(8π), Γ_P = g²Mβ/(8π), r = m_e²/M²; M = 10⁶ limit; Γ_S = 0 at threshold; below threshold, NaN coupling; cτ = ħc/Γ | relative 10⁻¹⁴ (10⁻⁹ for the heavy limit) |
| X17 models are hypothetical, replaceable and validated | four J^P classes: names, `HYPOTHETICAL` provenance, positive width, mediator spin; invalid branching ratio, width and mass; missing coupling | exact |
| Particles carry CODATA lepton masses and reject off-shell momenta | e∓ charge and mass, on-shell/off-shell four-momenta, ⁸Be (A = 8, Z = 4, mass not supplied), invalid nuclei | exact |

### Simulation — `tests/simulation/SpinDetectorTests.cpp` (11 test cases)

All runs use M = 16.9 MeV/c², seed 2024 and four workers unless stated otherwise. Statistical checks
use the stated multiple of the expected standard error, not a tuned tolerance.

| Test case | Reference | Tolerance |
|---|---|---|
| Spin-polarized sampling reproduces analytic <cos^2 theta> | 20,000 events per case: A_L 1/5, A_T 2/5, V_L and V_T from the β-dependent formulas, V unpolarized and P 1/3; rest-frame β | 5 σ of the sample mean; β relative 10⁻¹⁴ |
| Isotropic default sampling is unchanged by the spin options | 128 events: isotropic sampling ignores J^P/polarization; scalar polarized run → `PolarizationNotApplicable` | exact four-vectors |
| Boosted decays conserve four-momentum and keep the helicity-axis angle | 512 events, T = 50 MeV along +z; 4,000 events, T = 20 MeV, isotropic parent direction | 10⁻¹² × E (conservation), 10⁻⁹ (angles, mass); mean parent cos θ within 5 σ of 0 |
| Pair observables for a decay at rest | 16 events: m = M, opening angle π, ΣE = M, asymmetry 0, E_e = M/2 | relative 10⁻¹²–10⁻¹⁴; angle absolute 10⁻⁷ |
| Detector parameters are validated | efficiency 1.5, inverted acceptance, negative resolution, inverted dead region, negative threshold → `InvalidDetectorModel`; default accepted | exact |
| Ideal detector reconstructs truth and never perturbs the truth stream | 300 events, A_T, T = 5 MeV: truth identical with/without detector; all events reconstructed, detected = truth | exact |
| Detector response is reproducible across thread counts | 400 events, σ_θ = 0.01 rad, σ_E/E = 5 %, ε = 0.9; 1 vs. 6 workers | exact outcomes and four-vectors |
| Energy smearing broadens the reconstructed mass by sigma_E / sqrt(2) | 20,000 events, σ_E/E = 5 %: σ(m)/M = 0.05/√2, mean 1 | relative 10 % (σ); absolute 0.005 (mean) |
| Acceptance, dead regions, threshold and efficiency remove events | 20,000 events: window [π/3, 2π/3] → 1/2 accepted; upper-hemisphere dead region → 0; threshold T = M → all below threshold; ε = 0.5 → pair efficiency 1/4 | 5 σ; outcome counts sum to N exactly |
| Event observables select truth or reconstructed detector-level events | 2,000 events, window [π/3, 2π/3]: truth opening angle 180°, E = M/2; detector-level values only for reconstructed events; no detector → empty detector level | absolute 10⁻⁵ (angle), relative 10⁻¹² |
| Experiment converts reaction, model and detector into Monte Carlo options | A, Longitudinal, T = 3 MeV, 10 events; negative T and missing model rejected | relative 10⁻¹⁵ (energy), 10⁻¹² (mass) |

### Visualization, persistence and controllers — additions for the simulator extension

| File | Test case | Checks |
|---|---|---|
| `tests/visualization/ChartTests.cpp` | Histogram overlays share bins and count entries outside the axis | identical bin edges for every series; underflow/overflow counts; values ≤ 0 counted as underflow on a log axis; duplicate series id → `InvalidSeries`; NaN → `NonFiniteInput`; SVG legend "1 below, 1 above axis" |
| `tests/visualization/ChartTests.cpp` | Series and scale colours are shared by every renderer | series palette wraps after 8 entries; colour-scale end points |
| `tests/data/ProjectFileTests.cpp` | Project files persist simulation settings and read files written before they existed | settings and detector round-trip; `lastSimulation.settings`/`spinParity`; manifest fields; older files load with their original defaults; polarized spin-0 and inverted acceptance rejected |
| `tests/data/ProjectFileTests.cpp` | Simulation controller validates settings and runs with a detector | `PolarizationNotApplicable`, `InvalidParentKinematics`, `InvalidDetectorSettings`; 200-event run with detector recorded in the saved project |

### Physics — `tests/physics/FourVectorTests.cpp` (11 test cases)

| Test case | Reference | Tolerance |
|---|---|---|
| On-shell construction satisfies E² − \|p\|² = m² | m = m_e, **p** = (1, −2, 3): E² = 14 + m_e² | relative 10⁻¹² (E), 10⁻¹⁰ (m², m) |
| Particle at rest has E = m, p = 0, β = 0, γ = 1 | m = 16.9 | exact |
| Velocity and Lorentz factor of a moving particle | m = 1, \|p\| = √3 → E = 2, β = √3/2, γ = 2 | relative 10⁻¹² |
| Four-vector addition and subtraction are component-wise | integer/half-integer components | exact |
| Minkowski product uses the (+,−,−,−) metric | a·b = 50 − 12 = 38 | exact |
| Boosting a particle at rest gives it velocity β | m = 2, β = 0.6 ŷ → γ = 1.25, E' = 2.5, p'_y = 1.5 | relative 10⁻¹²; absolute 10⁻¹⁵ for zero components |
| Lorentz boosts preserve invariant mass and Minkowski products | 1000 random pairs and boosts, `std::mt19937_64` **seed 17**, m ∈ [0, 20], p ∈ [−50, 50]³, \|β\| < 0.99 | absolute 10⁻¹² × E_p E_q γ² |
| Boost followed by the inverse boost is the identity | electron, **β** = (0.3, −0.5, 0.7) | relative 10⁻¹² |
| Boost to the rest frame of a particle | m = 16.9, **p** = (5, −7, 20) → E = 16.9, \|p\| = 0 | relative / absolute 10⁻¹² |
| Invalid kinematics are reported as errors | superluminal and NaN boosts, negative mass, space-like vector, massless γ, E = 0 | exact error codes |
| e⁺e⁻ pair invariant mass reconstructs the parent mass | M = 16.9 at rest, back-to-back e⁺e⁻; same M after a boost | relative 10⁻¹² |

### Physics — `tests/physics/InteractionRangeTests.cpp` (3 test cases)

| Test case | Reference | Tolerance |
|---|---|---|
| ħc matches the exact SI value | 197.3269804593024658909 (40-digit decimal computation) | relative 10⁻¹⁵ |
| Yukawa interaction range λ = ħc/m | m = ħc → 1 fm; PDG π± 139.57039 → 1.413816931079024 fm; 16.9 (hypothetical) → 11.67615268989955 fm; λ(10)/λ(20) = 2 | relative 10⁻¹⁵ / 10⁻¹³ |
| Interaction range rejects invalid masses | 0, −1 → `NonPositiveMass`; NaN, +∞ → `NonFiniteInput` | exact |

### Physics — `tests/physics/IPCModelTests.cpp` (4 test cases)

| Test case | Reference | Tolerance |
|---|---|---|
| Approximate IPC returns a finite, threshold-bounded recoil spectrum | 100 bins, 17 MeV transition, E0 | exact bounds; all weights finite and non-negative |
| Detector acceptance scales the accepted yield only | acceptance 1.0 versus 0.5 | relative 10⁻¹⁴ |
| IPC multipole parameterization gives distinct E0 and E1 shapes | E0 power 0, E1/M1 power 1 in \(qR/\hbar c\) | exact equality for E1/M1; distinct E0/E1 |
| IPC rejects invalid and below-threshold parameters explicitly | threshold, invalid mass/radius/acceptance/bin count/amplitude | exact `IpcError` values |

### Physics — `tests/physics/TwoBodyDecayTests.cpp` (4 test cases)

| Test case | Reference | Tolerance |
|---|---|---|
| X17 two-body decay reconstructs the parent invariant mass | M = 16.9 MeV/c² at rest; E_e = M/2; \|p_e\| = sqrt((M/2)² − m_e²); back-to-back e+e− | relative 10⁻¹² |
| Electron-pair decay is allowed exactly at threshold | M = 2m_e; both daughters at rest in the parent frame | relative 10⁻¹² (energy); absolute 10⁻¹⁵ (momentum) |
| X17 two-body decay conserves four-momentum in a boosted frame | M = 16.9 MeV/c², **p** = (5, −7, 20) MeV/c; sum of daughter four-vectors equals parent | relative 10⁻¹²; absolute 10⁻¹² for near-zero components |
| Two-body electron decay reports invalid kinematics | parent below 2m_e, zero-energy parent, non-finite parent, non-unit and non-finite directions | exact error codes |

### Simulation — `tests/simulation/MonteCarloTests.cpp` (5 test cases)

| Test case | Reference | Tolerance |
|---|---|---|
| Monte Carlo output is reproducible across thread counts | 256 events, seed 17; one worker vs. four workers | exact event indices and four-vectors |
| Monte Carlo isotropic phase-space sampling has the expected angular moments | 4,096 events, seed 17; mean cos(theta) = 0 and mean cos²(theta) = 1/3 | absolute 0.04 and 0.03 respectively; each reconstructed mass within 10⁻¹⁰ MeV/c² |
| Monte Carlo cancellation is explicit and retains completed-event count | stop token requested before run; 100 requested events, 0 completed | exact status and counts |
| Monte Carlo reports progress on the calling thread | 64 events, four workers | callback thread identity, initial/final counts and monotonic progress |
| Monte Carlo rejects empty work and zero worker count | 0 events, 0 threads, unsupported sampling mode | exact `InvalidSimulationOptions` |

### Statistics — `tests/statistics/StatisticalEngineTests.cpp` (8 test cases)

| Test case | Reference | Tolerance |
|---|---|---|
| Poisson log likelihood is stable for multiple bins | counts (2, 0), means (1, 3) | absolute 10⁻¹³ |
| Poisson log likelihood handles zero means and invalid inputs | zero-count limit, impossible observation, mismatched and invalid means/counts | exact error or infinite log-likelihood |
| Fixed Poisson hypotheses report their signed likelihood ratio | n=2; null mean 1; alternative mean 2 | absolute 10⁻¹³ |
| Poisson upper-tail p-value is exact for a prespecified count | n=10, μ=5; edge cases n=0, μ=0 | absolute 10⁻¹³ |
| Seeded pseudo-experiments estimate fixed-background false-positive rate and power | H0 mean 9; H1 mean 12; α=0.05; 20,000 trials; seed 17 | exact same-seed counts; critical count checked against adjacent exact Poisson tails |
| Pseudo-experiments reject invalid thresholds and ensemble sizes | α ∈ {0, 1}; trial counts 0 and above 10 million | exact error |
| Pearson chi-square reports statistic, degrees of freedom and p-value | χ²=0.8, 2 degrees of freedom; additionally checks a representable tail near e⁻⁵⁰⁰ | absolute 10⁻¹³; relative 10⁻¹² |
| Pearson chi-square rejects undefined degrees and empty expected bins | non-positive degrees; zero expected count | exact error |

### Parameter space — `tests/optimization/ParameterSpaceExplorerTests.cpp` (5 test cases)

| Test case | Reference / edge cases |
|---|---|
| One-dimensional scans include both endpoints and default to not evaluated | Four samples from 14 to 20 MeV/c²; midpoint 16 MeV/c² |
| Multidimensional scans traverse every parameter combination | 2 × 3 × 2 grid; exact first, adjacent and final coordinates |
| Classified regions require a non-empty evidence label | Allowed/excluded assessments with evidence; whitespace-only evidence and unknown enum values rejected |
| Parameter scans reject invalid axes, ranges, and oversized grids | No/unknown/duplicate axes, nonphysical mass/width/branching domains, invalid bounds/counts, >100,000 points |
| Parameter scan honors cancellation before producing a partial result | Stop requested before scanning; exact `Cancelled` error |

### Experiment design — `tests/optimization/ExperimentDesignerTests.cpp` (5 test cases)

| Test case | Reference / edge cases |
|---|---|
| Experiment ranking computes Poisson KL and expected log likelihood ratios | Analytic two-mean Poisson divergence; acceptance × exposure scaling |
| Experiment ranking selects the highest configured sensitivity and applies constraints | Objective ordering, constraint rejection count and no-match error |
| Discovery and exclusion ranking objectives use their corresponding directional KL | Candidate order reverses with directional objective |
| Experiment design rejects missing provenance, invalid inputs, and invalid constraints | Empty labels, invalid bounds, non-finite predictions, accepted-mean underflow, unsupported objective |
| Equal hypotheses have zero discrimination and zero sensitivity | Identical H0/H1 predicted yields |

### Core and controllers — `tests/unit/` (19 test cases)

| File | Test case |
|---|---|
| `UnitsTests.cpp` | Quantity arithmetic stays within one dimension (the file also holds compile-time `static_assert`s proving that mixing dimensions, e.g. Energy + Mass or `interactionRange(Energy)`, does not compile) |
| `UnitsTests.cpp` | Explicit mass-energy conversions (c = 1) |
| `UnitsTests.cpp` | Angle conversions between degrees and radians |
| `ControllerTests.cpp` | Navigation catalogue contains the 13 application pages |
| `ControllerTests.cpp` | Navigation search is case-insensitive and requires all terms |
| `ControllerTests.cpp` | Dashboard initial state reports no fabricated results (0 events, fit *Not run*, couplings *Not configured*) |
| `ControllerTests.cpp` | Simulation controller completes a run and records its result (event count, seed, provenance, workspace total) |
| `ControllerTests.cpp` | IPC controller returns an explicitly approximate spectrum |
| `ControllerTests.cpp` | Statistical controller evaluates a fixed-background Poisson count, estimates power and validates inputs |
| `ControllerTests.cpp` | Simulation controller cancellation is surfaced in its snapshot |
| `ControllerTests.cpp` | Statistical worker completes and cancels without publishing partial results |
| `ControllerTests.cpp` | Simulation controller rejects empty event and worker counts |
| `ControllerTests.cpp` | X17 parameter validation (every rule in [PHYSICS.md §6](PHYSICS.md#6-parameter-validation--srccontrollersx17parameterscontrollercpp)) |
| `ControllerTests.cpp` | Applying X17 parameters updates the workspace and invalidates results |
| `ControllerTests.cpp` | Interaction range preview text (computed value vs. error message, `computed` flag) |
| `ControllerTests.cpp` | Build information is populated |
| `ControllerTests.cpp` | Fifth-force controller samples V_ee, V_pp, V_pn and V_nn on a geometric separation grid (vector mediator, m = ħc so λ = 1 fm, g_e = 10⁻³, g_p = 2×10⁻³, g_n = −10⁻³: 200 points from 0.01 to 10 fm, constant ratio 1000^(1/199), every value equal to the formula within relative 10⁻¹², characters repulsive/repulsive/attractive/repulsive) |
| `ControllerTests.cpp` | Fifth-force curves report missing couplings and invalid inputs without substituting values (exact missing-coupling reasons, g_n = 0 → zero potential, no configured pair, pseudoscalar/axial-vector unsupported, non-positive mass, min = max, negative and NaN bounds, 1 and 10,001 points) |
| `ControllerTests.cpp` | Potential chart draws \|V\| with its sign on a logarithmic axis and notes undrawable pairs (legend labels, zero-potential notes, linear axis keeps all four series, underflow note with the exact count of zero points for r up to 2,000 fm) |

## UI smoke test (`scripts/ui-smoke.ps1`)

The script launches the built executable and drives it through Windows UI Automation (no screenshots).
It always stops the process at the end, and it exits with 1 if any check fails. It checks:

1. The main window opens and its title is `X17 Force Lab`.
2. The navigation lists 13 pages, and each one opens a page whose title matches the item (13 checks).
3. The Dashboard shows `16.9 MeV/c²` / `HYPOTHETICAL`, `11.68 fm` / `COMPUTED`, and fit `Not run`.
4. In X17 Explorer:
   - setting the mass to 17 gives a live preview of `11.61 fm` / `COMPUTED`;
   - Apply becomes enabled, and applying shows `Parameters applied`;
   - the physics-consistency panel reports `Overall: Valid — 4 valid, 0 warning, 0 invalid, 5 not
     evaluated`, with `No simulated events are available.` for the event checks.
5. Entering mass −5 disables Apply and shows `Mass must be strictly positive.`, with no COMPUTED badge.
6. The Dashboard then shows the applied mass `17 MeV/c²`, the range `11.61 fm`, and the coupling
   `0.0008` / `HYPOTHETICAL`.
7. Searching `fifth` opens Fifth Force. The title-bar button is named `Back`.
8. Fifth Force discloses the spin-dependent limitation, computes a scalar Yukawa potential labeled
   COMPUTED from USER INPUT, and rejects a non-positive mediator mass. Plotting the potential curves
   with m = 197.3269804 MeV/c² reports λ = 1 fm, r from 0.01 to 10 fm and 2 of 4 pair potentials with
   the legends `|V_ee| (attractive)` and `|V_pp| (attractive)`, lists V_pn and V_nn as not drawn
   (neutron coupling not set), redraws the signed `V_ee (attractive)` on the linear axis, and rejects
   an inverted separation range.
9. Experiment Designer adds user-supplied H0/H1 prediction candidates, rejects fractional event counts,
   ranks by Poisson discovery sensitivity, applies constraints and reports the empty-candidate state.
10. Back returns from Experiment Designer to Fifth Force, then to the Dashboard.
11. The themes Dark, Light and "Use system setting" can each be selected.
12. The IPC page discloses the approximate model, calculates a THEORY-labelled spectrum, applies a
   constant detector acceptance and reports below-threshold input.
13. Statistical Analysis reports the fixed-hypothesis likelihoods and exact local p-value, and rejects
    a fractional observed count.
14. Statistical Analysis reports seeded empirical false-positive-rate/power estimates and rejects a
    fractional pseudo-experiment count.
15. Event Simulator completes a reproducible run with the configured seed/mass and `SIMULATION` label,
    exercises its charts, then reports cancellation when requested.
    It then selects the spin model (vector X17, longitudinal polarization), enables the parametric
    detector, rejects an inverted polar acceptance ("Simulation not started"), runs 4,000 events with
    seed 19 and checks the spin and detector summaries (including a non-zero efficiency loss), the
    truth/detector overlay legends, the opening-angle chart and the 2D mass-vs-opening-angle map.
16. Back in X17 Explorer, the consistency panel checks the last simulation: `Overall: Valid — 6 valid,
    0 warning, 0 invalid, 3 not evaluated`, with a truth-level conservation line for 4,000 events.
17. Settings offers the scientific validation suite; a run reports `Completed: 5 PASS, 0 WARNING, 0 FAIL`,
    the five validation names, five measured values with their PASS/FAIL tolerances (printed in the log)
    and the sample description (m_X = 17 MeV/c², seed 17).
18. The Settings diagnostic console is hidden by default. Once shown, at Info level it lists the
    application start, the applied parameters, `Run completed: 4000 events in …`, the validation PASS
    lines and `Validation suite completed: 5 PASS, 0 WARNING, 0 FAIL`, with no navigation entries; only
    the two theme changes made by the script are logged; the Trace level adds `navigation: Opened page`
    entries; Copy puts the filtered log (header, then `[LEVEL]` lines oldest first) on the clipboard,
    which is restored afterwards; Clear leaves `0 entries at Trace or above`.
19. About shows version `0.1.0` and the scientific disclaimer.
20. The Dark theme selected in Settings is restored after the application restarts.

## Reproducibility rules

* Random tests use explicitly seeded generators (`std::mt19937_64`, seed 17). The same binary always runs
  the same sequence.
* Floating-point tolerances are stated in every check, either as relative (`WithinRel`) or absolute
  (`WithinAbs`, scaled to the magnitude of the quantity).
* Reference values are derived analytically in the test comments, or come from a cited source (CODATA
  2022, PDG). Hypothetical inputs are marked as such.
* Monte Carlo results record the RNG seed and angular approximation; the Results page exports available
  run metadata in a manifest. Event payloads are not persisted, so the manifest alone cannot recreate
  a sample ([DATA_FORMAT.md](DATA_FORMAT.md)).

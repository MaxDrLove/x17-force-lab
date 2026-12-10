# X17 Force Lab — application guide

Detailed feature and workflow guide. For the overview and the data request to experimental groups, see the [project front page](../README.md).

Native Windows 11 scientific application (WinUI 3, C++23) for modelling, simulating and testing
hypotheses about the X17 boson and fifth-force mediators.

> **Disclaimer.** X17 is a hypothetical particle. This software is intended for computational modelling,
> simulation and hypothesis testing. Simulation output does not constitute experimental evidence.

## Status — simulation, sourced research and integrated analysis workflows

| Area | State |
|---|---|
| Solution / projects | `X17ForceLab.sln`: `x17physics` (lib), `x17app` (lib), `X17ForceLab` (WinUI 3 exe), `x17tests` (Catch2) |
| Shell | Mica backdrop, custom `TitleBar` (back, pane toggle, page search, Ctrl+E), `NavigationView` with 13 pages |
| Pages | All 13 navigation pages have implemented content, including Data Explorer, Settings and About; unsupported calculations remain explicitly labelled |
| Physics and simulation | `FourVector` (Minkowski metric, invariant mass, β, γ, Lorentz boosts), e⁺e⁻ pair invariant mass, `TwoBodyDecay`, parallel `MonteCarloEngine`, J^P- and polarization-dependent decay angular distributions (`DecayAngularModel`), tree-level X17 → e⁺e⁻ partial widths, moving parent, simplified parametric detector (`DetectorModel`: resolution, acceptance, dead regions, threshold, efficiency), truth/detector-level pair observables, interaction range λ = ħc/(mc²), generic mediators and static scalar/vector Yukawa potential, CODATA 2022 constants |
| Visualization | Portable chart models and builders, linear/log axes, viewport transforms, hit testing, series visibility, overlaid histograms with shared bins and out-of-axis counts, 2D density maps with colour scale, shared WinUI `ChartRenderer`, CSV/SVG/PNG export |
| IPC | E0/E1/M1 parametric relative pair-mass spectrum, nuclear form factor, recoil phase space, detector acceptance and "Approximate model" UI disclosure |
| Statistics | Poisson inference and seeded pseudo-experiments; binned peak search with constrained nuisance fits, profile/marginal scans, stat/syst separation and grid-based look-elsewhere calibration |
| Recursive research | Three-mass baseline, audit of all 17 bundled evidence records, 36 alternative-family/correlation fits, two separate benchmark coupling sweeps and five physics validations; source-preserving text export, no discovery claim |
| Joint spectrum search | Versioned JSON import of 2-8 declared-independent spectra; parametric or sourced response-folded models, common mass grid, separate channel strengths and nuisance fits, grid-global null calibration, per-bin predictions and full-input report export; no particle identification claim |
| Independent replication | Count-free protocol frozen and exported before observation import; 1-8 fixed-exposure channels, exact excess and minimum-prediction deficit tests with hard transfer bounds and family-wise multiplicity correction; one completed evaluation per session |
| Data Explorer | Offline evidence catalogue, baseline masses, imported nuclear transitions and simulated events kept separate; source/version/provenance, 100-row pagination, displayed-page JSON and full numerical catalogue export |
| Parameter space | 1D–3D grids over mass, width, couplings, coupling ratio and electron branching ratio; evidence-gated region labels; unevaluated points remain explicitly unknown |
| Nuclear Atlas | Validated version 1.x JSON import by path or file picker, including Unicode paths; source/provenance, nullable unknown fields, energy units and isotope nucleon-count checks; no nuclear transition records are bundled |
| Fifth Force | Scalar, pseudoscalar, vector and axial-vector mediator definitions; static central Yukawa potentials for scalar/vector only; spin-dependent cases explicitly unsupported; V_ee, V_pp, V_pn and V_nn curves from the user's couplings (pairs without a coupling are listed, not drawn), default range 0.01 λ to 10 λ with λ computed from the mass, linear or logarithmic axes (\|V\| with the sign in the legend), hover readout, CSV/SVG export |
| Experiment Designer | Ranks user-entered configurations; compares known-background power with finite-control (on/off) power, transfer bounds, background stress and control sample sizing across up to five exposures. No experimental rates are assumed for a candidate. |
| Persistence and reports | Versioned `.x17project` save/open, simulation manifest JSON, report JSON/CSV with independent session analyses, summary copy and truth-level simulation mass SVG; no event payload, analysis payload or external dataset restoration |
| Consistency and validation | Physics consistency engine in X17 Explorer (mass, width, branching ratio, e⁺e⁻ threshold, couplings, Γ_ee ≤ Γ, truth-level four-momentum conservation and mass recovery, finite output) with Valid / Warning / Invalid / Not evaluated; seeded scientific validation suite in Settings (conservation, invariant mass, Lorentz invariance, Monte Carlo convergence, analytic limits) with measured values and PASS/FAIL tolerances |
| Diagnostics | In-memory session log (Trace, Debug, Info, Warning, Error, Critical; latest 2,000 entries) fed by the application, simulation, validation and parameter controllers; optional Settings console with level filter, copy to clipboard and clear; nothing is written to disk |
| Resources | Settings shows CPU worker capacity, measured process working set/peak working set and estimated retained-event memory; no GPU backend is claimed |
| Tests | Discovery-planning and control-region verification results are documented in [VALIDATION.md](VALIDATION.md). Earlier full-suite and research/export runs are also recorded there. |

The Event Simulator runs the Monte Carlo engine off the UI thread, with configurable event count, seed
and worker count; it displays progress, event rate, elapsed time, estimated time remaining, cancellation
and a result summary. Angular sampling is either the labeled isotropic phase-space approximation or a
spin model that uses the configured X17 J^P (scalar, pseudoscalar, vector, axial vector) and a selected
polarization; the parent can be at rest or carry a kinetic energy along lab +z or in a random direction.
An optional simplified parametric detector (user-entered resolutions, polar acceptance, one editable dead
region, kinetic-energy threshold, per-lepton efficiency) produces detector-level events next to the
truth-level ones and reports how many events were lost at each stage. Charts cover the electron polar
cosine, reconstructed e⁺e⁻ invariant mass, opening angle and 2D electron-vs-positron energy or
mass-vs-opening-angle maps; with a detector, 1D charts overlay truth and detector level. They support
axis scaling, series visibility, pan/zoom, tooltips, and CSV/SVG/PNG export. The detector is not a
transport simulation and its parameters are user input, not a real apparatus. No raw experimental event
sample is provided. Displayed scientific values carry provenance or an explicit not-evaluated status.

X17 Explorer shows a physics-consistency report for the applied hypothesis and the last simulation;
checks whose inputs are not configured are reported as *Not evaluated*, never filled with a default.
Settings runs a reproducible validation suite of the engine (fixed seed 17) and lists each measured
figure of merit with its PASS and FAIL tolerances. These checks validate the implementation, not the
existence of X17 ([PHYSICS.md](PHYSICS.md) §15).

Settings also offers an optional diagnostic console (hidden by default). It lists the session log newest
first, with a minimum level filter (Info by default), and can copy the filtered log, oldest first, to the
clipboard or clear it. Entries record runs started, completed, cancelled or rejected (with their seed,
event count, mass and sampling model), applied or rejected parameters, validation results, restored
projects, navigation (Trace) and unhandled exceptions (Critical). The log lives in memory only and is
never saved automatically.

The Dashboard and Results pages show the current session's independent research, peak-search, joint-spectrum and replication analyses.
Results can copy a scientific summary, include these analyses in JSON/CSV reports, and save a truth-level
mass histogram as SVG after a simulation. Workspace-wide fit, uncertainty, systematic, constraint and
significance outputs remain unavailable: a completed independent analysis does not evaluate the current
workspace hypothesis. Project files retain configuration and run metadata, not event or analysis
payloads; imported dataset references are not automatically loaded. Theme preference is stored in
`%LOCALAPPDATA%\X17ForceLab\settings.ini`.

Data Explorer displays the three sourced published masses by default. Select imported nuclear
transitions or simulated events to inspect those separate sources, with explicit missing-value labels.
Previous/Next navigate 100-record pages; **Export displayed page (JSON)** saves only that page, with
source, version, provenance, offset and total record count. Nuclear Atlas accepts file-picker or typed
paths, including non-ASCII names.

Select **Bundled evidence catalogue** to inspect all 17 source-pinned numerical summary/table records,
including null results and theoretical alternatives. **Export full bundled evidence (JSON)** saves
the entire catalogue with numerical values, nullable uncertainties, source locations and limitations,
regardless of the current view. It is compiled into the application and needs no download or source
checkout at runtime. This is a curated, **non-exhaustive** collection, not all worldwide experimental
data; raw detector events and reusable experimental likelihoods are not included.

The IPC page is an explicitly approximate, user-parameterized prototype. It visualizes a relative
pair-mass spectrum and does not provide an absolute conversion coefficient or a validated nuclear
prediction. The current E1 and M1 parameterizations share a shape; more accurate nuclear amplitudes,
transition data and detector-response models remain future work.

The Parameter Space page generates 1D, 2D and 3D scan grids with validated physical parameter bounds.
It does not load experimental constraints, so grid points are always marked UNKNOWN / NOT EVALUATED;
non-unknown classifications in the portable engine require an evidence label. The scan is a parameter
grid, not a fit or an exclusion result.

The Statistical Analysis page supports a fixed-background, single-bin Poisson example and seeded
pseudo-experiments that estimate empirical false-positive rates and power for fixed hypotheses.
Inputs are illustrative, not experimental data. It reports a signed fixed-model likelihood ratio and
an exact prespecified local tail probability; pseudo-experiment results are finite-simulation estimates
and repeatability is tied to the standard-library implementation. No arbitrary statistic is converted
to sigma or corrected for look-elsewhere effects. An additional inference panel reports exact Garwood
total-mean intervals, a proper Gamma-Poisson total-rate posterior, and a signal profile statistic with
an optional Gaussian background-normalization constraint. These are distinct single-bin models, not a
general fit or a detector-systematics treatment. Pseudo-experiments run on a cancellable worker.

The separate **binned peak search** supports Gaussian-constrained energy/angular scale, resolution,
efficiency and background-normalization nuisances, stat/syst uncertainty separation, profile and
Gauss-Hermite marginal likelihood scans, background-only test-statistic toys and a grid-based
look-elsewhere calibration. Typed counts are USER INPUT; generated counts remain SIMULATION.
Charts export CSV/SVG. Zero toy exceedances are a finite-sample estimate, not a zero true p-value
or a rigorous `1/N` upper bound.

### Recursive research with published measurements

On the **Dashboard**, select **Run all bundled analyses** to run the scientific analyses on the
bundled evidence with default settings. Statistical Analysis opens automatically with progress,
cancellation and the exportable report. If research is already running, the button opens that run
instead of starting another. Searches that require imported count spectra are separate.
To change the settings before a run, use **Statistical Analysis → Run recursive research and tests**.
The first panel displays three
real, version-pinned **published mass estimates** (Be-8, He-4, C-12), their statistical/systematic
errors and source URLs, plus the NA64 context and catalogue scope. The complete catalogue is available
in Data Explorer and the finished research report. These are published summaries,
**not raw experimental events** and not independent confirmations; the Standard Model alternative
is explicitly labelled THEORY.

The button runs a cancellable, bounded recursive common-mass fit; an analytic cross-check;
three systematic-correlation scenarios; three leave-one-out fits; an extended exploration of all
17 catalogue records; and the five existing physics engine validations. It stops at a numerical tolerance or depth limit, **never at a desired
significance**. Boundary/depth-limit results suppress the calibrated compatibility p-value.
The report includes all scenarios, the recursive trace and measured test tolerances; **Export
research report** saves it as text. It is not automatically stored in project files.

The extended exploration retains all **36 family/correlation fits**, using one estimate per nucleus
rather than double-counting alternative analyses. It also scans **121 logarithmically spaced
electron couplings per benchmark by default**, separately for NA64 and FASER, with configurable
bounds and point count. These use `epsilon_e = g_e / electric charge`, not the workspace's `g_e`.
Each audit entry explains its numerical use or why no compatible likelihood is implemented. An
uncovered coupling is **not** an allowed or confirmed fifth force; benchmark assumptions and
boundary limitations remain visible.

The report also compares all three pairs of baseline masses, accounting for the assumed systematic
correlation. Separately, it converts the reported He-4 lifetime into a conditional total width and
proper decay length, including the transformed uncertainty endpoints. This decay length is not the
range of a fifth force. Neither diagnostic adds an independent observation to the fit.
At a fixed 17 MeV/c² the same lifetime gives a conditional ceiling on the electron coupling for
each of the four spin/parity models. The opening coverage guide identifies the data still needed
to test backgrounds, distinguish spins, establish independent replication, or test a force directly.

The coverage guide shows the actual PASS, WARNING and FAIL totals for the five executed physics
checks. Questions that cannot be evaluated from the bundled inputs are labelled **EXPERIMENTAL DATA
REQUIRED**, not failed or skipped software tests. Their missing measurements and calibrations are
listed explicitly; rerunning software tests or substituting simulated data cannot establish those
experimental claims. [EXPERIMENTAL_DATA_SOURCES.md](EXPERIMENTAL_DATA_SOURCES.md) records
the public-source search and the exact fields to request from collaborations.

This tests conditional consistency and software behavior, **not the existence of X17**. Missing raw
spectra, detector-response data and inter-experiment covariances are not invented. The data sources,
formulas and limitations are documented in [PHYSICS.md](PHYSICS.md#recursive-research-on-published-mass-estimates).

The same report checks the photonic selection used in FASER's reinterpretation against the
[original counts (Tables 4 and 6)](https://arxiv.org/html/2410.10363v1#S8.T6).
Four control regions are compared to their published predictions. In the signal region, one event
was observed for a background prediction of 0.44 +/- 0.39; a simplified one-bin cross-check gives
sqrt(q0) = 0.612, consistent with the paper's rounded 0.6. This is not a new experiment or a
reproduction of FASER's coupling limits. The counts, uncertainties and source are in the catalogue export.

### Planning a more sensitive search

Select **Dashboard → Plan discovery sensitivity**, add a candidate with sourced H0 and total H1
predicted yields, then select that candidate in the list and press **Evaluate discovery power**.
The planner tests up to five doubling exposures within the existing design constraints. It reports
the exact single-count rejection threshold, false-alarm probability and chance of detecting the
assumed excess at each exposure. Alpha, target power and an assumed background stress are editable.
An incorrectly predicted background can make false alarms exceed alpha; this is shown explicitly.

Enter a control yield, a signal/control background ratio and, if justified, a hard upper margin
on that ratio. The report keeps the original fixed-background columns and adds the false-alarm
probability and power for two finite independent counts. Rows with an expected joint total above
256 are explicitly unavailable for this comparison. For data already collected, use
**Statistical Analysis → Test observed signal and control counts** instead. This separate test accepts
integer counts (combined total up to 1024) and reports local excess probabilities, not prospective power.

This is prospective planning from user inputs, not analysis of observed events or a guarantee of
discovery. Choose the count region and stopping rule before examining signal-region data. Multiple
mass hypotheses require a separate global calibration, and real detector/background uncertainties
still need experimental validation. The displayed report retains its input snapshot and can be
selected/copied; it is not saved in project files. Details: [PHYSICS.md](PHYSICS.md#prospective-discovery-power-and-background-stress).

### Testing a prediction on independent data

Select **Dashboard → Prepare independent replication**, then open **Independent replication** at the
top of Statistical Analysis. Prepare the two separate JSON files described in
[DATA_FORMAT.md](DATA_FORMAT.md#11-independent-replication-protocol).

1. Before inspecting the replication counts, choose the sample IDs, selections, fixed exposures,
   justified background-transfer bounds, minimum predicted signal/background and family alpha.
   Import the **count-free protocol**, confirm the counts are unseen, then **Freeze prediction protocol**.
2. **Export frozen protocol**. Only a successful export enables observation import. Register this
   file externally before unblinding: the application's local lock and system-clock timestamp are
   not certified preregistration or proof that nobody has inspected the data.
3. Import the independent counts and **Test independent replication**. Every planned channel must
   be present, with matching sample, selection and exposure. The app tests both excess above
   background and deficit below the minimum prediction, correcting all `2 x channels` comparisons
   with Bonferroni. Bounds are hard limits, not one-sigma errors; signal in the control is unsupported.
4. **Export replication report** preserves the complete plan, observations, source/provenance,
   both probabilities and all negative outcomes. Results also includes it in session exports.

The plan cannot be replaced and the completed analysis cannot be rerun within that application
session. Navigation preserves it. Exported protocol JSON can be reused after restart, but a new
local freeze does **not** establish earlier blinding or license repeated confirmatory tests;
project files do not restore this lock. Validation failures produce no partial statistical result.

This is a falsifiable **count prediction**, not a fit of detector response or an identification of
X17. Non-rejection is not confirmation, and rejecting the minimum prediction does not exclude all
particle models. Real spectra, independently calibrated response/backgrounds and spin/force
measurements remain necessary. See [the statistical model](PHYSICS.md#independent-replication-with-a-frozen-count-prediction).

### Remaining limitations

The broader specification is not fully implemented: there is no arbitrary experimental-likelihood
combination with cross-dataset covariance or X17 production/coupling constraints, automatic crash
recovery, central job queue or GPU compute backend. The joint-spectrum models below are conditional on
their supplied assumptions, not automatically validated for any particular experiment. Session analyses require explicit export;
project files do not preserve them. IPC and detector approximations and unsupported spin-dependent
Yukawa interactions retain their existing disclosures.

### Joint spectrum search with imported counts

Open **Statistical Analysis → Joint binned-spectrum search**, browse to a JSON file in the
[documented format](DATA_FORMAT.md#10-joint-binned-spectrum-input-and-report), select a mass
grid and null-toy budget, then press **Import and run joint spectrum search**.
The input must contain 2-8 disjoint count spectra with sources, versions, provenance, all five
systematic uncertainties and an explicit basis for independent samples/systematics.
Missing information is not filled from the published-mass catalogue.

The fit shares a peak mass but gives each channel its own nonnegative signal strength and nuisance
parameters. It sums log likelihoods, not significances. Null pseudo-experiments are refitted on the
same mass grid to calibrate its maximum. Original format 1.0 compares exponential background versus
background plus a Gaussian peak, **not the full Standard Model versus a validated X17 model**.
Overlapping sample identifiers, declared correlations, weighted/fitted yields and malformed inputs
are rejected. Any failed fit aborts the result rather than dropping inconvenient toys.

**Format 1.1** additionally accepts externally supplied true-bin background and signal predictions
with a sourced detector-response matrix. Reconstructed predictions are obtained by forward folding,
retaining bin migration and lost events; efficiencies are never silently renormalized to one.
Supply a signal template for **every** requested mass point: missing masses are rejected, not
interpolated. Parametric and folded channels can coexist. Calibration inputs must be declared
separate from the observed samples and each other; overlapping identifiers are rejected.

These are **fixed matrix and shape** calculations. Only the supplied signal-efficiency and
background-normalization uncertainties are propagated; the three shape-uncertainty entries must
be explicitly zero. Calibration/template statistical errors, response variations and shared
covariance remain unsupported, never inferred from missing fields. Source labels are preserved
without authenticating their validity. The report shows nominal and fitted expectations beside
each observed bin, plus accepted yields and signal efficiency for folded models. This diagnostic
table is not a calibrated goodness-of-fit test.
See the [complete response-format example](DATA_FORMAT.md#response-folded-models-format-11).

**Export joint search report** retains the full input JSON, all mass points, fitted pulls, null
maxima, response matrices/templates, seed and assumptions. Results and Dashboard also show this
independent analysis. No calibrated mass interval or Gaussian discovery significance is inferred; zero toy exceedances include a
finite one-sided 95% upper bound. The maximum toy budget cannot substantiate a five-sigma tail.
Actual experimental spectra are not supplied. Simulation examples and passing software tests cannot
establish X17 or a fifth force; replication, background/response validation and particle identification
remain experimental requirements.

## Quick start

Requirements: Windows 11 (x64), Visual Studio 2026 (or Build Tools) with *Desktop development with C++*,
MSVC v145, Windows SDK 10.0.26100, and the Windows App Runtime 2.7 installed. Details in
[BUILDING.md](BUILDING.md).

```powershell
.\scripts\build.ps1                  # restore, build Debug|x64, run unit tests
.\scripts\build.ps1 -Configuration Release -Run
.\scripts\ui-smoke.ps1               # UI Automation smoke test of the built application
```

In VS Code: *Terminal → Run Build Task* (default: Debug x64 + tests), or the *X17 Force Lab (Debug x64)*
launch configuration.

## Documentation

| Document | Content |
|---|---|
| [BUILDING.md](BUILDING.md) | Toolchain, dependencies, build and test commands, output layout |
| [ARCHITECTURE.md](ARCHITECTURE.md) | MVC layers, projects, namespaces, navigation, documented API substitutions |
| [PHYSICS.md](PHYSICS.md) | Every implemented equation with units, assumptions, provenance and limitations |
| [VALIDATION.md](VALIDATION.md) | Test inventory, tolerances, reproducibility, phase results |
| [DATA_FORMAT.md](DATA_FORMAT.md) | Provenance model, nuclear JSON, project, manifest and report formats |
| [CONTRIBUTING.md](CONTRIBUTING.md) | Coding rules, scientific integrity rules, phase workflow |

The full English specification is in [X17_FORCE_LAB_SPEC_EN.txt](../X17_FORCE_LAB_SPEC_EN.txt).

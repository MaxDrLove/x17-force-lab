# Architecture

## Layers (MVC)

```
 View         X17ForceLab.exe     src/app, src/views        WinUI 3 XAML + C++/WinRT code-behind (display only)
   │ calls
 Controller   x17app.lib          src/controllers           validation, formatting, navigation, state changes
   │ reads / writes
 Model        x17app.lib          src/models                workspace state: X17 hypothesis, statuses, settings
   │ uses
 Engine       x17physics.lib      src/core, src/physics,    units, provenance, constants, kinematics,
                                  src/statistics, src/optimization, src/data, src/diagnostics, src/utils statistics, scans, data and consistency validation (no Windows / WinRT dependency)
```

Rules:

* **No scientific logic in code-behind.** Pages read controller output, such as `DashboardSnapshot`,
  `ValidationMessage`, `DerivedPreview` and `SimulationSnapshot`, and render it. The Event Simulator
  submits work to `SimulationController` and polls its thread-safe snapshot on a UI dispatcher timer.
  The IPC page passes view input to `IpcController` and renders its returned spectrum. Every number,
  unit and provenance label shown in the UI comes from a model or a controller result.
* `x17physics` and `x17app` are portable standard C++23 static libraries with no WinRT dependency. They
  are fully covered by `x17tests` without starting the UI.
* Physics functions return `std::expected<T, PhysicsError>` for data-dependent failures. Exceptions are
  reserved for programming and system errors.
* `x17::visualization` provides portable chart data (1D series, overlaid histograms with shared bins
  and out-of-axis counts, 2D grids with a colour scale), axis transforms, interactions and CSV/SVG
  serialization. `views/ChartRenderer` is the single WinUI renderer for these models; the Event
  Simulator and IPC pages use it. Charting does not add detector effects or reinterpret provenance.
* `x17::physics::DecayAngularModel` turns a J^P (`BosonSpinParity`) and a `PolarizationState` into the
  normalized X17 → e⁺e⁻ angular density and tree-level partial width. `X17Model` (`VectorX17`,
  `AxialVectorX17`, `ScalarX17`, `PseudoScalarX17`) and `Particle` (`Electron`, `Positron`, `Nucleus`)
  wrap the boson and particle parameters with validated construction.
* `x17::simulation::MonteCarloEngine` samples decays with the selected angular model and parent
  kinematics. `DetectorModel` applies the simplified parametric response with its own random stream, so
  the truth-level sample is identical with and without a detector. `EventObservables` extracts pair
  observables at truth or detector level; `Experiment` converts a reaction, model and detector into
  engine options. `models::SimulationSettings` holds the simulator choices; `SimulationController`
  validates them against the configured hypothesis before starting a run and records them in the
  workspace.
* `IPCModel` keeps the prototype's recoil phase space, pair-creation factor, transition-amplitude
  parameterization, nuclear form factor and constant detector acceptance as separate components behind
  a typed, replaceable API. Its output is explicitly a relative parametric spectrum, not a rate.
* `x17::statistics` provides the portable Poisson log-likelihood, fixed-hypothesis comparison, exact
  one-sided Poisson tail, Pearson chi-square and seeded fixed-model pseudo-experiments.
  `StatisticalController` validates the page inputs and returns the calculation results; it never
  labels the local p-value or empirical rejection rate as global significance.
  `Systematics` adds the explicitly parametric binned peak search: constrained fits, nuisance profiles,
  Gauss-Hermite marginalization and null-toy calibration on a specified mass grid.
  `MassResearch` derives its baseline from `data::EvidenceCatalogue` and implements the covariance
  model, bounded recursion and source-preserving report. `EvidenceResearch` audits every catalogue
  record, enumerates alternative family/correlation fits without stacking same-family observations,
  and separately evaluates published benchmark coupling intervals.
  `StatisticalController::runResearch` composes `MassResearch`, `EvidenceResearch` and `ValidationSuite`
  on a separate cancellable `BackgroundJob` (progress ranges 0-20%, 20-75%, 75-100%); it does not mutate
  the workspace hypothesis, fabricate events or treat numerical PASS results as experimental evidence.
  `GlobalFitEngine` adds bounded spectrum JSON parsing/loading and a joint likelihood on a common
  mass grid. It reuses `fitPeakSearch` for each channel and `generateBackgroundToy`, a wrapper around
  the existing null/auxiliary sampler, with separate toy/channel streams. `runGlobalFit` validates UI
  integer fields and runs import, fitting, calibration and report generation in its own `BackgroundJob`.
  Inputs declaring shared systematics or overlapping sample identifiers are rejected; no general
  correlated experimental-likelihood engine is claimed.
  The Statistical Analysis page polls all four job snapshots on one timer and exports immutable
  research and joint-search reports through a window-owned file picker. Reports survive navigation in the controller,
  but only explicitly exported reports survive application restart.
* `x17::optimization::ParameterSpaceExplorer` generates bounded 1D–7D grids over the supported X17
  parameters. Points default to *Unknown / Not evaluated*; a classified point requires an evidence
  label. The current UI has no experimental constraints and therefore never produces an allowed,
  disfavored or excluded region.
* `x17::data::NuclearAtlas` parses versioned 1.x JSON datasets with source/provenance metadata,
  explicit nullable fields, MeV validation, nucleon-count checks and bounded file/record sizes. The
  Nuclear Atlas controller replaces its loaded dataset only on success and clears stale data on error;
  no nuclear records are bundled.
* `x17::data::EvidenceCatalogue` is the single compiled source of truth for 17 version-pinned numerical
  summary/table records, including contrary results and THEORY. Typed optional uncertainties and
  record-specific limitations survive both text and JSON serialization. No network or external data
  file is required. `baselineMass` selects the original three records without duplicating their values.
* `DataExplorerController::page` builds a bounded, 100-record view of the baseline masses,
  the loaded nuclear dataset, the latest simulation or the evidence catalogue. It keeps sources separate and unavailable
  values explicit; `json` exports only the displayed records with pagination metadata.
  The page owns navigation and file-picker actions, not scientific calculations. A distinct full
  catalogue export uses `evidenceCatalogueJson`, independent of the selected view and pagination.
* `ApplicationController::sessionAnalyses` exposes independent research, peak-search and joint-spectrum worker
  snapshots to Dashboard and Results. `summaryText` supplies clipboard text; `simulationFigureSvg`
  uses the shared histogram/SVG builders on retained truth-level events. `ProjectFile::reportJson`
  and `reportCsv` accept these optional sections without altering the project file format.
  A workspace hypothesis change does not relabel an earlier analysis as a fit of that hypothesis.
  Joint-fit results retain the complete input snapshot; unsuccessful reruns clear the old result.
  These jobs do not promote workspace fit/particle-status fields or persist payloads in project files.
* `x17::physics::ForceMediator` provides generic scalar, pseudoscalar, vector and axial-vector models.
  `YukawaPotential` computes only the static central scalar/vector potential; spin-dependent
  pseudoscalar/axial-vector interactions report an explicit unsupported-model error.
  `controllers::FifthForceController::potentialCurves` samples V_ee, V_pp, V_pn and V_nn from the
  user's couplings (a pair with a missing coupling carries the reason instead of values) and
  `potentialChart` builds the `visualization::Chart` with linear or logarithmic axes; the page only
  renders it, so a scale change rebuilds the chart without recomputing the curves.
* `x17::optimization::ExperimentDesigner` ranks a bounded set of user-entered candidate configurations
  using supplied H0/H1 Poisson yields and configurable constraints. It does not derive predictions from
  isotope, beam or detector parameters; its results retain the user-provided prediction-basis note.
* `services::BackgroundJob` owns cancellable calculation workers and synchronized progress/result
  snapshots. The Statistical Analysis page polls its worker on a dispatcher timer; cancellation never
  publishes an incomplete estimate. Profile and Gamma-Poisson inference remain portable engine calls.
* `x17::diagnostics::PhysicsConsistencyEngine` grades a portable `ConsistencyInput` (hypothesis values
  and an optional `MonteCarloResult`) as Valid, Warning, Invalid or Not evaluated, with an explanation
  per check; it never substitutes a value for an unconfigured input. `ValidationSuite` runs five seeded
  validations, each with a measured figure of merit and stated PASS/FAIL tolerances.
  `ValidationController` builds the consistency input from the workspace and the last simulation, and
  runs the suite on a `BackgroundJob`. X17 Explorer renders the consistency report; Settings runs the
  suite and polls its snapshot on a dispatcher timer.
* `x17::core::Logger` is a thread-safe, bounded in-memory log (ring buffer, 2,000 entries by default)
  with six levels (Trace, Debug, Info, Warning, Error, Critical), a minimum level, monotonic sequence
  numbers and an optional sink. `log` is `noexcept`: a formatting or allocation failure drops the entry
  (counted by `droppedCount`) instead of changing the outcome of the caller, for instance a worker that
  has completed a run. `ApplicationController` owns the logger, declared before the workspace and the
  controllers so it outlives their worker threads, and passes a `Logger*` to `SimulationController`,
  `ValidationController` and `X17ParametersController` (optional, `nullptr` disables logging).
  `App` adds startup, theme loading and unhandled-exception entries and, when a debugger is attached,
  mirrors entries to `OutputDebugStringW`; `MainWindow` logs navigation at Trace level. The Settings
  diagnostic console polls `lastSequence()` on a 500 ms dispatcher timer only while it is shown.
  Settings also samples Windows process working-set counters on request and shows CPU worker
  capacity and estimated retained-event memory. This resource display is not a GPU backend or
  central job scheduler.

## Projects (`X17ForceLab.sln`)

| Project | Type | Content | Depends on |
|---|---|---|---|
| `src/x17physics.vcxproj` | static lib | `core/` (Units, Provenance, Validation, Version, Namespaces, Logger), `physics/` (Constants, Vector3, FourVector, TwoBodyDecay, InteractionRange, ForceMediator, YukawaPotential, IPCModel, DecayModel, Particle, X17Model, PhysicsError), `simulation/` (MonteCarloEngine, DetectorModel, EventObservables, Experiment), `statistics/` (Poisson inference, Systematics, MassResearch, EvidenceResearch, GlobalFit), `optimization/` (parameter-space scans and experiment design), `data/` (nuclear atlas JSON parser, EvidenceCatalogue), `diagnostics/` (PhysicsConsistencyEngine, ValidationSuite), `visualization/` (chart models, builders, viewport, exports), `utils/` (FloatCompare, Format) | nlohmann-json |
| `src/x17app.vcxproj` | static lib | `models/` (X17Hypothesis, HypothesisStatus, SimulationSettings, Workspace), `controllers/` (Application, Navigation, Dashboard, IPC, Simulation, Statistics, ParameterSpace, Experiment Designer, Nuclear Atlas, Data Explorer, Fifth Force, X17Parameters, Settings, Validation), `persistence/` (project files, reports, local theme preference) | x17physics |
| `src/X17ForceLab.vcxproj` | WinUI 3 desktop exe (unpackaged) | `app/` (App, MainWindow, ShellContext, PageHost), `views/` (13 pages, PageCommon, ChartRenderer) | x17app, x17physics |
| `tests/x17tests.vcxproj` | console exe (Catch2) | `tests/physics` (including IPC, Yukawa potential and decay angular models), `tests/simulation` (including spin sampling and detector response), `tests/statistics`, `tests/optimization` (parameter scans and experiment design), `tests/data` (nuclear atlas and project files), `tests/diagnostics` (consistency engine, validation suite and controller), `tests/core` (logger), `tests/unit`, `tests/visualization` | x17app, x17physics |

Shared settings live in `Directory.Build.props` (output layout, version 0.1.0) and `msbuild/X17.Cpp.props`
(C++23, `/W4 /WX`, `/permissive-`, `/utf-8`).

## Namespaces and folders (`src/core/Namespaces.h`)

| Namespace | Folder | Phase |
|---|---|---|
| `x17::core` | `src/core` | 1; diagnostics logging (`Logger`) |
| `x17::physics` | `src/physics` | 1 (kinematics, constants, range), 3 (two-body e⁺e⁻ decay kinematics), 6 (approximate IPC spectrum); mediator and Yukawa models later |
| `x17::models` | `src/models` | 1 |
| `x17::controllers` | `src/controllers` | 1 |
| `x17::utils` | `src/utils` | 1 |
| `x17::simulation` | `src/simulation` | 4 (reproducible Monte Carlo e⁺e⁻ event generation), simulator extension (spin/polarization sampling, moving parent, parametric detector, observables) |
| `x17::visualization` | `src/visualization` | 5 (view-independent chart data) |
| `x17::statistics` | `src/statistics` | 7 |
| `x17::optimization` | `src/optimization` | 8 (parameter-space scans), 11 (experiment design) |
| `x17::data` | `src/data` | 9 (versioned nuclear transition dataset parser); compiled offline evidence catalogue |
| `x17::persistence` | `src/persistence` | 12 (`.x17project`, manifests, export) |
| `x17::diagnostics` | `src/diagnostics` | simulator extension (physics consistency engine, scientific validation suite); the session log is `x17::core::Logger` |
| `x17::services` | `src/services` | cancellable `BackgroundJob` workers; no central job queue or GPU backend |
| `winrt::X17ForceLab` | `src/app`, `src/views` | 1 (App, MainWindow, ShellContext, 13 pages) |
| `x17::views` | `src/views`, `src/app/PageHost.h` | 1 (view helpers) |

Some folders are reserved for later phases. The implemented statistics tests include Poisson
inference, constrained systematics and sourced common-mass research.

## Composition and navigation

1. `App` (`src/app/App.xaml.cpp`) does the following:
   - sets the UI language to en-US;
   - owns the single `controllers::ApplicationController`, which is the composition root owning the
     `Workspace` model and all controllers;
   - creates `MainWindow`.
2. `MainWindow` sets up the window chrome:
   - Mica backdrop, `ExtendsContentIntoTitleBar` and the WinUI 3 `TitleBar` control, with the back
     button, pane toggle, page search and Ctrl+E shortcut;
   - a `NavigationView` built from `NavigationController::pages()`, the single catalogue of the 13 pages
     with their tags, titles, glyphs, sections, keywords and planned phases.
3. Each navigation passes a `ShellContext` as the `Frame.Navigate` parameter. `ShellContext` is a
   parameterless WinRT runtime class that wraps `views::ShellServices`:
   - the controller pointer;
   - `applyTheme`;
   - `navigateTo`.

   Pages retrieve the context in `OnNavigatedTo` through `views::shellServicesFrom(parameter)`. There is
   no global singleton.
4. Page search (`NavigationController::search`) is case-insensitive. Every search term must appear
   somewhere in the page's title, subtitle or keywords.
5. Back navigation uses the `Frame` back stack. The title-bar back button is enabled only when
   `CanGoBack()` is true.

## Implementation choices and substitutions

These differ from the literal wording of the specification, or depend on the toolchain. Each one
uses a stable alternative.

| Topic | Choice | Reason |
|---|---|---|
| C++ standard | `/std:c++23preview` (`_MSVC_LANG` 202302) | MSVC 14.51 exposes C++23 only through this switch |
| Build system | MSBuild `.vcxproj` + `.sln` (no CMake) | the specification allows it; WinUI 3 XAML compilation is first-class in MSBuild |
| Windows App SDK | 2.7.0 component NuGet packages (`Base`, `Foundation`, `InteractiveExperiences`, `Runtime`, `WinUI`) instead of the metapackage | with `packages.config`, `nuget restore` restores only the listed packages and does not resolve dependencies, so each required component package is listed explicitly |
| Deployment | unpackaged, framework-dependent (`WindowsPackageType=None`) | runs directly from `build\bin`; MSIX packaging is planned for the release phase |
| Page → controller access | `ShellContext` navigation parameter | the XAML compiler explicitly instantiates `PageT<Page>`, so pages cannot implement an extra COM interface |
| Window handle (DPI sizing) | `IWindowNative::get_WindowHandle` | `GetWindowFromWindowId` is not exposed in the referenced winmd |
| Settings cards | `Border` with `X17CardStyle` | WinUI 3 has no built-in `SettingsCard` (it ships in the separate Community Toolkit, which is not used) |
| Numeric input | `NumberBox` with an en-US `DecimalFormatter` | decimal point independent of the OS region; the UI is English |
| UI language | `ApplicationLanguages::PrimaryLanguageOverride("en-US")` | built-in control strings (for example "Back") would otherwise follow the OS display language |
| Theme | loaded and saved through `%LOCALAPPDATA%\X17ForceLab\settings.ini` | explicit local file storage is used by this unpackaged WinUI app; replacement is atomic |
| Results export | project save/open, manifest JSON, report JSON/CSV with session analyses, clipboard summary and simulation mass SVG | event/analysis payloads and external dataset files are not included in project files |
| ARM64 | configured in every project, not built locally | ARM64 MSVC tools are not installed on the development machine |

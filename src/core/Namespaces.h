#pragma once

// Namespace map of X17 Force Lab. Each namespace corresponds to one folder in src/.
// Namespaces are declared here so that the architecture is explicit even before a
// module receives its first implementation (see docs/ARCHITECTURE.md).
//
// MODEL layer (no WinUI dependency; built into x17physics.lib / x17app.lib)
//   x17::core           strong units, provenance, version/build info, error types
//   x17::physics        kinematics, constants, IPC model, mediator/X17 models, Yukawa
//   x17::simulation     Monte-Carlo engine, event generation, detector simulation   (Phase 4)
//   x17::statistics     Poisson likelihoods, tests, seeded pseudo-experiments       (Phase 7; initial scope)
//   x17::optimization   parameter scans, experiment-design optimisation          (Phase 8; Phase 11 later)
//   x17::data           provenance-tagged, versioned nuclear transition datasets (Phase 9)
//   x17::persistence    .x17project files, manifests, export                     (Phase 12)
//   x17::diagnostics    logging, validation suite, consistency engine
//   x17::visualization  view-independent chart data (bins, series, axes, provenance)  (Phase 5)
//   x17::utils          numeric helpers (floating-point comparison, formatting)
//   x17::models         application state shared by controllers (workspace, hypotheses)
//
// CONTROLLER layer (no WinUI dependency; x17app.lib)
//   x17::controllers    commands, validation, model -> display conversion, async orchestration
//   x17::services       infrastructure services used by controllers (jobs, files, clock)
//
// VIEW layer (WinUI 3 / XAML; X17ForceLab.exe)
//   winrt::X17ForceLab                     App, MainWindow, ShellContext and the 13 pages (DashboardPage, ...)
//   x17::views                             view helpers (ShellServices, badges, metric cards, headers)

namespace x17 {
namespace core {}
namespace physics {}
namespace simulation {}
namespace statistics {}
namespace optimization {}
namespace data {}
namespace persistence {}
namespace diagnostics {}
namespace visualization {}
namespace utils {}
namespace models {}
namespace controllers {}
namespace services {}
} // namespace x17

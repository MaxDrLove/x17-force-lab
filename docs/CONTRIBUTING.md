# Contributing

## Scientific integrity (non-negotiable)

1. **X17 is hypothetical.** No text, label, chart or report may present it as discovered or confirmed.
2. **Provenance on every value** ([DATA_FORMAT.md §1](DATA_FORMAT.md#1-provenance-model-implemented-in-memory)):
   - show the label as text, never as colour alone;
   - a computed value inherits the status of its inputs.
3. **No invented data.**
   - Experimental values need a cited source, and published constants need their reference (CODATA,
     PDG, …).
   - When a value is unknown, show *Not configured* / *Not run* / *Not evaluated*. Never show a
     placeholder number.
4. **Every implemented equation goes into [PHYSICS.md](PHYSICS.md)**, with its units, assumptions,
   provenance and limitations, in the same change.
5. **Never report a build or test result that was not actually produced** by running the command.

## Code rules

* C++23 (`/std:c++23preview`), `/W4 /WX`, `/permissive-`, `/utf-8`. New code must compile without
  warnings.
* Formatting follows `.editorconfig`: UTF-8 (with BOM for `.ps1`, so Windows PowerShell 5.1 reads them
  correctly), CRLF, 4-space indentation for C++ / XAML / MSBuild files, and 2 spaces for JSON.
* MVC separation ([ARCHITECTURE.md](ARCHITECTURE.md)):
  - **no scientific logic in code-behind**;
  - physics belongs in `x17physics`, and state and decisions in `x17app` controllers / models;
  - pages only bind and render controller output.
* Use the strong unit types (`core::Energy`, `core::Mass`, …) in every physics interface. Convert only
  through the documented helpers.
* Data-dependent failures return `std::expected<T, PhysicsError>` with a descriptive error.
  Validation returns `ValidationMessage`s with severity Valid / Warning / Invalid and an explanation.
* Accessibility:
  - every interactive control has an accessible name;
  - never set `AutomationProperties.Name` or `LabeledBy` on a TextBlock that displays a value, because
    they replace the value read by screen readers.
* All user-visible text is in English.

## Tests

* Every physics function needs:
  - analytic or cited reference values;
  - explicit tolerances;
  - error-path tests.

  Random tests use a fixed seed.
* Controller behaviour (validation, state changes, displayed text) is tested in `tests/unit` without the UI.
* UI changes must keep `scripts/ui-smoke.ps1` passing. Extend it when adding interactive behaviour.
* See [VALIDATION.md](VALIDATION.md) for the inventory, and update it when adding tests.

## Phase workflow

The specification defines 12 phases. At the end of each phase:

1. build (`.\scripts\build.ps1 -Configuration Debug` and `-Configuration Release`);
2. fix all errors and warnings;
3. run the unit tests;
4. fix any failing test (never weaken a tolerance to hide a defect);
5. launch the application and run `.\scripts\ui-smoke.ps1`;
6. verify the interface;
7. update the documentation, then continue with the next phase.

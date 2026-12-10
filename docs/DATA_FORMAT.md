# Data formats

> **Status:** versioned nuclear-transition JSON import, `.x17project` files, simulation manifests,
> scientific report JSON/CSV, research text reports, displayed-page JSON and full evidence catalogue
> exports are implemented, together with joint-spectrum JSON input, a CSV-count packager and complete text reports.
> The offline catalogue contains 17 source-pinned records, including the
> three baseline mass estimates, not raw experimental events.
> Project files do not persist simulation event or analysis payloads.

## 1. Provenance model (implemented, in memory)

Every displayed or stored value carries one of the labels defined in `src/core/Provenance.h`:

| Enum value | Label | Meaning |
|---|---|---|
| `ExperimentalData` | EXPERIMENTAL DATA | measured data with a documented source |
| `PublishedParameter` | PUBLISHED PARAMETER | value quoted from a publication or reference table |
| `HypotheticalParameter` | HYPOTHETICAL | assumption chosen by the user or by a default |
| `SimulatedData` | SIMULATION | produced by a simulation run of this software |
| `StatisticalResult` | STATISTICAL RESULT | output of a statistical procedure |
| `TheoreticalInterpretation` | THEORY | model-dependent interpretation or theory curve |
| `PhysicalConstant` | PHYSICAL CONSTANT | CODATA value or exact SI constant |
| `UserInput` | USER INPUT | entered by the user, not yet classified |
| `Computed` | COMPUTED | deterministic calculation from other labelled values; inherits their status |

Scientific model parameters are stored in memory as `models::TaggedValue<T> { value, provenance }`
(`src/models/X17Hypothesis.h`). File formats include provenance beside scientific parameter/result
values; configuration metadata such as theme and run status is not a scientific measurement.

## 2. General rules for every future format

* **No fictitious data.** Experimental values are loaded only from files that cite their source. The
  software never ships invented measurements.
* Each dataset records:
  - `provenance`: label plus citation, such as a DOI or URL;
  - `version`;
  - `uncertainties`: statistical and systematic, when known;
  - `metadata`.
* Units are explicit, using the engine conventions of [PHYSICS.md](PHYSICS.md): MeV, MeV/c, MeV/c²,
  fm, rad.
* Every file has a `formatVersion`. Readers reject unknown major versions instead of guessing.
* Text formats are UTF-8 JSON. Large binary payloads, such as event samples, may be stored in separate
  files and referenced by relative path and checksum.

## 3. Nuclear transitions (Phase 9) — versioned JSON

Required fields per transition (from the specification): `isotope`, `excitationEnergy`,
`initialSpinParity`, `finalSpinParity`, `transitionType`, `protonNumber`, `neutronNumber`.
The loader supports format version `1.x`, requires a non-empty dataset source and a dataset-level
`EXPERIMENTAL DATA`, `PUBLISHED PARAMETER` or `USER INPUT` provenance label, and rejects unknown major
versions. `USER INPUT` supports explicitly labelled assumptions/test fixtures; importing it never
promotes it to a measured or published value. Source metadata remains mandatory.
Each transition must include all fields. `excitationEnergy` must always be an object with `value`,
`unit` and `uncertainty`; unknown energy or uncertainty uses `null` inside that object, not in place of
the object. Unknown spin-parity or transition type also uses `null` and remains empty in memory. Energy units must be MeV,
energy and uncertainty values must be finite and non-negative, and the isotope mass number must equal
the proton plus neutron count. Files are limited to 10 MiB and 10,000 transitions. No nuclear-transition
dataset is shipped; the Nuclear Atlas page loads a user-supplied JSON path or a file chosen with its picker.
Windows paths are handled as native UTF-16, including non-ASCII file names.

```json
{
  "formatVersion": "1.0",
  "dataset": { "name": "<name>", "version": "<version>", "provenance": "PUBLISHED PARAMETER", "source": "<citation / DOI>" },
  "transitions": [
    {
      "isotope": "<symbol>",
      "protonNumber": 0,
      "neutronNumber": 0,
      "excitationEnergy": { "value": null, "unit": "MeV", "uncertainty": null },
      "initialSpinParity": null,
      "finalSpinParity": null,
      "transitionType": null
    }
  ]
}
```

The angle-bracketed strings above are schema placeholders, not scientific values. A field without a
provided value must use `null`; do not fill it with an estimate.

## 4. SimulationManifest (Phase 12) — JSON export

The Results page exports a manifest only when simulation metadata exists. It records the actual run
status, seed, requested/completed counts, software/compiler information, model version, X17 mass and
J^P, the angular sampling mode and polarization, the parent kinematics and the detector parameters of
that run. `detectorParameters` is `null` for a truth-level run. Fields not tracked by the current
simulator remain explicitly `null` (`gitCommit`, `datasetVersion`); `eventPayloadPersisted` is
`false`. This metadata alone does not reproduce an event sample or establish a detector-level result.
Runs saved before these settings existed are reported with the defaults they actually used
(isotropic sampling, parent at rest, no detector).

```json
{
  "formatVersion": "1.0",
  "software": { "name": "X17 Force Lab", "version": "0.1.0", "gitCommit": null },
  "createdUtc": "2026-01-01T00:00:00Z",
  "randomSeed": 17,
  "modelVersion": "1.0",
  "datasetVersion": null,
  "physicsParameters": {
    "x17": {
      "mass": { "value": 16.9, "unit": "MeV/c^2", "provenance": "HYPOTHETICAL" },
      "spinParity": "Vector"
    },
    "parentKinematics": { "kineticEnergyMeV": 0.0, "direction": "AlongLabZ", "provenance": "USER INPUT" }
  },
  "detectorParameters": {
    "model": "ParametricSimplified",
    "angularResolutionRad": 0.002,
    "relativeEnergyResolution": 0.02,
    "acceptanceMinPolarRad": 0.0,
    "acceptanceMaxPolarRad": 3.141592653589793,
    "efficiency": 0.9,
    "kineticEnergyThresholdMeV": 0.0,
    "deadRegions": [ { "thetaMinRad": 1.0, "thetaMaxRad": 1.2, "phiMinRad": -0.5, "phiMaxRad": 0.5 } ],
    "provenance": "USER INPUT"
  },
  "simulation": {
    "status": "Completed",
    "requestedEvents": 1000,
    "completedEvents": 1000,
    "resultPayloadAvailableInCurrentSession": true,
    "eventPayloadPersisted": false,
    "angularSampling": "SpinPolarizationModel",
    "polarization": "Longitudinal",
    "provenance": "SIMULATION"
  }
}
```

The example values illustrate the JSON shape only; the manifest exporter uses the run's actual values.
`angularSampling` is `IsotropicPhaseSpaceApproximation` or `SpinPolarizationModel`; `polarization` is
`Unpolarized`, `Longitudinal` or `Transverse`; `direction` is `AlongLabZ` or `IsotropicInLab`. Angles
are in radians, `relativeEnergyResolution` is sigma_E/E, and `model` names the simplified parametric
response (no transport simulation).

## 5. Project file `.x17project` (Phase 12) — JSON

Version `1.x` stores X17 model parameters with units and provenance, the Event Simulator settings,
user-entered experiment candidates, dataset-reference strings, theme preference, and simulation
metadata. It is UTF-8 JSON with a 5 MiB limit, at most 1000 dataset references, and the experiment
designer's candidate limit. Dataset files are referenced, not copied. Event records and analysis
payloads are not stored.

Top-level fields are `formatVersion`, `models`, `simulationSettings`, `experiments`,
`datasetReferences`, `layoutPreferences`, and `resultsMetadata`. `layoutPreferences.theme` is one of
`System`, `Light`, or `Dark`. Each non-null model value has `value`, `unit`, and `provenance`; absent
optional values are `null`. Experiment `eventCount` must be an integer. Readers reject unsupported
major versions, invalid units/provenance, invalid parameters, malformed records, and over-limit files.

`simulationSettings` holds `angularSampling`, `polarization`, `parentKineticEnergyMeV`,
`parentDirection` and `detector` (the object shown under `detectorParameters` in section 4, without
being a run record, or `null`). Only `angularSampling` is required, so files written before the other
fields existed load with their original meaning: unpolarized, parent at rest along lab +z, no
detector. The settings are validated against the saved J^P: a polarization other than `Unpolarized`
with a spin-0 hypothesis, a negative or non-finite kinetic energy, or invalid detector parameters
(section 9.3 of PHYSICS.md) reject the file. A detector may carry at most 64 dead regions; the Event
Simulator edits the first one and keeps the others unchanged. The settings are recorded in the
workspace when a run is started.

`resultsMetadata.lastSimulation` additionally records `settings` and `spinParity` of the last run
(`null` for runs saved before they existed), so that a later change of the configured hypothesis does
not rewrite the description of an earlier run.
On restore, configuration and candidate entries are restored, but referenced datasets are not opened.
Fit/hypothesis results and current-session event counts are reset; saved event counts and run status
remain metadata. A previously `Running` run becomes `Interrupted`, and restored result payloads are
marked unavailable.

The Settings page separately saves the theme choice to
`%LOCALAPPDATA%\X17ForceLab\settings.ini`, atomically replacing the preference file. Project files
are user-initiated saves; no automatic project recovery or event-payload recovery is claimed.

## 6. Export (Phase 12)

The Results page exports a scientific report as JSON or CSV. It includes model status, available
parameters with explicit units/provenance, dataset references, candidate prediction bases, and
simulation metadata (status, counts, seed, angular sampling mode and whether a detector response was
applied). Unrun analyses remain `Not run`, `Not available`, `Not modeled`, or
`Not calculated`; independent analyses do not fill the workspace-wide fit or significance fields.
CSV cells are quoted and use a `section,field,value,unit,provenance` header.

The Results exporter adds `sessionAnalyses` to JSON reports: an array of objects with `name`, `status`,
`details` and `provenance`. It contains the research report, latest peak-search job and joint-spectrum
search report when present.
CSV adds `Status` and `Details` rows under each analysis name. Each analysis uses its own recorded
inputs, not necessarily the workspace hypothesis. Reporting several analyses does not combine them
into one likelihood or establish a discovery.
These sections are export-only; they are not saved in `.x17project` files. The synchronous peak-fit
panel is not retained as a separate central report section.

**Copy summary** copies the workspace hypothesis, simulation metadata and available session analyses.
**Export simulation mass figure (SVG)** exports a truth-level mass histogram from retained events,
with event count, seed, run status and SIMULATION provenance. It is unavailable without an event
payload, including after opening a metadata-only project.

The Event Simulator separately exports chart CSV, SVG and PNG when a result exists. PNG captures the
visible chart title, provenance disclosure, plotted distribution and axis labels. For overlaid
histograms the CSV lists the bins of each visible series (column `series`: truth level, detector level)
with identical `x_min`/`x_max` edges; entries outside the axis range are not CSV rows, but the
on-screen legend and the SVG legend report them as "N below, M above axis". The SVG draws later series
as step outlines. HDF5 and ROOT exports are not implemented.

## 7. Data Explorer displayed-page export

Data Explorer keeps baseline published masses, the evidence catalogue, imported nuclear transitions and simulated events in
separate views. Each page contains at most 100 records; export never silently includes the other pages.
The UTF-8 JSON object has `formatVersion` (`1.0`), `title`, `source`, `version`, `provenance`,
`rowOffset` (zero-based), `totalRecords`, `exportedRecords`, `scope`, `columns` and `rows`.
Each row is an array of display strings matching the columns; units appear in the column names.
Missing fields are explicitly `Not provided` or `Not available`, not numerical zero.

Published mass records include publication/version identifiers, individual source URLs and separate
statistical/systematic errors. Simulated-event metadata includes the seed, completed/requested count
and completed/partial status. Detector energies are available only for reconstructed events.
This is an inspection export, not a restorable project or a lossless raw-event format.

## 8. Recursive research text report

The Statistical Analysis research export is the report displayed by the completed worker: pinned
publication sources, input interval/correlation assumptions, common-mass result, analytic cross-check,
correlation and leave-one-out scenarios, pairwise baseline mass differences with covariance-dependent
errors, recursive trace and five numerical physics validations with
measured values and tolerances. It also includes all 17 catalogue audit dispositions, every one of
the 36 family/correlation scenarios, the lifetime-derived total width, proper length and four
spin-specific coupling ceilings with transformed uncertainty endpoints, every coupling point and its benchmark-specific assessment,
and the complete catalogue with source locations and limitations. A coverage guide at the start
separates evaluated quantities, conditional conversions, context-only results and missing experimental tests.
Neither convergence nor a validation PASS establishes a discovery. Export is explicit; no automatic
restart persistence is claimed. See [PHYSICS.md](PHYSICS.md#recursive-research-on-published-mass-estimates).

## 9. Full bundled evidence catalogue export

**Export full bundled evidence (JSON)** is independent of the selected Data Explorer view, pagination,
imports and simulation state. Unlike section 7's display-string export, it exports typed numerical
values for every bundled record. The source of truth is compiled into `data/EvidenceCatalogue.cpp`;
there is no runtime download or dependency on a separate data file.

Top-level fields:

| Field | Meaning |
|---|---|
| `formatVersion`, `catalogueVersion` | Export format `1.0`; catalogue snapshot `1.1` |
| `scope` | Human-readable coverage, omissions and scientific limitations |
| `exhaustive` | `false`; this is not an inventory of all public X17 data |
| `records` | All 17 records, including null results and a theoretical alternative |

Every record has `id`, `experiment`, `channel`, `source` (version-pinned URL), `locator` (abstract,
section or table), `finding`, `limitations`, `provenance`, `massFamily`, `baselineMass`,
`mass`, `couplingExclusion`, `values` and `rawEventsBundled` (`false`).

* `mass` is `null` or an object containing numerical `value`, `statistical`, nullable `systematic`,
  and `unit` (`MeV/c^2`). A missing systematic uncertainty is not zero.
* `couplingExclusion` is `null` or contains numerical `lower`, `upper`, `benchmarkMassMeV`,
  `boundaries` (`open`), `coupling` (`epsilon_e = g_e / electric charge`) and `assumptions`.
* `values` contains objects with `name`, numerical `value`, `unit`, nullable `uncertainty` and
  `meaning`. Values may represent fitted yields, upper limits, scan sizes or published probabilities;
  their meaning must not be discarded. PADME's asymmetric probability errors are separate named
  numerical values. A limit's confidence level is not a measurement uncertainty.
* Empty `massFamily` means the record is not a mass alternative. Only `baselineMass: true` records
  supply the historical three-mass fit. THEORY provenance is preserved.
* Optional `countingReference` on the FASER record describes the underlying photonic sample.
  `source`, `controlTable`, `signalTable` and `luminosityInverseFb` identify the input. Each entry
  of `controls`, and the `signal` object, has `region`, integer `observed`, `expectedBackground` and
  `backgroundUncertainty` (events). These are table counts, not raw events or covariance data.

This is an export-only catalogue format, not a nuclear-transition import, project restoration or
experimental likelihood format. It includes numerical facts and paraphrased descriptions, not
article text or figures. The source inventory and interpretation rules are in
[PHYSICS.md](PHYSICS.md#offline-evidence-catalogue-and-extended-exploration).

## 10. Joint binned-spectrum input and report

**Statistical Analysis → Joint binned-spectrum search** accepts a typed native path or a JSON file
chosen with its picker, including Unicode names. `GlobalFitEngine` accepts formats `1.0` and `1.1`,
at most 2 MiB, 2-8 datasets, 1-1000 bins per dataset and at most 2000 bins in total.
Unknown schema/model fields are rejected, not silently ignored.

Required top-level fields are `formatVersion`, `independence` and `datasets`.
`independence.disjointSamples` and `independence.independentSystematics` must both be `true`;
`independence.basis` explains that declaration. This is not authentication of independence.
Shared constraints/covariances cannot be represented by this model.

Each dataset requires:

* Unique nonblank `id` and `sampleId`, plus nonblank `source`, `version`, `modelBasis`.
  These strings and the independence basis are each limited to 4096 bytes.
* `provenance`: `EXPERIMENTAL DATA`, `PUBLISHED PARAMETER`, `USER INPUT` or `SIMULATION`.
  Labels are retained, not authenticated or promoted.
* `metadata`: object containing at most 32 nonblank string-to-string entries, up to 4096 bytes per
  key/value; `{}` is allowed. It is preserved in the report.
* `massUnit`: exactly `MeV/c^2`; `countsKind`: exactly `unweighted-integer`.
* `binEdges`: finite strictly increasing edges satisfying the existing peak-model validation.
  `counts` has exactly one nonnegative JSON integer below 2^53 per bin. Weighted/background-subtracted
  yields, fitted yield estimates, fractional counts and missing values are not accepted as Poisson data.
* Parametric `model`: explicit `peakResolution`, `referenceOpeningAngleDegrees`, `expectedSignal`,
  `expectedBackground`, `backgroundSlope` and a five-element `relativeUncertainty` array.
  The mass comes from the requested common grid, not an input `peakMass` field.
  Format 1.1 can instead use the sourced response-folded model below.

The model fields use the same definitions and validation as the
[binned peak search](PHYSICS.md#binned-peak-search-with-systematic-uncertainties). Uncertainties are
fractions, **not percentages**, ordered energy scale, angular scale, resolution, efficiency,
background normalization. Every element must be finite in [0,1]; explicit zero fixes that nuisance.
Missing/null uncertainties are rejected, never converted to zero. The Gaussian signal yield is
defined before the bin-range cut; exponential-background yield is inside the bin range.

This complete example is **synthetic input for software exercises, not real measurements**:

```json
{
  "formatVersion": "1.0",
  "independence": {
    "disjointSamples": true,
    "independentSystematics": true,
    "basis": "Separate synthetic examples, not an experimental independence claim"
  },
  "datasets": [
    {
      "id": "synthetic-A",
      "sampleId": "synthetic-A",
      "source": "Documentation example; no real measurements",
      "version": "example-1",
      "provenance": "SIMULATION",
      "modelBasis": "Planted synthetic peak over a flat background",
      "metadata": { "purpose": "Software exercise only" },
      "massUnit": "MeV/c^2",
      "countsKind": "unweighted-integer",
      "binEdges": [14, 15, 16, 17, 18, 19, 20],
      "counts": [10, 10, 40, 40, 10, 10],
      "model": {
        "peakResolution": 0.4,
        "referenceOpeningAngleDegrees": 140,
        "expectedSignal": 60,
        "expectedBackground": 60,
        "backgroundSlope": 0,
        "relativeUncertainty": [0, 0, 0, 0, 0]
      }
    },
    {
      "id": "synthetic-B",
      "sampleId": "synthetic-B",
      "source": "Documentation example; no real measurements",
      "version": "example-1",
      "provenance": "SIMULATION",
      "modelBasis": "Planted synthetic peak over a flat background",
      "metadata": { "purpose": "Software exercise only" },
      "massUnit": "MeV/c^2",
      "countsKind": "unweighted-integer",
      "binEdges": [14, 15, 16, 17, 18, 19, 20],
      "counts": [10, 10, 40, 40, 10, 10],
      "model": {
        "peakResolution": 0.4,
        "referenceOpeningAngleDegrees": 140,
        "expectedSignal": 60,
        "expectedBackground": 60,
        "backgroundSlope": 0,
        "relativeUncertainty": [0, 0, 0, 0, 0]
      }
    }
  ]
}
```

Save it as UTF-8 JSON, import it, and try masses 16-18 MeV/c^2 with 5 points, 8 toys and seed 17.
Identical constructed spectra here do not claim independent measurements; real sample overlap must
be evaluated outside the software, even when identifiers differ.

The UI separately supplies the prespecified mass range, 2-101 grid points, 1-10000 null toys and
integer seed from 0 to 2^53-1. The mass range must fit inside every spectrum's bin range.
Total fit evaluations are bounded by `datasets * (massPoints + 1) * (toyCount + 1) <= 200000`.

**Export joint search report** saves UTF-8 text with settings, model/independence caveats, per-channel
best-fit strengths and nuisance pulls, all mass points, all null maxima, the finite-sample tail
estimate and a complete input JSON snapshot. The zero-exceedance bound is conditional on the fixed
generating model, not an X17 discovery limit. Results reports include this text in `sessionAnalyses`;
project files still do not restore these data or fits. Export the report before closing the app.

### Response-folded models (format 1.1)

Keep the same top-level independence declarations, dataset metadata, reconstructed `binEdges`
and integer observed `counts`. Set `formatVersion` to `"1.1"` and use `model.type` equal to
`"response-folded"` for each channel using this extension. Other channels may retain the
parametric model. All fields shown in the new `model` below are required; Gaussian resolution,
opening angle, exponential slope and scalar expected-yield fields are not accepted in that model.

This complete example mixes a folded channel with a parametric channel. **Every number is
synthetic; no experimental response or X17 prediction is supplied.**

```json
{
  "formatVersion": "1.1",
  "independence": {
    "disjointSamples": true,
    "independentSystematics": true,
    "basis": "Separate synthetic software fixtures, not authenticated experimental independence"
  },
  "datasets": [
    {
      "id": "synthetic-A",
      "sampleId": "synthetic-A",
      "source": "Documentation synthetic counts",
      "version": "example-1",
      "provenance": "SIMULATION",
      "modelBasis": "Asymmetric inefficient response and non-Gaussian synthetic true spectra",
      "metadata": {},
      "massUnit": "MeV/c^2",
      "countsKind": "unweighted-integer",
      "binEdges": [14, 16, 17, 20],
      "counts": [26, 101, 23],
      "model": {
        "type": "response-folded",
        "relativeUncertainty": [0, 0, 0, 0, 0],
        "calibration": {
          "disjointFromObserved": true,
          "sampleIds": ["synthetic-calibration-A"],
          "basis": "Constructed separately from the synthetic observations"
        },
        "response": {
          "source": "Documentation synthetic response matrix",
          "version": "matrix-example-1",
          "provenance": "SIMULATION",
          "uncertaintyTreatment": "fixed-matrix",
          "trueBinEdges": [14, 16, 18, 20],
          "probabilities": [[0.5, 0.1, 0], [0.2, 0.6, 0.1], [0, 0.1, 0.7]]
        },
        "background": {
          "source": "Synthetic background assumption, not a validated Standard Model calculation",
          "version": "background-example-1",
          "provenance": "THEORY",
          "expectedCounts": [20, 40, 10]
        },
        "signals": {
          "source": "Synthetic mass-dependent predictions, not an X17 production calculation",
          "version": "signal-example-1",
          "provenance": "THEORY",
          "templates": [
            {"mass": 16, "expectedCounts": [60, 0, 0]},
            {"mass": 17, "expectedCounts": [0, 60, 0]},
            {"mass": 18, "expectedCounts": [0, 0, 60]}
          ]
        }
      }
    },
    {
      "id": "synthetic-B",
      "sampleId": "synthetic-B",
      "source": "Documentation synthetic counting channel",
      "version": "example-1",
      "provenance": "SIMULATION",
      "modelBasis": "Wide-bin counting limit; not an independent experimental result",
      "metadata": {},
      "massUnit": "MeV/c^2",
      "countsKind": "unweighted-integer",
      "binEdges": [10, 25],
      "counts": [40],
      "model": {
        "peakResolution": 0.1,
        "referenceOpeningAngleDegrees": 140,
        "expectedSignal": 5,
        "expectedBackground": 20,
        "backgroundSlope": 0,
        "relativeUncertainty": [0, 0, 0, 0, 0]
      }
    }
  ]
}
```

Use mass range **16-18 MeV/c^2, 3 points**, 8 null toys and seed 17. Five points would require
additional templates at 16.5 and 17.5; the import/run rejects missing coverage rather than
interpolating, extrapolating or substituting a Gaussian. Each input supplies 2-101 distinct,
increasing template masses inside its true-bin range. Grid matching allows only floating-point
roundoff (`32 * double epsilon`, absolute or relative), not a physical mass tolerance.

The response has **one row per reconstructed bin and one column per true bin**. Entries are
finite probabilities in [0,1]. Each column sums to at most one (absolute roundoff tolerance
1e-12); missing probability represents lost events, including out-of-analysis-range events.
No row/column renormalization is performed. Both dimensions are 1-1000 bins, with a combined
budget of **200,000 matrix cells across all channels**, in addition to the existing file/bin/fit
limits. True-bin edges are finite, nonnegative and increasing, in the dataset's mass unit.

The background and each signal supply **expected events per true bin**, not probability densities,
observed/weighted counts or fitted residuals. They must refer to the observed sample's exposure
and selection, with this basis explained in `modelBasis`. Every value is finite and nonnegative;
each true-spectrum total is in (0,1e12]. Forward folding multiplies the matrix by these counts
without bin-width factors. A strictly positive folded background is required in every analyzed
bin; no artificial floor is added to zero-background bins. Folded signal yield and acceptance
must be positive and representable, but arbitrarily small acceptance is not replaced by a
Gaussian-tail cutoff. Folded totals also cannot exceed 1e12.

In channel A at mass 17, the nominal signal is `[6,36,6]`, background `[14,29,11]`, signal
acceptance 0.8 and accepted background 54/70. Counts `[26,101,23]` are the constructed
background-plus-two-times-signal expectation. These are exact matrix products; fitted yields
agree to the optimizer's numerical tolerance, not bitwise identity.

`response`, `background` and `signals` each require their own nonblank `source`, `version` and
`provenance` from `EXPERIMENTAL DATA`, `PUBLISHED PARAMETER`, `USER INPUT`, `SIMULATION`, `THEORY`.
These labels describe the inputs, not validated evidence. The response explicitly declares
`uncertaintyTreatment: "fixed-matrix"`. The first three `relativeUncertainty` entries (energy,
angle, resolution) **must be zero**; nonzero or missing/null shape uncertainties are rejected,
not ignored. Only signal-efficiency and background-normalization uncertainties can be nonzero.
Finite calibration/template statistics, shape variations and covariance are not propagated.

`calibration.disjointFromObserved` must be true, with a nonblank `basis`. `sampleIds` contains up
to 128 unique nonblank identifiers of samples used for response/background/signal calibration;
it may be empty when no calibration sample was used, explained in the basis. No calibration ID
may match any observed dataset's `sampleId` or another channel's calibration ID. Shared
calibrations require a covariance model that this workflow does not implement. Different
identifiers still do not prove physical independence.

The report preserves all original matrices, true spectra, sources and calibration declarations,
and displays nominal signal/background plus fitted H0/H1 predictions beside every observed bin.
This table is diagnostic, **not a calibrated goodness-of-fit p-value**. The same full-grid null
bootstrap is used, conditional on the fixed inputs. Report snapshots use format 1.1 when any
folded model is present, otherwise the original compatible format 1.0. Project files still do
not restore these analysis payloads; export the report explicitly.

### Preparing per-bin CSV counts

`scripts/convert_joint_spectrum_csv.py` packages plain count tables with a JSON manifest into
the format above. It uses only Python's standard library. The helper does not digitize plots,
infer missing counts, background, response, signal templates, uncertainties or independence, and
does not validate the scientific model. The application remains the authoritative input validator.

Each CSV has exactly these columns, in this order:

```csv
bin_low,bin_high,count
14,16,3
16,17,0
```

Edges must be finite, increasing, contiguous, and in the units declared by the existing joint
format (`MeV/c^2`). Counts must be unweighted nonnegative integers below 2^53. Weighted yields,
background-subtracted values and missing bins are rejected. The schema supports 2-8 datasets,
each with 1-1000 bins.

Create a manifest using the documented joint-input fields and model definitions above. In each
dataset, keep its source, provenance, sample ID, model and all required uncertainties, omit
`binEdges` and `counts`, and add `csvFile` pointing to its count table. `csvFile` is converter-only
and is removed from the generated joint input. Paths are relative to the manifest:

```powershell
python scripts/convert_joint_spectrum_csv.py data/manifest.json data/joint-input.json
```

The converter refuses to overwrite the manifest, source CSVs or an existing output (use
`--force` only to replace an output). Its independence fields are declarations, not verification.
It packages mass-like spectra in the current `MeV/c^2` format; it does not convert PADME
`sqrt(s)` scan tables or perform a direct HEPData/YAML import.

## 11. Independent replication protocol

**Statistical Analysis → Independent replication** separates a count-free prediction from the
later observations. Both files are UTF-8 JSON, exactly version `1.0`, at most 256 KiB.
Unknown/missing fields and duplicate JSON keys are rejected. Identifiers are case-sensitive,
1-128 ASCII letters, digits, `-`, `_`, `.` or `:`; descriptive strings are nonblank, at most
4096 bytes. The two examples below are **synthetic software exercises, not experimental data**.

### Prediction file, frozen before opening the observations

```json
{
  "formatVersion": "1.0",
  "protocolId": "synthetic-replication-1",
  "hypothesis": "Synthetic minimum excess; not an X17 prediction",
  "predictionSource": "Documentation example; no experimental prediction",
  "developmentSampleIds": ["synthetic-development"],
  "familyAlpha": 0.05,
  "channels": [
    {
      "id": "channel-A",
      "sampleId": "synthetic-holdout",
      "selectionId": "selection-1",
      "selection": "Two disjoint synthetic counting regions, fixed before unblinding",
      "exposure": 100,
      "exposureUnit": "arbitrary-unit",
      "modelBasis": "Independent Poisson counts, no signal in control, exactly known transfer for this example",
      "lowerTransfer": 1,
      "upperTransfer": 1,
      "minimumSignalFraction": 3
    }
  ]
}
```

Every field is required. `channels` contains 1-8 distinct channel/sample identifiers.
`developmentSampleIds` lists up to 128 unique samples used to construct the hypothesis or tune
selections; it may be empty for a prediction not based on development samples. A holdout `sampleId`
cannot equal any development identifier. Names alone cannot authenticate physical independence.

`familyAlpha` is finite and strictly between zero and one; `familyAlpha / (2 * channels)` must
remain representable. Exposure is positive, finite and fixed **before** seeing the counts.
No count-dependent stopping rule is supported. `selectionId` identifies a fully specified
selection described in `selection`; changing that definition while keeping its name is not valid.

`lowerTransfer` and `upperTransfer` are positive finite **hard bounds** on the ratio of on-region
background to control mean, ordered lower <= upper. Equal bounds explicitly assert exact knowledge;
missing/null uncertainties are not interpreted as zero. The positive finite `minimumSignalFraction`
is a lower prediction for **signal / on-region background**, not total / background.
The derived lower predicted transfer and its reciprocal must be representable.
`modelBasis` must justify the transfer bounds, selection/response and predicted ratio; the software
does not infer these from a fitted mass or catalogue record.

Freeze creates a read-only snapshot in the controller. **Export frozen protocol** writes canonical
JSON in this same format, with no counts. This file can be externally timestamped/registered.
Only successful export unlocks observation import. The local freeze time appears in the report,
not as a certified timestamp in the JSON. Reimporting exported JSON after restart creates a new
local freeze and does not prove when the original prediction was chosen.

### Independent observation file

```json
{
  "formatVersion": "1.0",
  "protocolId": "synthetic-replication-1",
  "independence": {
    "disjointFromDevelopment": true,
    "independentOnOff": true,
    "fixedExposure": true,
    "basis": "Constructed software example; not a verified experimental declaration"
  },
  "channels": [
    {
      "id": "channel-A",
      "sampleId": "synthetic-holdout",
      "selectionId": "selection-1",
      "exposure": 100,
      "exposureUnit": "arbitrary-unit",
      "source": "Synthetic example counts",
      "version": "example-1",
      "provenance": "SIMULATION",
      "countsKind": "unweighted-integer",
      "on": 2,
      "off": 6
    }
  ]
}
```

All three declarations must be `true` with a nonblank basis. Each on/off pair must consist of
independent Poisson counts, with negligible signal contamination in the control. Independence
across channels is not needed for Bonferroni; this workflow does not pool their likelihoods.
`protocolId`, the complete set of channel IDs, sample IDs, selection IDs, numerical exposures and
unit strings must match the frozen plan **exactly**. Channels may arrive in a different order;
results follow plan order. No channel, including one with no events, may be omitted.

`on` and `off` must be nonnegative JSON integers with a combined total <= 1024 **per channel**.
Decimals such as `2.0`, fitted/background-subtracted/weighted yields and missing values are
rejected. Every channel requires `source`, `version` and a retained provenance label from
`EXPERIMENTAL DATA`, `PUBLISHED PARAMETER`, `USER INPUT`, `SIMULATION`; labels are not authenticated.

The example produces local excess p = 247/256 = 0.96484375 and prediction-deficit
p = 481/390625 = 0.00123136. With one channel and two directions, the latter's adjusted p
is 0.00246272: this constructed outcome rejects the specified minimum signal under its assumptions.
It is not an experimental exclusion of X17.

**Export replication report** saves UTF-8 text containing the local freeze time, both local and
Bonferroni-adjusted probabilities, both decisions per channel, limitations, full plan JSON and
full observation JSON. Results JSON/CSV reports retain this section. An invalid import leaves the
frozen plan intact and publishes no partial p-values; a completed analysis and its counts cannot
be replaced during that session. `.x17project` files do not restore this session state.

# X17 Force Lab

**An open, source-pinned analysis workbench for the 17 MeV anomaly, looking for experimental
spectra to test it properly.**

X17 is a **hypothetical** particle proposed to explain anomalous e⁺e⁻ pair emission in ATOMKI's
Be-8, He-4 and C-12 measurements. MEG II, PADME, FASER and NA64 have since published searches.
What is still missing is a **reusable data release**. Every published spectrum exists only as a
figure, and no shared calibration or background model exists that would let an independent
group reanalyse or combine those spectra.

X17 Force Lab is a native Windows 11 application (C++23, WinUI 3) that is ready for such data.
It does not claim that X17 exists. It never invents a count, uncertainty or covariance. Every
input carries its source, version and provenance label.

> **Simulation output is not experimental evidence.** All shipped examples are labelled
> synthetic. The only real numbers in the app are published summaries, each with its arXiv
> locator.

---

## For experimental groups: what we are asking for

We searched INSPIRE-HEP, HEPData, Zenodo, the arXiv LaTeX sources and the journals'
data-availability statements on 2026-12-10. The full audit is in
[docs/EXPERIMENTAL_DATA_SOURCES.md](docs/EXPERIMENTAL_DATA_SOURCES.md).

| Experiment | Publicly available | Not publicly available |
|---|---|---|
| **MEG II**, ⁷Li(p,e⁺e⁻)⁸Be ([arXiv:2411.07994](https://arxiv.org/abs/2411.07994)) | 90% CL limits R(18.1) < 1.2×10⁻⁵ and R(17.6) < 1.8×10⁻⁶, MC efficiencies and resolutions | θee × E_sum spectra, IPC/EPC templates. Raw data are stated to be "available under request". |
| **PADME**, e⁺e⁻ resonance scan ([JHEP11(2025)007](https://doi.org/10.1007/JHEP11(2025)007)) | 42 scan points, local excess near 16.90 MeV, global p = 0.039, error budget | Per-point N₂, N_PoT and B(√s). The statement says "the data will not be deposited". |
| **ATOMKI**, Be-8 / He-4 / C-12 | Fitted masses, branching ratios B_x and integrated yields | Angular-correlation spectra, acceptance and IPC simulation |
| **HUS/VINATOM**, Be-8 ([Universe 10 (2024) 168](https://doi.org/10.3390/universe10040168)) | Fitted values | Uncorrected angular counts and detector response |
| **FASER** ([arXiv:2611.03904](https://arxiv.org/abs/2611.03904)) | Region counts and background predictions; already bundled in the app | Mass spectra. HEPData has exclusion contours only. |

### Minimum useful release, per independent sample

1. **Reconstructed binned counts.** Bin edges in e⁺e⁻ invariant mass, opening angle or √s, with
   **unweighted integer counts** per bin. Background-subtracted or efficiency-corrected yields
   cannot be used as Poisson data.
2. **Exposure and selection.** A sample identifier, the exposure (beam charge, PoT or live time),
   and the fixed selection. Also state whether this sample overlaps any other released sample.
3. **Detector response.** A reconstructed-by-true migration matrix, or acceptance × efficiency
   with resolution, together with the simulation version used.
4. **Background expectation per true bin.** IPC (E1/M1 by transition), EPC or Bhabha/γγ, and the
   cosmic-ray background. Each must be given for the same exposure and selection, with its
   normalization uncertainty.
5. **Signal templates.** Expected counts per true bin at each tested mass, for one stated coupling
   or branching ratio.
6. **Calibration samples.** Their identifiers, declared disjoint from the signal sample.

A per-bin CSV plus the documented source/model manifest can now be packaged with the
[standard-library converter](scripts/convert_joint_spectrum_csv.py) into the
[joint-spectrum JSON format](docs/DATA_FORMAT.md#preparing-per-bin-csv-counts). The converter
copies observed unweighted counts only; it cannot infer a detector response, background, signal
templates, uncertainties or sample independence. HEPData/YAML tables still need to be mapped to
the documented schema, and PADME `sqrt(s)` scans are not supported by the current mass-unit format.
Any proposed analysis and report should be reviewed by the data provider **before** interpretation.
To offer data or comment, [open a data-offer issue](../../issues/new?template=data-offer.md).

### What a release would unlock

| Blocked question | Tool already implemented | Needs |
|---|---|---|
| Is the excess explained by the Standard Model (IPC/EPC, acceptance)? | Response-folded joint fit (format 1.1) | Items 1-6 above |
| Do independent experiments agree on one mass? | Joint search over 2-8 spectra: shared mass, per-channel strength and nuisances, null-toy calibrated global p-value | At least two disjoint releases |
| Does a new sample confirm a **frozen** prediction? | Preregistration workflow: a count-free protocol is exported before unblinding, then exact on/off tests with Bonferroni correction | Integer on/off counts and transfer bounds |
| Spin/parity and branching fractions | J^P-dependent angular-distribution simulator | Differential angular spectra, polarization, per-channel efficiencies |
| Is it a fifth force? | Scalar/vector Yukawa potentials from user couplings | Force-versus-distance measurements; no X17-specific data exist |

---

## What the application does today

* **Evidence catalogue.** 17 version-pinned records from ATOMKI, HUS/VINATOM, NA64, MEG II,
  PADME and FASER, plus one Standard Model alternative. Null results and theoretical
  alternatives are included. The catalogue is exportable as JSON.
* **Recursive research report.** Mass consistency across sources, 36 alternative-family and
  correlation fits, benchmark coupling sweeps for NA64 and FASER, and a FASER control-region
  cross-check. Questions the data cannot answer are labelled **EXPERIMENTAL DATA REQUIRED**,
  not reported as passed.
* **Statistics.**
  * Exact Poisson inference and binned peak search with constrained nuisances.
  * Grid look-elsewhere calibration and joint multi-spectrum search.
  * On/off tests and independent-replication protocol.
  * Discovery-power planning with background stress.
* **Simulation.**
  * Monte Carlo X17 → e⁺e⁻ events with J^P- and polarization-dependent angular distributions.
  * Lorentz boosts and a simplified parametric detector.
  * Approximate IPC spectra and scalar/vector Yukawa potentials.
* **Reproducibility.** Seeded runs, explicit provenance on every value, and full input snapshots
  in every exported report.

Validation: Debug and Release x64 builds complete with 0 warnings. The unit tests run 76,760
assertions in 188 test cases, and 173 UI-automation checks pass. See
[docs/VALIDATION.md](docs/VALIDATION.md). **These checks validate the software, not the existence
of X17.**

## Quick start

Requirements:

* Windows 11 x64
* Visual Studio 2026 or Build Tools with *Desktop development with C++* (MSVC v145)
* Windows SDK 10.0.26100
* Windows App Runtime 2.7

See [docs/BUILDING.md](docs/BUILDING.md) for details.

```powershell
.\scripts\build.ps1                                 # restore, build Debug|x64, run unit tests
.\scripts\build.ps1 -Configuration Release -Run     # build Release and launch
.\scripts\ui-smoke.ps1                              # UI Automation smoke test
```

To try the import workflows without real data, use the synthetic examples in
[docs/DATA_FORMAT.md](docs/DATA_FORMAT.md). They are clearly labelled `SIMULATION`.

## Documentation

| Document | Content |
|---|---|
| [docs/EXPERIMENTAL_DATA_SOURCES.md](docs/EXPERIMENTAL_DATA_SOURCES.md) | Public-data audit and field-by-field request list |
| [docs/DATA_FORMAT.md](docs/DATA_FORMAT.md) | Import formats: joint spectra (1.0/1.1), replication protocol, nuclear JSON, reports |
| [docs/PHYSICS.md](docs/PHYSICS.md) | Every implemented equation, with units, assumptions, sources and limitations |
| [docs/APPLICATION_GUIDE.md](docs/APPLICATION_GUIDE.md) | Page-by-page feature and workflow guide |
| [docs/VALIDATION.md](docs/VALIDATION.md) | Test inventory, tolerances and recorded results |
| [docs/BUILDING.md](docs/BUILDING.md) · [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) · [docs/CONTRIBUTING.md](docs/CONTRIBUTING.md) | Build, design and contribution rules |

## Scientific integrity rules

* No value is invented, interpolated or digitized from figures. A missing uncertainty stays
  missing.
* Provenance labels (`EXPERIMENTAL DATA`, `PUBLISHED PARAMETER`, `THEORY`, `SIMULATION`,
  `USER INPUT`) are preserved and never promoted.
* Negative results are reported with the same prominence as positive ones.
* No discovery claim, Gaussian significance or exclusion limit is produced beyond what the
  supplied inputs justify.

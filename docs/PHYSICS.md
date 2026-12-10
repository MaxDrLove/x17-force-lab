# Physics implemented in X17 Force Lab

This document lists **every** equation implemented in the code base, with its units, assumptions,
provenance and limitations. Nothing in this file states that X17 exists: X17 is treated as a
**hypothetical** mediator whose parameters are user assumptions.

Phase 4 implements relativistic kinematics (four-vectors, boosts, pair invariant mass), X17-to-electron
pair decay kinematics, a parallel Monte Carlo engine using an explicitly labeled isotropic
phase-space approximation, the Yukawa interaction range and input validation. Phase 5 adds charts of
simulation output; the visualization layer does not add physical assumptions. Phase 6 adds an
explicitly parametric IPC spectrum prototype. Validated multipole-dependent IPC amplitudes, transport
(Geant4-class) detector simulation, general multi-parameter inference and detector systematics remain
**not implemented** (see the phase plan in `X17_FORCE_LAB_SPEC_EN.txt`). Phase 7 adds basic
Poisson likelihood, Pearson chi-square and seeded fixed-model pseudo-experiment calculations,
described in section 12. Phase 10 adds a generic static Yukawa potential for scalar and vector
mediators; spin-dependent pseudoscalar and axial-vector potentials remain unsupported. Phase 11 adds
virtual-experiment ranking from user-supplied Poisson predictions, described in section 14. Phase 12
adds versioned project persistence, run manifests and reports; it adds no new physical model or
experimental-data source. The simulator extension adds spin/parity-dependent X17 → e⁺e⁻ angular
distributions, tree-level partial widths, a moving parent, a simplified parametric detector response
and truth/detector-level observables (sections 9.1–9.4, 10). The physics consistency engine and the
scientific validation suite (section 15) check the configured hypothesis and the implementation.

## 1. Units — `src/core/Units.h`

| Quantity | Unit inside the engine | C++ type |
|---|---|---|
| Energy E | MeV | `core::Energy` |
| Momentum p | MeV/c | `core::Momentum` |
| Mass m | MeV/c² | `core::Mass` |
| Length | fm (10⁻¹⁵ m) | `core::Length` |
| Angle | rad (degrees for input/display only) | `core::Radians`, `core::Degrees` |
| Coupling g | dimensionless | `core::Coupling` |

* Natural units with **c = 1** inside the engine, so E, p and m share the numerical unit MeV.
* Every quantity is a distinct strong type (`Quantity<Tag>`). Adding an energy to a mass does not compile.
  Conversions are explicit:
  * `restEnergy(m)`: E₀ = m c² (numerical value unchanged with c = 1);
  * `massEquivalent(E)`: m = E / c²;
  * `toRadians(d)` = d·π/180 and `toDegrees(r)` = r·180/π, using `std::numbers::pi`.
* Natural-unit lengths (MeV⁻¹) are converted to fm with ħc (section 2).

## 2. Physical constants — `src/physics/Constants.h`

| Symbol | Value | Unit | Provenance |
|---|---|---|---|
| m_e c² | 0.51099895069 (relative uncertainty 3.1 × 10⁻¹⁰) | MeV | PHYSICAL CONSTANT, CODATA 2022 recommended value (NIST) |
| ħc | 197.32698045930246 | MeV·fm | PHYSICAL CONSTANT, exact in the 2019 SI |
| 2 m_e c² | 1.02199790138 (computed as 2 × m_e) | MeV | COMPUTED from m_e |

The value of ħc comes from the exact SI defining constants h, c and e: ħc = h·c / (2π·e) × 10⁹ MeV·fm.
It was evaluated with 40-digit decimal arithmetic, giving 197.3269804593024658909…, then rounded to
the nearest IEEE-754 double. A unit test checks it to a relative tolerance of 10⁻¹⁵.

## 3. Four-vectors — `src/physics/FourVector.h/.cpp`

A four-momentum is p^μ = (E, pₓ, p_y, p_z), with E in MeV and p in MeV/c. The metric signature is
**(+, −, −, −)**.

| Operation | Formula | Error conditions (`PhysicsError`) |
|---|---|---|
| `dot(q)` | p·q = E_p E_q − **p**·**q** (MeV²) | none (pure arithmetic) |
| `invariantMassSquared()` | m² = E² − \|**p**\|² (MeV²) | none |
| `invariantMass(tol)` | m = √(E² − \|**p**\|²) | `NonFiniteInput` (NaN/∞); `SpacelikeFourVector` if m² < −tol·E² |
| `fromMassAndMomentum(m, p)` | E = √(\|**p**\|² + m²) (on-shell) | `NonFiniteInput`; `NegativeMass` if m < 0 |
| `atRest(m)` | (m, 0, 0, 0) | as above |
| `beta()` | β = \|**p**\| / E | `NonPositiveEnergy` if E ≤ 0; `SpacelikeFourVector` if β > 1 + 10⁻¹⁰ (values in (1, 1 + 10⁻¹⁰] are clamped to 1) |
| `boostVector()` | **β** = **p** / E | `NonPositiveEnergy`; `SuperluminalBoost` if \|**β**\| ≥ 1 (massless input) |
| `gamma()` | γ = E / m | `NonPositiveEnergy`; `MasslessGammaUndefined` if m = 0 |
| `operator+ / operator-` | component-wise | none |

**Mass tolerance.** Rounding can make m² slightly negative for (nearly) massless vectors, such as
ultra-relativistic electrons or photons. `invariantMass` returns m = 0 when −m² ≤ tol·E², with the default
`defaultMassSquaredTolerance` = 10⁻¹⁰ relative to E². Beyond that, the vector is reported as space-like
rather than silently clamped.

### 3.1 Lorentz boosts

`BoostVector::create(β)` accepts only finite velocities with \|**β**\|² < 1, otherwise it returns
`SuperluminalBoost` or `NonFiniteInput`. Then:

* γ = 1 / √(1 − β²)
* `inverse()` = −**β**

`FourVector::boosted(b)` is an **active** boost: a particle at rest acquires velocity **β**.

```
E'      = γ (E + β·p)
p_vec'  = p_vec + [ γ²/(γ+1) (β·p) + γ E ] β
```

The usual factor (γ − 1)/β² is written as the identical expression γ²/(γ + 1), which does not suffer
catastrophic cancellation when β → 0. A zero boost returns the input unchanged.

### 3.2 Two-body (e⁺e⁻) invariant mass

`pairInvariantMass(a, b, tol)` uses the explicit form

```
m₁₂² = m₁² + m₂² + 2 (E₁E₂ − p₁·p₂)
```

For an e⁺e⁻ pair (m₁ = m₂ = m_e) this is m_ee² = 2m_e² + 2(E₊E₋ − **p**₊·**p**₋). The tolerance rule is
the same as in section 3, applied relative to (E₁ + E₂)². Errors: `NonFiniteInput`, `SpacelikeFourVector`.

**Assumptions and limitations (section 3).**

* Special relativity only, with no detector effects.
* Arithmetic is in IEEE-754 double precision; there is no uncertainty propagation yet.
* Four-vectors do not carry a provenance label themselves. `MonteCarloResult` records the event sample's
  `SIMULATION` provenance; kinematic vectors remain unlabelled values.

## 4. Interaction range — `src/physics/InteractionRange.h/.cpp`

```
λ = ħ / (m c) = ħc / (m c²)        [fm],  with ħc in MeV·fm and m c² in MeV
```

* λ is the reduced Compton wavelength of a mediator of mass m. It is the characteristic range of a
  Yukawa-type interaction ∝ e^(−r/λ)/r. The static central potential is described in section 13.
* Errors: `NonFiniteInput` (NaN/∞) and `NonPositiveMass` (m ≤ 0).
* Reference values (unit tests):

| m (MeV/c²) | Status of m | λ (fm) |
|---|---|---|
| ħc = 197.3269804… | test value | 1 (relative tolerance 10⁻¹⁵) |
| 139.57039 | PUBLISHED PARAMETER (PDG charged-pion mass) | 1.413816931079024 |
| 16.9 | HYPOTHETICAL (specification default) | 11.67615268989955 |

* In the UI, λ is labelled **COMPUTED**. It inherits the status of the mass it is computed from, so with
  the default hypothesis it is a property of a *hypothetical* particle. It is shown with 4 significant
  digits (16.9 → "11.68 fm", 17 → "11.61 fm").

## 5. X17 hypothesis parameters — `src/models/X17Hypothesis.h`

| Parameter | Unit | Default | Provenance |
|---|---|---|---|
| Spin-parity J^P | — | vector 1⁻ (alternatives: axial vector 1⁺, scalar 0⁺, pseudoscalar 0⁻) | HYPOTHETICAL |
| Mass m_X | MeV/c² | 16.9 | HYPOTHETICAL |
| Total width Γ | MeV | not configured | HYPOTHETICAL when set |
| Couplings g_e, g_p, g_n | dimensionless | not configured | HYPOTHETICAL when set |
| BR(X → e⁺e⁻) | [0, 1] | not configured | HYPOTHETICAL when set |

The default mass of 16.9 MeV/c² was chosen by the project specification. It is of the order of the
masses discussed in the ATOMKI anomaly reports, for example A. J. Krasznahorkay *et al.*,
Phys. Rev. Lett. **116**, 042501 (2016), on ⁸Be. **It is not a measured particle mass**, and the
software never presents it as one.

## 6. Parameter validation — `src/controllers/X17ParametersController.cpp`

| Condition | Severity | Reason |
|---|---|---|
| m not finite, or m ≤ 0 | Invalid | unphysical |
| 0 < m ≤ 2 m_e c² | Warning | X → e⁺e⁻ is kinematically forbidden |
| Γ not finite, or Γ < 0 | Invalid | unphysical |
| Γ > m | Warning | a narrow-resonance description is not meaningful |
| g not finite | Invalid | — |
| α = g²/(4π) > 1 | Warning | non-perturbative regime: perturbative formulas are unreliable |
| BR ∉ [0, 1] or not finite | Invalid | not a probability |

Negative couplings are accepted, because the sign is physical for interference. Parameters with an
*Invalid* message are never applied. Applying a changed parameter set resets the fit status and every
hypothesis evaluation, because earlier results no longer correspond to the configured model.

## 7. Provenance labels — `src/core/Provenance.h`

EXPERIMENTAL DATA, PUBLISHED PARAMETER, HYPOTHETICAL, SIMULATION, STATISTICAL RESULT, THEORY,
PHYSICAL CONSTANT, USER INPUT, COMPUTED.

The label is always shown as text, never as colour alone. COMPUTED means a deterministic calculation from
other labelled values, and it carries their status.

## 8. Two-body electron-pair decay — `src/physics/TwoBodyDecay.h/.cpp`

`TwoBodyDecay::toElectronPair(parent, direction)` calculates `X -> e+ e-` for a timelike parent
four-momentum. `direction` is a validated unit vector specifying the electron's direction in the
parent rest frame; the positron is emitted back-to-back. Both daughter four-momenta are then boosted
into the frame of the supplied parent.

For parent invariant mass M and electron mass m_e, in the parent rest frame:

```
E_e = E_e+ = M / 2
|p_e| = |p_e+| = sqrt((M / 2)^2 - m_e^2)
p_e+ = -p_e-
```

All quantities use natural units with c = 1 (energies and masses in MeV, momenta in MeV/c; their
numerical values coincide). A decay at or above the kinematic threshold M >= 2 m_e is allowed. Below
threshold, the function returns `PhysicsError::BelowThreshold`. A zero-mass parent, non-finite input,
or invalid direction returns an explicit `PhysicsError`.

The result contains the electron, positron, parent four-vectors and reconstructed parent mass.
`pairInvariantMass(electron, positron)` remains the single implementation of the e+e- invariant-mass
formula documented in section 3.2.

**Assumptions and limitations.**

* This is two-body phase-space kinematics only; it does not calculate a decay rate or branching ratio.
* The caller supplies one direction. No random angular distribution is generated.
* Spin/parity-dependent angular distributions are not implemented. They require explicit, validated
  model distributions and must not be inferred from these kinematics.
* No detector smearing or acceptance is applied.
* Numerical computations use IEEE-754 double precision; tests check four-momentum conservation and
  invariant-mass recovery before any detector effects.

## 9. Monte Carlo e⁺e⁻ event sampling — `src/simulation/MonteCarloEngine.h/.cpp`

`MonteCarloEngine::run(options, stopToken, progressCallback)` samples two-body decays of the supplied
parent four-momentum. Two angular sampling modes exist, and every result records which one was used:

* `IsotropicPhaseSpaceApproximation` (default): uniform rest-frame electron direction, no spin
  correlations. It is a declared approximation, not a spin/parity-dependent X17 prediction.
* `SpinPolarizationModel`: the rest-frame electron direction follows the tree-level angular density
  of the configured J^P and polarization state (section 9.1), drawn by acceptance-rejection.

For each event, a rest-frame candidate direction is sampled as:

```
cos(theta) ~ Uniform[-1, 1)
phi        ~ Uniform[0, 2*pi)
direction  = (sqrt(1 - cos(theta)^2) cos(phi),
              sqrt(1 - cos(theta)^2) sin(phi),
              cos(theta))
```

In spin mode the candidate is accepted when `u ~ Uniform[0, 1)` satisfies `u <= W(cos theta, beta)`;
otherwise a new candidate is drawn. `W` is scaled so that its maximum is exactly 1, so the accepted
directions follow `W` exactly. The result stores `candidateDirections`; the ratio
`completedEvents / candidateDirections` is the observed acceptance efficiency (about 2/3 for a
longitudinal vector boson near beta = 1, i.e. the mean of `1 - cos^2 theta`).

`theta` is measured from the spin-quantization axis: the parent flight direction when the parent moves,
the lab +z axis when it is at rest. The rest-frame direction is rotated onto that axis and fed to the
two-body kinematics in section 8, then boosted to the lab frame. Each event stores the truth electron
and positron, the parent four-momentum used, the truth `reconstructedMass` and `restFrameCosTheta`.

Each event's `std::mt19937_64` seed is derived by SplitMix64 from the configured seed and event index.
The detector (section 9.3) draws from a second, independent per-event stream derived from the same seed.
Consequently event content and ordering are independent of worker scheduling and thread count, and the
truth stream is identical with or without a detector, for a fixed binary and standard-library
implementation. Results carry the seed, requested/completed counts, angular mode, J^P, polarization,
parent-direction mode, electron rest-frame beta and `SIMULATION` provenance.

Workers use `std::jthread` and poll the supplied `std::stop_token`. Cancellation returns an explicit
`Cancelled` status and the completed events; it does not represent the partial run as complete. Invalid
event counts, worker counts, or unsupported modes return `InvalidSimulationOptions`. The run method is
blocking and must be called off the UI thread. The optional progress callback receives
completed/requested counts serially on the calling thread.

`SimulationController` validates `models::SimulationSettings` (`validateSimulationSettings`) before
any event is generated — unknown modes (`InvalidSimulationSettings`), a polarization other than
unpolarized for a spin-0 hypothesis (`PolarizationNotApplicable`), a negative or non-finite parent
kinetic energy (`InvalidParentKinematics`) and invalid detector parameters (`InvalidDetectorSettings`)
are rejected — then snapshots the configured mass and J^P and runs the engine on a background
`std::jthread`. The Event Simulator polls a mutex-protected `SimulationSnapshot` on a 100 ms
`DispatcherQueueTimer` and displays event count, seed, worker count, progress, rate, elapsed and
remaining time, the sampling model, parent kinematics, the acceptance-rejection rate and the detector
outcome counts.

### 9.1 Spin-dependent decay — `src/physics/DecayModel.h/.cpp`

`DecayAngularModel::create(J^P, polarization)` accepts `Unpolarized`, `Longitudinal` (m = 0) and
`Transverse` (m = ±1, both give the same distribution) for spin 1, and only `Unpolarized` for spin 0
(otherwise `PhysicsError`). With `beta = sqrt(1 - 4 m_e² / m_X²)` the electron speed in the rest frame,
the assumed couplings `g X_mu ē γ^mu e` (vector), `g X_mu ē γ^mu γ^5 e` (axial vector), `g φ ē e`
(scalar) and `g a ē i γ^5 e` (pseudoscalar) give the relative densities used by `weight`:

| J^P | m = 0 | m = ±1 |
| --- | --- | --- |
| Vector 1⁻ | `1 - beta² cos² theta` | `1 - beta² sin² theta / 2` |
| Axial vector 1⁺ | `sin² theta` | `(1 + cos² theta) / 2` |
| Scalar 0⁺, pseudoscalar 0⁻ | `1` (isotropic) | — |

Unpolarized states average the three spin-1 states and are isotropic. Inputs are clamped to
`cos theta ∈ [-1, 1]` and `beta ∈ [0, 1]`. Tests check that the three spin-1 states sum to an isotropic
distribution, that every weight stays in `[0, 1]`, each formula at fixed `(cos theta, beta)`, and the
sampled `<cos² theta>` of spin-model runs against its analytic value.

`electronPairWidth(J^P, m, g)` returns the tree-level partial width Γ(X → e⁺e⁻):
vector `g² m beta (1 + 2 m_e²/m²) / (12 pi)`, axial vector `g² m beta³ / (12 pi)`, scalar
`g² m beta³ / (8 pi)`, pseudoscalar `g² m beta / (8 pi)`. `properDecayLength(Γ)` gives
`c tau = hbar c / Γ` in fm. These formulas are computed from a user-supplied hypothetical coupling;
they are model outputs, not measurements.

**Limitations.** Production dynamics are not simulated: the polarization state is a user assumption,
not the outcome of a nuclear transition model. Radiative corrections and final-state radiation are not
included. A spin model run is a model of a hypothetical boson, not evidence that X17 exists.

### 9.2 Parent kinematics — `src/simulation/Experiment.h/.cpp`

`parentFourMomentum(m, T)` returns `(m + T, 0, 0, sqrt((m + T)² - m²))`: a parent of kinetic energy
`T ≥ 0` (USER INPUT, MeV) moving along lab +z; `T = 0` is a decay at rest. With `IsotropicInLab`, each
event keeps `|p|` but draws the parent lab direction uniformly on the sphere; the quantization axis
follows that direction. At rest the two leptons are back to back (opening angle 180°).

### 9.3 Detector simulation — `src/simulation/DetectorModel.h/.cpp`

`DetectorResponse` is the extension point for a detector model; `DetectorModel` is the only
implementation, named "Parametric detector (simplified)". No Geant4 response is implemented or
emulated: there is no material, multiple scattering, bremsstrahlung or magnetic field. All parameters
are USER INPUT. Per lepton, in this order:

1. **Direction smearing:** two independent normal deviates `(dx, dy)` define a deflection of angle
   `alpha = sigma_theta · sqrt(dx² + dy²)` (Rayleigh-distributed) in azimuth `atan2(dy, dx)` about the
   true direction.
2. **Energy smearing:** `E' = E (1 + (sigma_E/E) · n)`, `n ~ N(0, 1)`; the momentum is
   `sqrt(E'² - m_e²)` along the smeared direction. `E' ≤ m_e` gives `UnphysicalSmearedEnergy`.
   With both resolutions zero the truth four-momentum is kept unchanged.
3. **Acceptance:** the lab polar angle must lie in `[theta_min, theta_max]` (`OutsideAcceptance`), and
   outside every dead region `[theta_min, theta_max] × [phi_min, phi_max]`, `phi = atan2(p_y, p_x)`
   (`DeadRegion`).
4. **Threshold:** `E' - m_e` must reach the kinetic-energy threshold (`BelowEnergyThreshold`).
5. **Efficiency:** the lepton is kept when `u ~ Uniform[0, 1) < efficiency` (`NotDetected`, shown as
   "Lost to efficiency").

The four random draws per lepton are always made in the same order, whatever the outcome. An event is
reconstructed only when both leptons survive; otherwise the first failure (electron first) is recorded.
`MonteCarloResult::detectorOutcomeCounts` counts events per outcome. `DetectorModel::create` rejects
non-finite values, resolutions outside `[0, pi]` rad / `[0, 1]`, a polar window outside `[0, pi]` or with
`min ≥ max`, efficiency outside `[0, 1]`, dead regions outside `theta ∈ [0, pi]`, `phi ∈ [-pi, pi]` or
with inverted bounds, and a negative threshold. The Event Simulator enters angles in degrees (angular
resolution in mrad) and energy resolution in percent.

### 9.4 Event observables — `src/simulation/EventObservables.h/.cpp`

`computePairObservables(e⁻, e⁺, parent)` returns the pair invariant mass (section 3.2), the lab opening
angle `acos(p̂⁻ · p̂⁺)`, `E⁻`, `E⁺`, `E⁻ + E⁺`, the asymmetry `(E⁻ - E⁺)/(E⁻ + E⁺)` and the momentum
imbalance `|p⁻ + p⁺ - p_X|` (zero at truth level up to rounding). `eventObservableValues(result,
observable, level)` extracts one value per event:

* **Truth level:** every generated event, truth four-momenta (the invariant mass is the stored
  `reconstructedMass`).
* **Detector level:** only events whose outcome is `Reconstructed`, using the smeared four-momenta.
  An empty vector is returned when no detector was applied.
* **Electron polar cosine** `p_z/|p|` fails with `InvalidDirection` for a zero-momentum electron.
* **Rest-frame cos theta\*** is a generator quantity, never measured: at detector level it returns the
  generated value of the reconstructed events, which shows the acceptance bias only.

## 10. Simulation charts — `src/visualization/Chart.h/.cpp`, `src/views/ChartRenderer.h/.cpp`

The Event Simulator offers eleven charts of the completed `MonteCarloResult`, all labelled `SIMULATION`:

* nine 40-bin histograms — electron polar cosine, invariant mass, opening angle, electron energy,
  positron energy, energy sum, energy asymmetry, momentum imbalance and rest-frame cos theta\*;
* two 40 × 40 2D histograms — electron vs positron energy and invariant mass vs opening angle.

1D charts use `makeHistogramOverlay`: the truth-level histogram (filled bars) and, when a detector was
applied, the detector-level histogram of reconstructed events (step outline) share identical bin edges.
Entries outside the axis are not dropped silently: they are counted in `underflow`/`overflow` and shown
in the legend as "N below, M above axis" (values ≤ 0 on a logarithmic axis count as underflow). Axis
ranges are fixed by the observable: `[-1, 1]` for cosines, `[0, 180]` degrees for the opening angle, a
window around the configured mass for the invariant mass, and a fitted non-negative range otherwise.
The 2D charts use detector-level events when a detector reconstructed at least one event, truth level
otherwise, and say which level in their title. Empty 2D cells are not drawn; cell colours come from
`scaleColor` (blue for the minimum, red for the maximum) with a colour-scale legend.

`ChartRenderer` draws every chart kind on a XAML `Canvas` (grid, ticks, bars, step outlines, lines,
markers, 2D cells, legend, axis titles, crosshair) for both the Event Simulator and the IPC page, using
the same series palette (`seriesColor`) as SVG export. The chart model supports linear and logarithmic
axes, pan/zoom, hit testing, series visibility, and CSV/SVG/PNG export; CSV rows include chart/series
provenance and units. Chart presentation and export do not alter the Monte Carlo events or imply an
experimental result.
## 11. Internal pair creation prototype — `src/physics/IPCModel.h/.cpp`

`IPCModel::calculate` returns a binned relative pair-mass spectrum for E0, E1 or M1 using user-entered
transition energy \(\Delta E\), final-state nuclear mass \(M_f\), charge radius \(R\), reduced amplitude
\(a\), and constant detector acceptance \(\epsilon\). The example UI values are illustrative inputs,
not nuclear data. The initial mass is \(M_i=M_f+\Delta E\). Pair-mass bins are uniform between
\(2m_e\) and \(\Delta E\), and use midpoint integration.

For each bin center \(m=m_{ee}\), the two-body recoil momentum of the virtual pair is:

```
q = sqrt((ΔE² − m²) ((2 M_f + ΔE)² − m²)) / (2 M_i)
β = sqrt(1 − 4 m_e² / m²)
```

The prototype separates its factors as follows:

* **Recoil phase-space factor:** \(q/M_i\).
* **Pair-creation spectral factor:** \(\beta(1+2m_e^2/m^2)/m\).
* **Nuclear form factor:** uniform spherical charge distribution
  \(F(x)=3(\sin x-x\cos x)/x^3\), where \(x=qR/(\hbar c)\). A series expansion is used near \(x=0\).
* **Transition amplitude:** \(A_L=a x^L\), with \(L=0\) for E0 and \(L=1\) for E1 and M1. E1 and M1
  therefore share the same shape in this prototype; this is not a validated multipole calculation.
* **Detector acceptance:** a constant user-entered \(\epsilon\in[0,1]\), multiplied after the produced
  spectrum. No angle-, energy- or detector-dependent response is modeled.

The plotted differential relative weight is

```
dW/dm = (q/M_i) * [β(1 + 2 m_e²/m²) / m] * |A_L|² * |F(x)|²
accepted dW/dm = ε * dW/dm
```

The UI labels the result **Approximate model** and THEORY. The integrated quantities are relative
model yields in arbitrary normalization units, not a decay rate, branching ratio or absolute IPC
conversion coefficient. This parametric construction is not a validated Standard Model background
calculation. It omits Coulomb-distorted lepton wave functions, detailed nuclear transition densities,
multipole-specific angular correlations, screening and calibrated detector response. Accurate
components can replace the prototype factors behind the `IpcOptions` / `IpcResult` API without
changing the view-facing controller contract.

## 12. Initial frequentist statistics — `src/statistics/StatisticalEngine.h/.cpp`

### Poisson likelihood

For observed integer counts \(n_i\) and fixed expected means \(\mu_i\ge0\), the engine evaluates:

```
log L = Σ_i [ n_i log(μ_i) − μ_i − log Γ(n_i + 1) ]
```

The zero-mean limit is explicit: a bin with \(n_i=0,\mu_i=0\) contributes zero; with \(n_i>0,\mu_i=0\)
the log-likelihood is \(-\infty\), representing a model that assigns zero probability to the data.
Expected means must otherwise be finite and non-negative. Inputs above the exact-integer range of
IEEE-754 double are rejected.

For fixed null and alternative mean vectors, the reported comparison is the **signed**

```
2 Δlog L = 2 (log L_alternative − log L_null)
```

It is not converted to a significance. A negative value is retained if the fixed alternative fits
worse; hypotheses assigning zero likelihood to the same data produce an explicit error.

### Prespecified one-sided Poisson p-value

For one observed count \(n\) and a fixed null mean \(\mu\), the page reports the exact upper-tail
probability

```
p_local = P(N ≥ n | μ) = P(n, μ)
```

where \(P(a,x)\) is the regularized lower incomplete gamma function. This is a local p-value for a
prespecified single-bin test; it is not a global significance and has no look-elsewhere correction.
The UI deliberately does not convert it to a Gaussian “sigma”.

### Pearson chi-square

For fixed positive expected bin counts, the engine computes

```
χ² = Σ_i (n_i − μ_i)² / μ_i
degrees of freedom = number of bins − fitted parameter count
p = Q(degrees of freedom / 2, χ² / 2)
```

where \(Q\) is the regularized upper incomplete gamma function. This p-value uses the asymptotic
chi-square reference distribution; bins with zero expectation and non-positive degrees of freedom are
rejected. It is not currently exposed in the UI.

### Seeded fixed-model pseudo-experiments

For a fixed background mean \(\mu_0\), signal mean \(s\), and nominal one-sided threshold \(\alpha\),
the engine finds the smallest integer \(n_c\) for which

```
P(N ≥ n_c | μ₀) ≤ α
```

It generates independent Poisson samples under \(H_0:\mu=\mu_0\) and \(H_1:\mu=\mu_0+s\), then
reports the empirical rejection fraction for each ensemble as the false-positive-rate and power
estimates. Each fraction is accompanied by its binomial Monte Carlo standard error,
\(\sqrt{\hat p(1-\hat p)/N}\). The seed is recorded; exact sequence repeatability applies to the same
C++ standard-library implementation because `std::poisson_distribution` does not specify a
cross-implementation sampling algorithm. The UI and portable engine permit up to ten million trials per
ensemble. A cancellable worker runs off the UI thread; cancelled runs do not publish partial estimates.
Zero expected means are treated as deterministic zero counts, without constructing a Poisson sampler
whose required positive-mean precondition would be violated.

These are finite-simulation estimates for fixed, known Poisson means. They are not fitted-model
calibration, global significance, confidence intervals, or evidence that the physical model is correct.

### Exact total-mean intervals and conjugate Bayesian inference

The equal-tail Garwood confidence interval at coverage \(c\) is
\([G_n^{-1}((1-c)/2),G_{n+1}^{-1}((1+c)/2)]\), where \(G_k\) is the unit-rate Gamma CDF;
the lower endpoint is zero when \(n=0\). Coverage is conservative because counts are discrete.
It is an interval for the **total expected count**, not for a background-subtracted signal.
Gamma quantiles are found by bracketed inversion; failure to converge is reported explicitly.

For a rate \(\lambda\) and exposure \(t>0\), \(N\sim\mathrm{Poisson}(t\lambda)\). A proper prior
\(\lambda\sim\mathrm{Gamma}(a,b)\), with shape \(a>0\) and **rate** \(b>0\), gives posterior
\(\mathrm{Gamma}(a+n,b+t)\). Its mean and standard deviation are \((a+n)/(b+t)\) and
\(\sqrt{a+n}/(b+t)\); equal-tail quantiles are scaled by \(1/(b+t)\). The UI shows the prior parameters
explicitly. Exposure units are user-defined and must be consistent; this posterior is not a signal
posterior in a known-background experiment.

### Single-bin profile likelihood with a Gaussian background constraint

For signal \(s\ge0\), background \(b\ge0\), nominal background \(b_0\) and constraint width \(\sigma_b\),
the constrained log-likelihood is
\(\ell(s,b)=\log\mathrm{Poisson}(n\mid s+b)-(b-b_0)^2/(2\sigma_b^2)\), up to constants.
At \(\sigma_b=0\) the background is fixed at \(b_0\).
For positive width, set \(A=s+b_0-\sigma_b^2\); the profiled background is
\(\max[0,(A+\sqrt{A^2+4n\sigma_b^2})/2-s]\), evaluated using a stable quadratic root.
The global signal maximum is \(\hat s=\max(0,n-b_0)\), with background profiled at that signal.
The reported statistic is \(q(s)=2[\ell(\hat s,\hat b)-\ell(s,\hat b_s)]\).
No reference distribution, calibrated significance or profile confidence interval is claimed.
Only background normalization is constrained in this single-bin panel. The separate binned peak search
and published-mass research panel use different models, described below.

### Binned peak search with systematic uncertainties

`statistics/Systematics.h/.cpp` uses
\(\lambda_i=\mu s_i(\theta)+b_i(\theta)\), \(\mu\ge0\), with a Gaussian signal integrated over each
mass bin and a background density proportional to \(\exp(-km)\), normalized inside the mass window.
The constrained log likelihood is
\(\ell=\sum_i[n_i\log\lambda_i-\lambda_i-\log(n_i!)]-\frac12\sum_k(\theta_k-g_k)^2\).
Active nuisance responses are \((1+\delta_k)^{\theta_k}\), with independent unit Gaussian constraints;
zero uncertainty fixes a nuisance. Energy scale shifts the signal mass; angular scale multiplies it by
\(\sin[\min(\pi,\alpha(1+\delta_A)^{\theta_A})/2]/\sin(\alpha/2)\) (massless-electron approximation).
Resolution scales the Gaussian width, efficiency scales the signal yield, and background normalization
scales the background yield. Signal scale/width nuisances do not distort the background shape.
These are user-supplied parametric assumptions, not a calibrated detector model.

The constrained fit uses damped Fisher-information steps with the \(\mu=0\) boundary. Profile
interval endpoints solve \(-2\Delta\ell=1\). The statistical-only interval fixes nuisances at their
best-fit values; the reported systematic component is \(\sqrt{\mathrm{total}^2-\mathrm{stat}^2}\)
on each side. Boundary truncation is disclosed. The discovery statistic is
\(q_0=2[\ell(\hat\mu,\hat\theta)-\ell(0,\hat{\hat\theta})]\), with local asymptotic
\(p=1-\Phi(\sqrt{q_0})\); this relies on the Wilks/Chernoff regularity assumptions. Expected
significance uses nominal Asimov counts \(s+b\), not real observations.

Background-only toys generate counts at the conditional null fit and random auxiliary measurements
\(g_k\sim N(\hat{\hat\theta}_k,1)\); every toy is refitted. Failed fits are excluded and counted,
which can bias the calibration if failures are not negligible. The look-elsewhere calculation compares
the largest observed \(q_0\) on a prespecified mass grid to toy maxima on the same grid; its correction
covers that grid only, not unrecorded analyst choices. Zero exceedances do not establish a zero true
p-value or a `1/N` upper bound. The UI reports the toy count and Monte Carlo resolution without a
Gaussian-equivalent significance in that case.

Marginalization integrates the Gaussian nuisance priors with a product Gauss-Hermite rule (orders 2-20,
at most 50,000 product nodes). The signal prior is flat over the displayed finite scan interval;
the 95% credible upper limit uses trapezoidal integration of that grid. Order, grid and interval
truncation affect accuracy. No arbitrary priors or experiment-wide global fit are claimed.
Counts entered by the user are USER INPUT; seeded pseudo-data and null toys are SIMULATION.

### Recursive research on published mass estimates

`statistics/MassResearch.h/.cpp` derives its baseline from `data/EvidenceCatalogue.h/.cpp`, using
numerical facts transcribed from these version-pinned primary-source abstracts
(units MeV/c², errors in the authors' stat/syst order):

| Record | Mass | Statistical error | Systematic error | Exact source |
|---|---:|---:|---:|---|
| Be-8 | 16.70 | 0.35 | 0.50 | [Krasznahorkay et al., arXiv:1504.01527v1](https://arxiv.org/abs/1504.01527v1), 2015 preprint |
| He-4 | 16.84 | 0.16 | 0.20 | [Krasznahorkay et al., arXiv:1910.10459v1](https://arxiv.org/abs/1910.10459v1), 2019 |
| C-12 | 17.03 | 0.11 | 0.20 | [Krasznahorkay et al., arXiv:2209.10795v2](https://arxiv.org/abs/2209.10795v2), 2022 revision |

These are **PUBLISHED PARAMETER** estimates conditional on the authors' signal interpretations, not
raw event datasets. In particular, C-12 v1 reported a different estimate; v1 and v2 are not combined.
This selected, same-collaboration collection is neither an exhaustive evidence review nor independent
replication. No publication text, spectra or synthetic event records are bundled as real data.

The panel also records counter-evidence: [NA64, arXiv:1912.11389v2](https://arxiv.org/abs/1912.11389v2)
reports no signal in \(8.4\times10^{10}\) electrons on target and excludes
\(1.2\times10^{-4}<\epsilon_e<6.8\times10^{-4}\) under that paper's X(16.7) assumptions.
This model-specific coupling constraint is context, **not a mass estimate** and not a likelihood term
in the mass-compatibility fit. It neither excludes all X17 models nor confirms them.

The assumed covariance is
\[
C_{ij}=\delta_{ij}[\sigma_{\mathrm{stat},i}^2+(1-\rho)\sigma_{\mathrm{syst},i}^2]
       +\rho\,\sigma_{\mathrm{syst},i}\sigma_{\mathrm{syst},j},\quad 0\le\rho\le1 .
\]
Statistical errors are assumed independent Gaussian. The common systematic correlation \(\rho\)
is a **user assumption**, not a covariance supplied by the experiments. The default \(\rho=0\)
does not assert independence. All runs additionally report \(\rho=0,0.5,1\) and each leave-one-out
fit, without selecting the most favorable result.

For every distinct pair of baseline measurements the report shows the signed difference
\(m_i-m_j\), its standard error \(\sqrt{C_{ii}+C_{jj}-2C_{ij}}\), and their ratio.
At \(\rho=1\) identical systematic errors cancel in the difference, but independent statistical errors do not.
The pairs overlap; their standardized differences are **not independent discovery significances**.

For residuals \(r_i=m_i-m\), minimize \(\chi^2=r^TC^{-1}r\). Evaluation uses the equivalent stable
common-pull minimization with \(D_{ii}=\sigma_{\mathrm{stat},i}^2+(1-\rho)\sigma_{\mathrm{syst},i}^2\),
\(u_i=\sqrt{\rho}\sigma_{\mathrm{syst},i}\), \(t=(u^TD^{-1}r)/(1+u^TD^{-1}u)\):
\(\chi^2=(r-ut)^TD^{-1}(r-ut)+t^2\). Recursive ternary subdivision of this convex objective retains
the bracket containing its minimum. Defaults: [15,19] MeV/c², width tolerance 0.0001 MeV/c²,
maximum depth 64 (hard limit 96). Every step and its two scores is retained in the report.
The stopping rule never depends on significance and the algorithm never fetches new data automatically.

An independent closed-form cross-check uses
\(\hat m=(1^TC^{-1}m)/(1^TC^{-1}1)\), with conditional standard error
\(1/\sqrt{1^TC^{-1}1}\). The numerical tolerance is not that experimental uncertainty.
For a converged, interior fit the compatibility probability is the chi-square survival probability
with \(n-1\) degrees of freedom, conditional on the Gaussian covariance model. Boundary or depth-limit
results explicitly withhold this calibrated probability. A high compatibility probability is **not**
the probability that X17 exists; a low one is retained, not optimized away.

The application's single research button also runs the extended exploration described below, then
the five existing engine validations at the baseline fitted
mass (Vector hypothesis, seed 17, one CPU worker). Their figures of merit and PASS/WARNING/FAIL
tolerances appear in the exportable report. Passing these software/kinematic checks does not prove a
particle, a fifth force, the detector model or the completeness of the selected data.
Cancellation publishes no partial report. Reports are kept in the controller while the app runs and
are persisted only by the explicit text export, not by project save.

### Offline evidence catalogue and extended exploration

The compiled catalogue contains **17 records**, not 17 independent experiments. It preserves
favourable findings, null results, weak excesses and an alternative Standard Model interpretation.
It is a curated snapshot, **not all available worldwide X17 data**. The consulted primary-source
pages did not supply reusable raw-event/likelihood payloads for this bundle; the attempted HEPData
search returned HTTP 403. This does not establish that no public datasets exist elsewhere.

| Record | Source and extracted observable |
|---|---|
| `1504.01527v1` | [ATOMKI Be-8 abstract](https://arxiv.org/abs/1504.01527v1): baseline mass above |
| `1910.10459v1` | [ATOMKI He-4 abstract](https://arxiv.org/abs/1910.10459v1): baseline mass above |
| `2209.10795v2` | [ATOMKI C-12 abstract](https://arxiv.org/abs/2209.10795v2): baseline mass; branching ratio (3.6 +/- 0.3)e-6 |
| `2104.10075v1` | [Later ATOMKI He-4 abstract](https://arxiv.org/abs/2104.10075v1): 16.94 +/- 0.12 stat +/- 0.21 syst MeV/c^2; branching ratio (5.1 +/- 1.3)e-6 |
| `2205.07744v1-450` | [Table I, 450 keV](https://arxiv.org/html/2205.07744v1#S3.T1): 16.6 +/- 0.3 stat +/- 0.2 syst MeV/c^2, fitted yields and their ratio |
| `2205.07744v1-650` | [Table I, 650 keV](https://arxiv.org/html/2205.07744v1#S3.T1): 16.94 +/- 0.14 stat +/- 0.2 syst MeV/c^2, fitted yields and their ratio |
| `2205.07744v1-800` | [Table I, 800 keV](https://arxiv.org/html/2205.07744v1#S3.T1): 16.81 +/- 0.09 stat +/- 0.2 syst MeV/c^2, fitted yields and their ratio |
| `2205.07744v1-1100` | [Table I, 1100 keV](https://arxiv.org/html/2205.07744v1#S3.T1): 17.11 +/- 0.12 stat +/- 0.2 syst MeV/c^2, fitted yields and their ratio |
| `2401.11676v2` | [HUS/VINATOM, sections 3/4](https://arxiv.org/html/2401.11676v2#S3): 16.66 +/- 0.47 stat +/- 0.35 syst MeV/c^2 at 1225 keV; ratio relative to gamma 1.1e-5 with no uncertainty supplied here |
| `2308.06473v1` | [ATOMKI Be-8 GDR abstract](https://arxiv.org/abs/2308.06473v1): 16.95 +/- 0.48 stat MeV/c^2 at 4 MeV; systematic uncertainty absent from the extracted summary |
| `1912.11389v2` | [NA64 abstract](https://arxiv.org/abs/1912.11389v2): null result and benchmark electron-coupling interval above |
| `2411.07994v1-17.6` | [MEG II abstract](https://arxiv.org/abs/2411.07994v1): no significant signal; R17.6 < 1.8e-6 at 90% CL |
| `2411.07994v1-18.1` | [MEG II abstract](https://arxiv.org/abs/2411.07994v1): R18.1 < 1.2e-5 at 90% CL |
| `2505.24797v2` | [PADME section 7](https://arxiv.org/html/2505.24797v2#S7): 42-point scan; excess near 16.90 MeV; full-range global p = 0.039 (-0.011/+0.015), Z = 1.77 +/- 0.15 |
| `2611.03904v1` | [FASER abstract](https://arxiv.org/abs/2611.03904v1): the previously open low-coupling window 6e-5 < epsilon_e < 1.2e-4 is excluded; this window is not the full contour. Linked underlying photonic selection: [control counts](https://arxiv.org/html/2410.10363v1#S6.T4) and [signal count](https://arxiv.org/html/2410.10363v1#S8.T6). |
| `2612.11335v1` | [ATOMKI lifetime preprint abstract](https://arxiv.org/abs/2612.11335v1): 4.9 +/- 1.2 ps, conditional on X17; stat/syst split unspecified |
| `2102.01127v2` | [Aleksejevs et al. abstract](https://arxiv.org/abs/2102.01127v2): proposed Standard Model explanation involving electromagnetic corrections and detector acceptance; THEORY, not an experimental sample |

All four Table I rows are retained, including the poorly constrained 450 keV yield. These are
**fitted yields, not raw Poisson counts**. HUS/VINATOM's revised sections 3/4, rather than the
differently worded abstract, supply its record. Its 0.35 MeV systematic covers the beam-spot effect;
an external-pair systematic remains under evaluation. No complete error budget or full independence
from ATOMKI is asserted. Its null observations at 441 and 800 keV are preserved in the finding.

The lifetime entry is used separately. **If** the quoted \(\tau\) is the proper mean lifetime of an
exponentially decaying particle, its total width is \(\Gamma=\hbar/\tau\) and its proper decay
length is \(c\tau\). For the reported \(4.9\pm1.2\) ps this gives approximately \(1.34\times10^{-4}\) eV
and 1.47 mm. Transforming the quoted endpoints reverses their order for the width; no likelihood,
confidence level, branching fraction or independent evidence is inferred. A lab flight distance
also requires the boost; the hypothetical Yukawa force range instead depends on the mediator mass.
At a **fixed reference mass of 17 MeV/c²**, the four implemented tree-level electron decay laws give
\(|g_e|_{\max}=\sqrt{\Gamma_{\rm total}/\Gamma_{ee}(g_e=1)}\), with both widths in the same units.
The calculation is repeated at both lifetime endpoints. It sets only a necessary condition
\(\Gamma_{ee}\le\Gamma_{\rm total}\); equality assumes all decays are to electron pairs.
It neither measures a coupling nor ranks the spins. These dimensionless couplings are not the
normalized \(\epsilon_e\) of NA64/FASER and are not combined with those limits.

`statistics/EvidenceResearch.h/.cpp` gives every record an audit disposition. Six Be-8 alternatives,
two He-4 alternatives and one C-12 estimate with supplied stat/syst errors produce 12 selections,
each fitted at \(\rho=0,0.5,1\): **36 scenarios**. Each selection contributes only one estimate per
nucleus. This is a conservative sensitivity exercise, not a measured correlation model or a joint
experimental likelihood; all scenarios are reported, not just the most favourable. The GDR mass is
not fitted because its missing systematic must not become zero. HUS scenarios remain conditional on
the incomplete reported budget. Boundary/depth limits preserve the baseline probability restrictions.
The displayed \(\lambda=\hbar c/(mc^2)\) is a hypothetical Yukawa range, not a measured force.

NA64 and FASER each get a separate logarithmic coupling scan: default
\(10^{-5}\le\epsilon_e\le10^{-2}\), 121 points, with exact numerical endpoints.
Here \(\epsilon_e=g_e/e\), **not the workspace's \(g_e\)**. Valid input requires
\(10^{-8}\le\epsilon_{\min}<\epsilon_{\max}\le1\) and an integer 2-1001 points.
Strictly interior published-interval points are `EXCLUDED UNDER ASSUMPTIONS`; exact published
boundaries are `BOUNDARY - NO INFERENCE`; all others are `NOT COVERED - NO CONCLUSION`.
The intervals are not merged or transferred to an arbitrary fitted mass, spin or branching ratio.
No uncovered point is labelled allowed or confirmed.

For the underlying FASER photonic selection (57.7 inverse femtobarns), Table 4 excludes signal
events and supplies observed counts, background expectations and their total uncertainties. The
report gives each signed count residual without combining the four controls or inventing transfer
uncertainties. Table 6 has one observed event and background \(0.44\pm0.39\). A separate cross-check
uses the one-bin Poisson likelihood with a single Gaussian background constraint and nonnegative
signal: \(\sqrt{q_0}=\sqrt{2(\log L_{\rm best}-\log L_{s=0})}=0.6118\).
This matches the **rounded** 0.6 standard deviations reported in section 8; it is not an exact
significance at such small counts, the official likelihood, an independent replication or a coupling fit.

MEG II's upper limits need a nuclear production model; PADME's peak location is not a Gaussian mass
estimate, and its global p-value is preserved rather than recomputed or combined. Lifetime inference
and the Standard Model alternative have no implemented likelihood here. Their explicit contextual
dispositions prevent silent omission while avoiding invented numerical comparisons.

The catalogue's numerical JSON and the complete exploration text report are exportable through the
app. Raw detector events, digitized spectra, the 42 PADME measurements, full covariance matrices and
reusable experimental likelihoods are **not supplied**. No publication text or figure is redistributed.
Consequently this exploration cannot establish X17 or a fifth force, regardless of software PASS counts.

### Joint binned-spectrum search

`statistics/GlobalFit.h/.cpp` combines 2-8 **declared-disjoint** count spectra with
**declared-independent** systematic constraints. It retains each source, version, provenance,
model justification and metadata. No measured spectra or experimental response likelihoods are
bundled; published mass estimates and fitted yields cannot substitute for unweighted integer counts.

For common grid mass \(m\), independent channel strengths \(\mu_d\ge0\), nuisance vectors
\(\theta_d\) and auxiliary measurements \(g_d\), the constrained log likelihood is

\[
\ell(m,\{\mu_d,\theta_d\})=
\sum_{d,i}\log\mathrm{Poisson}
(n_{di}\mid\mu_d s_{di}(m,\theta_d)+b_{di}(\theta_d))
-\tfrac12\sum_{d,k\ {\rm active}}(\theta_{dk}-g_{dk})^2.
\]

For parametric inputs, shapes and the five nuisance responses are those of the binned peak search
above: a Gaussian peak, exponential background and explicitly supplied independent Gaussian
constraints. Format 1.1 also supports the fixed response-folded templates described below,
without changing the joint likelihood or null calibration.
Under H0 every \(\mu_d=0\). Under H1 each channel is profiled separately at the **same grid mass**;
log likelihoods add because independence was explicitly assumed. This is not a shared coupling
or production-rate fit. A channel can prefer zero signal and remains in the likelihood.

\[
q(m)=2\sum_d[\hat\ell_{1,d}(m)-\hat\ell_{0,d}],\qquad
T=\max_{m\ {\rm in\ prespecified\ grid}} q(m).
\]

The existing numerical nuisance fitter is reused, initialized from each channel's null fit.
Tiny negative differences up to 1e-6 in log likelihood are clamped to zero; larger nested-likelihood
violations or any failed fit abort the analysis. There is no guarantee of a continuous global
optimum with nonlinear nuisances. All mass points are retained; equal maxima choose the first grid
point, and an endpoint maximum is flagged. Grid spacing is not an experimental mass uncertainty;
no calibrated mass confidence interval is reported.

The null calibration is a **parametric plug-in bootstrap**: in each channel, Poisson means use its
observed H0 fitted nuisances and active auxiliary measurements are independently sampled as
\(g_{dk}\sim N(\hat{\hat\theta}_{dk},1)\). The shared sampler is keyed by the seed and distinct
stream index `toyIndex * datasetCount + datasetIndex`. Every toy repeats the null fits and the
same joint mass scan. The empirical grid-global tail is `exceeding / toyCount`, comparing null
maxima to the observed maximum with `>=`. No toy is silently discarded; a single fit failure or
cancellation prevents publication of a completed result. Repeatability is tied to the compiler/
standard-library random-distribution implementation.

For zero exceedances in \(N\) independent toys the report also gives the exact one-sided 95%
binomial upper bound \(p_{\rm upper}=1-0.05^{1/N}\), evaluated with `expm1` for accuracy.
This bound is conditional on that fixed generating distribution, not uniform coverage over
unknown nuisance parameters or model misspecification. Even 10000 toys with no exceedance give
an upper bound near 0.000300, not a five-sigma tail. The software does not turn the multi-channel
statistic into \(\sqrt T\) sigma: several boundary strengths and mass selection invalidate that
single-parameter shortcut.

Defaults are [15,19] MeV/c^2, 9 masses, 100 toys and seed 17. Limits are 101 masses, 10000 toys,
2000 total bins and 200000 channel-fit evaluations, including H0. For parametric channels the
whole scan interval must lie inside the reconstructed spectrum. Folded channels instead require
an explicit true-spectrum template for every scanned mass; their response can migrate counts
outside the original true-mass interval. The budget and grid are fixed before analysis, never increased until a
desired significance appears.

**Scientific scope.** H0 is a supplied background model, not automatically the complete Standard
Model, and H1 is a supplied signal shape, not automatically a validated X17 nuclear-production model. An excess can reflect
an inadequate background, response or selection model. The correction covers this grid, not
unrecorded analyst choices. Cross-channel nuisance covariance, event overlap, shared auxiliaries,
independent replication, particle quantum numbers and fifth-force couplings are not inferred.
The exporter retains the full input and explicit `NOT ESTABLISHED` verdict. Even authentic
experimental input and a small conditional tail probability would not identify X17 by themselves.
See [DATA_FORMAT.md](DATA_FORMAT.md#10-joint-binned-spectrum-input-and-report).

#### Sourced detector response and true-spectrum templates

The optional `ResponseFoldedModel` in `GlobalFit` supplies true-bin expected signal counts
\(s^{\rm true}_j(m)\), background counts \(b^{\rm true}_j\), and a fixed response
\(R_{ij}=P(\text{selected in reconstructed bin }i\mid\text{true bin }j)\). Rows are
reconstructed bins, columns are true bins; dimensions need not be equal. Nominal predictions are

\[
s_i(m)=\sum_j R_{ij}s^{\rm true}_j(m),\qquad
b_i=\sum_j R_{ij}b^{\rm true}_j.
\]

The supplied spectra are **integrated expected events per bin at the observed exposure**,
not probability densities or observed counts to unfold. There is no extra bin-width factor.
Column acceptance is \(a_j=\sum_i R_{ij}\le1\); \(1-a_j\) includes inefficiency and migration
outside the analyzed reconstructed range. No normalization restores these lost events.
Matrix elements must be in [0,1]; column sums have an absolute rounding allowance of 1e-12.
The displayed overall signal acceptance is \(\sum_i s_i/\sum_j s^{\rm true}_j\), capped at
one only for that roundoff allowance. All raw matrix values and folded yields are retained.
The combined matrix budget is 200000 cells.

At every scanned mass the exact supplied template is selected, allowing only machine-roundoff
matching. No interpolation, extrapolation, artificial Gaussian replacement or mass-dependent
retuning is performed. Both signal and background use the same supplied response; if their
conditional detector responses differ, this model is unsuitable without a justified common
description. Templates are folded once per requested mass and reused for the observed fit and
all null toys, rather than redoing the matrix multiplication for each likelihood evaluation.

`BinnedCountTemplate` provides these reconstructed expectations to the existing likelihood
engine. Its only supported nuisance responses are

\[
s_i(\theta_{\rm eff})=s_i(1+\delta_{\rm eff})^{\theta_{\rm eff}},\qquad
b_i(\theta_B)=b_i(1+\delta_B)^{\theta_B}.
\]

Energy-scale, angular-scale and resolution uncertainty entries must be explicitly zero;
nonzero values are rejected because calibrated variation templates are not supplied by this
format. `uncertaintyTreatment: "fixed-matrix"` is mandatory. Neither that declaration nor a
source label demonstrates that the real calibration error is negligible. Finite calibration/
template statistics, shape variations, cross-bin and cross-channel covariance remain missing
from this likelihood. Their absence cannot be repaired by running more null toys.

Each analyzed reconstructed bin must have a strictly positive nominal background; zero bins
are rejected, not silently regularized with a small floor. The signal must have a positive
accepted yield. Very small but representable detector efficiency is allowed when the absolute
predictions remain usable: the Gaussian peak-range cutoff is not applied to detector acceptance.
All true and folded spectrum totals are bounded by 1e12 events.

The calibration source/version/provenance is recorded separately for the response, background
and signal. Calibration samples must be declared disjoint from the observations and from other
channels; duplicate identifiers are rejected because shared calibration constraints would
require a joint covariance model. These checks do not authenticate the declarations.

The report tabulates observed counts, nominal signal at \(\mu=1\), nominal background, profiled
H0 and best-mass H1 means for every reconstructed bin. It also reports accepted yields and
efficiency. Those tables can expose a mismatch for inspection but do **not** constitute a
calibrated goodness-of-fit test. The existing bootstrap only calibrates the relative
background-versus-signal statistic on the specified grid, conditional on the supplied model.
This is a one-dimensional invariant-mass prediction, not angular/spin identification or a
measurement of a fifth force.

## 13. Generic mediators and static Yukawa potential — `src/physics/ForceMediator.h`, `YukawaPotential.h/.cpp`

The mediator interface is independent of the X17 hypothesis model. Scalar \(0^+\), pseudoscalar \(0^-\),
vector \(1^-\) and axial-vector \(1^+\) implementations carry mass, optional width, and optional
dimensionless electron, proton and neutron couplings.

For source species \(i\), test species \(j\), separation \(r>0\), mediator mass \(m_X>0\), and configured
couplings \(g_i,g_j\), the supported static potential is

```
V_ij(r) = s * g_i*g_j/(4*pi) * exp(-r/lambda) * hbar*c/r
lambda  = hbar*c/(m_X*c^2)
```

Here \(r,\lambda\) are in fm, \(m_X c^2\) and \(V\) are in MeV, and \(\hbar c\) is the CODATA 2022
value in `Constants.h`, rounded to `double` from exact SI constants. The scalar implementation uses
\(s=-1\) and the vector implementation \(s=+1\); signed couplings can reverse the net sign. The
calculation is evaluated in the logarithmic domain to detect overflow without overflowing the
coupling product.

**Limitations and provenance.** This is a static central-potential model, not a nuclear reaction
calculation, experimental constraint, fit, or detector prediction. Pseudoscalar and axial-vector
exchange are spin-dependent and return an explicit unsupported-model error rather than a scalar
potential. Width is validated but does not enter the static formula. Couplings and separation are
user-supplied; the UI labels the potential COMPUTED from USER INPUT. No uncertainties or uncertainty
propagation are provided. Non-finite inputs, non-positive mass/separation, missing couplings, unsupported
spin dependence, range overflow and potential overflow are explicit errors.

**Potential curves** — `src/controllers/FifthForceController.h/.cpp`. The Fifth Force page plots
V_ee, V_pp, V_pn and V_nn with the same formula, evaluated by `YukawaPotential` at N separations
(default N = 200, 2 ≤ N ≤ 10,000) spaced geometrically between r_min and r_max:

```
r_k = r_min * (r_max / r_min)^(k / (N - 1)),   k = 0 .. N-1   (r_0 = r_min and r_(N-1) = r_max exactly)
```

When the user leaves a bound empty, r_min = 0.01 λ and r_max = 10 λ, with λ computed from the mediator
mass; no fixed range is assumed. A pair is drawn only when both of its couplings were entered; otherwise
the page states which coupling is not set and draws nothing for it. The character shown in the legend
is the sign of s·g_i·g_j: attractive (V < 0), repulsive (V > 0) or zero. The linear potential axis shows
the signed V; the logarithmic axis shows |V| and leaves out exact zeros: a pair with a zero coupling is
not drawn and gets a note, and points where the potential underflows to 0 in `double` (r of the order of
745 λ, depending on the prefactor) are omitted with a note giving their number. The curves inherit every
limitation above and are labeled COMPUTED from USER INPUT.

## 14. Virtual experiment ranking — `src/optimization/ExperimentDesigner.h/.cpp`

Each user-entered candidate records an isotope and transition label, beam energy \(E_b\), detector
resolution \(\sigma_E\), angular acceptance \(a\in(0,1]\), incident event count \(N\), H0/H1 predicted
yields per incident event \(q_0,q_1\), and a required prediction-basis note. The predicted yields must
already reflect the user’s model at the stated beam energy and detector resolution. The engine does not
derive a nuclear, beam, or detector response from those metadata.

The predicted accepted Poisson means are

```
mu_0 = N * a * q_0
mu_1 = N * a * q_1
```

For Poisson means \(\mu_1,\mu_0>0\), the directional Kullback–Leibler divergences and log-likelihood
ratio expectations are

```
D(H1 || H0) = mu_1 * ln(mu_1 / mu_0) + mu_0 - mu_1
D(H0 || H1) = mu_0 * ln(mu_0 / mu_1) + mu_1 - mu_0
E_H1[ln(L1/L0)] = D(H1 || H0)
E_H0[ln(L1/L0)] = -D(H0 || H1)
```

The page also reports the simple-hypothesis Asimov metrics

```
Z_discovery = sqrt(2 * D(H1 || H0))
Z_exclusion = sqrt(2 * D(H0 || H1))
```

The user selects discovery or exclusion sensitivity as the ranking objective. Optional maximum beam
energy, maximum detector resolution, minimum acceptance and maximum event-count constraints filter the
candidate set before ranking. Invalid candidates and an empty post-constraint set produce explicit
errors.

**Assumptions and limitations.** Predictions and their basis are user-supplied and not independently
verified; no isotope dataset, experimental rate, or physical response model is bundled. Positive yields
and finite, strictly positive accepted means are required, so zero-mean boundary cases and their infinite
divergences are not represented. \(Z\) is an
asymptotic expected sensitivity for fixed simple Poisson hypotheses, not a calibrated p-value, observed
significance, discovery claim, power calculation, or experimental result. Detector resolution and beam energy are recorded and constrained but influence scoring only through
the predictions supplied by the user. Candidate entries remain session state until the user saves a
project; a restored project does not restore event records or external data files.

### Prospective discovery power and background stress

The separate **Evaluate discovery power** action uses the selected saved candidate and the same
constraints. It requires \(q_1>q_0\) and evaluates at most five incident exposures \(N,2N,4N,8N,16N\),
stopping before exceeding the configured event cap (at most \(10^9\)). The predictions scale linearly
with exposure; beam, detector response and acceptance are held fixed. H1 is the **total** predicted
yield, so background \(b=Naq_0\) and excess signal \(s=Na(q_1-q_0)\).

For a prespecified one-sided, single-count test with local type-I-error threshold \(\alpha\), the
engine finds the smallest integer \(k\) satisfying \(P(\mathrm{Poisson}(b)\ge k)\le\alpha\).
It then reports the actual false-positive probability and power
\(P(\mathrm{Poisson}(b+s)\ge k)\), using the existing numerical Poisson-tail evaluator rather than
an asymptotic significance or a Monte Carlo estimate. This is exact for the stated distribution,
subject to numerical precision; a numerical failure aborts the whole study. The threshold search
is shared with the seeded pseudo-experiment engine.

An explicitly assumed fractional background stress \(\delta\in[0,1]\) is **not** a measured uncertainty
or a prior. With the nominal threshold frozen and signal unchanged, the report evaluates
\(P(\mathrm{Poisson}(b(1+\delta))\ge k)\) for false alarms and
\(P(\mathrm{Poisson}(b(1-\delta)+s)\ge k)\) for detection probability. A warning marks false-alarm
probabilities exceeding the chosen alpha. Recalibrating the threshold to the shifted background
would hide the effect of a wrong background prediction and is deliberately not done.

The first tested exposure meeting the target is not the minimum required exposure: the grid is
sparse and discrete threshold jumps can produce non-monotonic power. It is not a sequential
stopping rule. No background-shape, acceptance uncertainty, mass-scan correction, nuisance fit or
experimental independence is inferred. These planning probabilities cannot establish X17 or a force.
See [Cowan et al.](https://arxiv.org/abs/1007.1727v3) for the distinction between expected sensitivity,
systematic uncertainties and likelihood-based discovery tests; this particular planner uses a
fixed-background Poisson model, not their general asymptotic formalism.

### Finite control-region planning and observed counts

The optional control-region inputs are an assumed control-region background yield per incident event
\(q_c>0\), a signal-to-control background transfer \(T>0\), and a target relative Poisson counting
precision \(\epsilon\in(0,1)\). The transferred signal-region background prediction per event is
\(Tq_c\); its ratio to the candidate H0 yield \(q_0\) is reported as \(Tq_c/q_0\). The study also
reports the expected control count and its Poisson relative counting error at each discovery exposure:

```
C = N * a * q_c
relative counting error = 1 / sqrt(C)
required control count = ceil(1 / epsilon^2)
required incident events = ceil(required control count / (a * q_c))
```

Sizing and the original known-background power are preserved. The additional on/off columns assume
independent Poisson counts with means \(C\) (control) and \(TC+s\) (signal region), with no signal
leakage into control. The signal increment remains \(Na(q_1-q_0)\). When \(Tq_c\ne q_0\) the two
comparisons use different backgrounds; their power difference cannot be attributed solely to the
finite control sample. No physical rates or correlations are estimated from these assumptions.

Under \(s=0\), conditional on the observed total \(n\), the signal-region count is binomial with
probability \(T/(1+T)\), independent of the unknown background normalization. If the true ratio
is known to be at most \(U=T(1+d)\), the largest excess tail occurs at \(U\). The observed test
reports both binomial upper tails (up to 1024 observed events in total). The upper margin \(d\) is
a **hard bound**, not a one-sigma error or prior. There is no protection if the true ratio exceeds it.

For planning, each pair of counts whose conditional tail at \(U\) is at most \(\alpha\) contributes
its joint Poisson probability to the rejection rate. The report evaluates this at the nominal \(T\),
once with \(s=0\) and again with the candidate signal. This is deterministic summation, not an
asymptotic conversion to sigma. With expected total up to 256, the omitted upper Poisson tail is
checked to be at most \(10^{-14}\) in absolute probability. Above this budget the on/off comparison
is marked unavailable; the fixed-background result is not substituted. No region selection, mass
scan or uncertain transfer inferred from the same data is calibrated by this test.

### Independent replication with a frozen count prediction

`ReplicationTest` reuses the finite-control conditional calculation for a separate, prespecified
replication workflow. The user supplies **before inspecting the replication counts** a sample,
selection, fixed exposure, transfer interval \([L,U]\), and a positive minimum signal/background
ratio \(r_{\min}\) for each of 1-8 channels. Development and holdout identifiers cannot overlap;
the observed identifiers, selection and exposure must match the frozen plan. These are consistency
checks on user declarations, not authentication of sample independence or blinding.

For a channel assume independent Poisson counts
\[
N_{\rm off}\sim {\rm Poisson}(C),\qquad
N_{\rm on}\sim {\rm Poisson}(TC+s),\qquad C>0,\quad L\le T\le U.
\]
There is no signal in the control. Write \(r=s/(TC)\). Conditional on
\(n=N_{\rm on}+N_{\rm off}\), the on-region count is binomial with
\[
p(T,r)=\frac{T(1+r)}{1+T(1+r)}.
\]
Two distinct one-sided tests are performed; neither fits parameters to the replication data:

* **Background-only excess:** under \(s=0\), the largest upper-tail probability within the
  transfer bounds occurs at \(T=U\):
  \[
  p_{\rm excess}=P\!\left({\rm Binomial}(n,U/(1+U))\ge N_{\rm on}\right).
  \]
* **Minimum-prediction deficit:** the prediction asserts \(r\ge r_{\min}\), not an arbitrary
  freely fitted signal. The largest lower-tail probability within that composite hypothesis
  occurs at \(T=L,\ r=r_{\min}\). With \(R=L(1+r_{\min})\):
  \[
  p_{\rm deficit}=P\!\left({\rm Binomial}(n,R/(1+R))\le N_{\rm on}\right).
  \]
  The implementation swaps on/off and uses transfer \(1/R\) in `onOffUpperTail`, avoiding the
  cancellation that would arise from subtracting a near-one tail.

These are conservative tests over the specified **hard** bounds. If those bounds are only
estimated Gaussian errors, omit relevant systematics, or were chosen using the observed signal
counts, the stated guarantees do not apply. The model/response justification must support the
minimum ratio throughout the bounded nuisance range; the application does not derive it from
X17 mass estimates, production couplings or detector calibration.

For \(m\) planned channels, each of the \(2m\) tests is compared inclusively to
\(\alpha_{\rm family}/(2m)\). Each displayed adjusted p-value is
\(\min(1,2m\,p)\). Bonferroni controls the probability of one or more false rejections among the
true hypotheses in this family, without requiring independence **across** channels. Independence
within each on/off pair is still necessary. It does not cover unlisted mass/selection searches,
earlier exploratory tests, repeated protocols, or data-dependent stopping.

Every planned channel is retained in plan order, including zero counts and negative outcomes.
For no events both p-values are 1: lack of exposure does not reject a prediction.
With \(L=U=1,\ r_{\min}=3,\ N_{\rm on}=2,\ N_{\rm off}=6\), the exact probabilities are
\(247/256\) for excess and \(481/390625\) for deficit. The latter rejects this **synthetic**
minimum prediction at family alpha 0.05 even after the two-test correction.
More generally, both tests may reject (an excess smaller than the predicted minimum) or neither
may reject (insufficient information). Failure to reject is not acceptance.

The interactive budget is at most 1024 events per pair. Unrepresentable tails cause an explicit
error, never a reported zero probability or infinite significance. Invalid or incomplete inputs
do not publish partial results. The local session freezes the plan, requires successful protocol
export before importing counts, and locks the first completed result across navigation. The local
clock, declared unseen-count checkbox and file export are **not** certified preregistration:
external registration and experimental blinding are still required. Restarting the app permits
reloading a protocol but does not authorize repeated confirmatory analyses. Project files do
not restore this session state; the explicit report export preserves the complete inputs and results.

A rejected background model can indicate a modelling error rather than a new particle. A rejected
minimum signal prediction rules out only that quantitative prediction under its assumptions,
not every X17 model. Spin/parity, differential response and a force measurement are not supplied
by these counting tests. Simulation inputs remain labelled as simulation.

## 15. Physics consistency and scientific validation — `src/diagnostics/`

These checks verify the configured hypothesis and the implementation. A passing check says that the
code reproduces the stated identity within the stated tolerance; it says nothing about whether X17
exists.

### 15.1 Physics consistency engine — `PhysicsConsistencyEngine.h/.cpp`

`PhysicsConsistencyEngine::check(ConsistencyInput)` evaluates nine checks on the applied hypothesis
and, when present, on the truth-level events of the last simulation. Each check returns **Valid**,
**Warning**, **Invalid** or **Not evaluated**, with an explanation. *Not evaluated* means that a required
input (width, branching ratio, coupling, simulated events) is not configured; no default value is
substituted. The overall status is the worst evaluated status, or *Not evaluated* when nothing could be
evaluated. X17 Explorer shows the report and refreshes it on load, after Apply and on Re-check.

| Check | Rule |
|---|---|
| Mass > 0 | Invalid when m is not finite or m ≤ 0 |
| Width ≥ 0 | Invalid when Γ < 0 or not finite; Warning when Γ > m (not a narrow resonance, so the fixed-mass two-body kinematics do not apply) |
| Branching ratio in [0, 1] | Invalid outside [0, 1] or not finite |
| e⁺e⁻ energy threshold | Invalid when m < 2mₑ; Warning when m = 2mₑ (leptons at rest, vanishing phase space) |
| Coupling ranges | Invalid when a configured coupling is not finite; Warning when g²/(4π) > 1, the rule of §6 (tree-level formulas are not reliable) |
| Partial width vs total width | Γ_ee(g_e) from the tree-level formula of §9.1. Invalid when Γ_ee > Γ (1 + 10⁻¹²); Warning when \|Γ_ee/Γ − BR\| > 10⁻³ · max(BR, Γ_ee/Γ). Not evaluated without both g_e and Γ, or below threshold |
| Four-momentum conservation | max over events and components of \|p_e⁻ + p_e⁺ − p_X\| / E_X (truth level). Valid ≤ 10⁻⁹, Invalid > 10⁻⁶, Warning in between |
| Invariant-mass recovery | max \|m_ee − m_X\| / m_X, with m_X from each event's parent four-momentum. Same tolerances |
| Finite numerical output | λ, Γ_ee, cτ and every four-vector, m_ee and cos θ* of the last simulation (and the detector-level four-vectors of reconstructed events) are finite |

Detector-level momenta are smeared by design (§9.3), so they are excluded from the conservation and
mass-recovery checks.

### 15.2 Scientific validation suite — `ValidationSuite.h/.cpp`

`ValidationSuite::run` performs five reproducible validations at the applied mass and J^P, with the
fixed seed 17. Each result reports its figure of merit, the measured value and two tolerances:
PASS when the value is ≤ the pass tolerance, FAIL when it is > the fail tolerance or not finite,
WARNING in between. The Settings page runs the suite on a cancellable worker.

| Validation | Sample | Figure of merit | PASS ≤ | FAIL > |
|---|---|---|---|---|
| Energy-momentum conservation | 10,000 decays, T_X = 50 MeV in isotropic lab directions, spin model, unpolarized | max over events and components of \|p_e⁻ + p_e⁺ − p_X\| / E_X | 10⁻¹² | 10⁻⁹ |
| Invariant-mass recovery | the same sample | max \|m_ee − m_X\| / m_X before detector smearing | 10⁻¹⁰ | 10⁻⁶ |
| Lorentz invariance | 1,000 random pairs, m ∈ [0, 20] MeV/c², p ∈ [−50, 50]³ MeV/c, \|β\| < 0.99 (`std::mt19937_64`) | max of \|p′·q′ − p·q\| / (E_p E_q γ²) and \|B(−β)B(β)p − p\| / (E_p γ²) | 10⁻¹² | 10⁻⁹ |
| Monte Carlo convergence | isotropic (⟨cos²θ⟩ = 1/3, Var = 4/45) and axial vector m = 0 (W ∝ sin²θ: ⟨cos²θ⟩ = 1/5, Var = 8/175), N = 10³, 10⁴, 10⁵, one seed per sample | largest \|⟨cos²θ⟩_N − expected\| / √(Var/N) | 3 | 5 |
| Known limits | analytic identities | largest of: \|λ(m = ħc) − 1 fm\|; \|Γ_V(m = 10⁶ MeV, g = 10⁻³) / (g²m/12π) − 1\|; \|p_e\|/mₑ at m_X = 2mₑ; relative non-constancy of W_L + 2W_T (V and A, 41 values of cos θ) | 10⁻¹² | 10⁻⁹ |

The convergence figure is a sampling statistic: for a correct sampler it exceeds 3 in a small fraction
of seeds. The seed is fixed and the result is reported as measured; it is not tuned. The measured
values are deterministic for a given binary and do not depend on the worker count (verified for 1 and
4 workers). Measured values are listed in [VALIDATION.md](VALIDATION.md).

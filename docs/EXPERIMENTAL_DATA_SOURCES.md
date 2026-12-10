# Experimental data sources for the blocked analyses

Search performed on 2026-12-10. It covers INSPIRE-HEP, HEPData (searched through a browser
session, because script access is refused with HTTP 403), Zenodo, arXiv LaTeX sources and
publisher data-availability statements. X17 remains a **hypothesis**. Nothing below confirms it.

## Result

No public dataset currently provides what the
[joint binned-spectrum search](DATA_FORMAT.md#10-joint-binned-spectrum-input-and-report) or the
[independent replication protocol](DATA_FORMAT.md#11-independent-replication-protocol) needs:

* unweighted integer counts per bin;
* a sourced detector response and background expectation for the same sample.

Every published spectrum exists only as a figure. Digitized spectra are not bundled
(see the evidence-catalogue scope in [PHYSICS.md](PHYSICS.md)).

Every numerical table that is published is already in the bundled evidence catalogue
(`src/data/EvidenceCatalogue.cpp`), and **Run research** uses it.

| Source | Public numbers | Per-bin integer counts | Response / background | Data statement |
|---|---|---|---|---|
| MEG II, Li-7(p,e+e-)Be-8, arXiv:2411.07994, EPJC (2025) 10.1140/epjc/s10052-025-14345-0 | 90% CL limits R(18.1) < 1.2e-5, R(17.6) < 1.8e-6; best fit 16.5 MeV/c^2 with 10 events; hypothesis p-values 6.2% and 1.80%; MC efficiencies and resolutions in the Method table | No; the theta_ee x E_sum spectra are only in a PNG figure | Efficiencies and resolutions are summary values only; the IPC/EPC templates are not public | "No associated data. Additional raw data ... available under request." The corresponding author is G. Cavoto |
| PADME, e+e- energy scan, arXiv:2505.24797, JHEP11(2025)007 | 42 scan points; excess location 16.90 MeV; global p = 0.039; error budget: 0.88% uncorrelated per point, 2.8% constant term, slope -0.6 +- 0.6 %/MeV | No; N2, N_PoT and B per point are only in figures | B(sqrt(s)) and the signal shape are not tabulated | "No associated data or the data will not be deposited." The corresponding author is T. Spadaro |
| ATOMKI He-4, arXiv:2104.10075; C-12, arXiv:2209.10795; Be-8 direct capture, arXiv:2205.07744 | Fitted masses, B_x values and integrated yields per beam energy | No; the angular spectra are only in figures | Not public | No data deposit found |
| HUS/VINATOM, arXiv:2401.11676, Universe 10 (2024) 168 | Fitted values | No; the arXiv source has no tables, and the figures show corrected distributions | Not public | "Data are contained within the article" |
| FASER, arXiv:2611.03904 with photonic counts from arXiv:2410.10363 | Signal region: 1 event observed, 0.44 +- 0.39 expected. Dark-photon region: 0 observed, (2.3 +- 2.3)e-3 expected. Four control regions in Table 4 | Counts per region, not mass bins | Only total background predictions; no off-region count with a transfer factor | HEPData ins2839642 and ins2687000 contain exclusion contours and efficiencies only |

HEPData returns no records for X17, ATOMKI, PADME or NA64. Zenodo and INSPIRE-Data list no
X17 experimental dataset.

## What to request, field by field

To run a format-1.1 joint search, a collaboration must provide the following for **each**
independent sample (at least 2 samples, at most 8):

1. `binEdges` and unweighted integer `counts` for the reconstructed variable, either e+e- invariant
   mass or PADME's sqrt(s) scan points, with any acceptance cut declared.
2. `sampleId`, `exposure`, and a declaration that the sample is disjoint from every other one.
3. `response.trueBinEdges` and the reconstructed-by-true `probabilities` matrix, with its
   simulation version.
4. `background.expectedCounts` per true bin for the same exposure and selection, such as the
   IPC/EPC templates or PADME's B(sqrt(s)), with its source.
5. `signals.templates`: expected counts per true bin for **every** mass in the planned grid.
6. Fractional uncertainties for signal efficiency and background normalization. The energy,
   angle and resolution entries must be 0; shape variations are not propagated.
7. The IDs of calibration samples, which must be disjoint from the observed samples.

To run the independent replication protocol, freeze a prediction **before** obtaining the counts.
Then request integer `on` and `off` counts per channel, at most 1024 in total per channel, along
with the fixed exposure and the transfer bounds that justify on/off independence.

The two other X17 questions are blocked by different data:

* **Spin/parity and branching fractions** need differential angular spectra, polarization and
  efficiencies per channel.
* **Fifth force** needs source and probe couplings and force-versus-distance measurements.

No public source provides either of these for X17.

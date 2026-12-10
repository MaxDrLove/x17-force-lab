---
name: Data offer or data pointer
about: Offer an experimental release, or point to public X17-related spectra we missed
title: "[data] "
labels: data
---

**Experiment / publication** (arXiv or DOI):

**Where the data are, or will be** (HEPData, Zenodo, supplementary file, on request):

**What is included.** Tick what applies; see the README's "Minimum useful release" section.
For unweighted mass-bin counts, a CSV with `bin_low,bin_high,count` columns can be packaged using
the [documented converter](../../docs/DATA_FORMAT.md#preparing-per-bin-csv-counts). The JSON manifest
must still provide sourced backgrounds, detector response, signal templates, uncertainties and
sample/independence declarations. The converter does not infer or verify these.

- [ ] Unweighted integer counts per bin, with bin edges and the variable used
- [ ] Exposure, sample identifier and selection definition
- [ ] Detector response: a migration matrix, or acceptance × efficiency with resolution
- [ ] Background expectation per true bin, with its normalization uncertainty
- [ ] Signal templates per tested mass
- [ ] Calibration-sample identifiers and the overlap with other samples

**Licence and conditions of reuse:**

**Contact for questions about the release:**

Please do not attach unpublished data that you are not authorized to share.

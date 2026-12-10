#pragma once

// Physical constants used by the engine. Every constant records its provenance.
// Values: CODATA 2022 recommended values (NIST, https://physics.nist.gov/cuu/Constants/).

#include "core/Units.h"

namespace x17::physics::constants {

/// Electron mass energy equivalent m_e c^2 = 0.510 998 950 69(16) MeV (CODATA 2022).
inline constexpr core::Mass electronMass{0.51099895069};
inline constexpr double electronMassRelativeUncertainty = 3.1e-10;

/// Reduced Planck constant times c: hbar*c = 197.326 980 4... MeV fm (exact in the 2019 SI; CODATA 2022).
/// Computed from the exact SI constants h, c and e: hbar*c = h*c/(2*pi*e) * 1e9 MeV fm,
/// rounded to the nearest double.
inline constexpr double hbarC_MeV_fm = 197.32698045930246;

/// Exact SI speed of light, 299792458 m/s, expressed in mm/ps.
inline constexpr double speedOfLight_mm_per_ps = 0.299792458;

/// Threshold for X -> e+ e-: the mediator mass must exceed 2 m_e.
inline constexpr core::Mass electronPairThreshold{2.0 * electronMass.value()};

} // namespace x17::physics::constants

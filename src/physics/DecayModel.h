#pragma once

// Spin-parity dependent angular model of the two-body decay X -> e+ e- and its
// tree-level partial width (docs/PHYSICS.md, "Spin-dependent decay").
//
// Conventions: natural units (c = hbar = 1), masses and energies in MeV.
// theta is the electron polar angle, in the parent rest frame, relative to the
// spin-quantization axis (the parent flight direction when it moves, the lab +z
// axis when it is at rest). beta = |p_e|/E_e = sqrt(1 - 4 m_e^2 / m_X^2) is the
// electron speed in the parent rest frame.

#include "core/Units.h"
#include "physics/PhysicsError.h"

#include <expected>
#include <string_view>

namespace x17::physics {

/// J^P of a boson decaying to e+ e-, with the coupling structure assumed for each case:
/// Vector       : g  X_mu  e-bar gamma^mu e
/// AxialVector  : g  X_mu  e-bar gamma^mu gamma^5 e
/// Scalar       : g  phi   e-bar e
/// Pseudoscalar : g  a     e-bar i gamma^5 e
enum class BosonSpinParity {
    Vector,
    AxialVector,
    Scalar,
    Pseudoscalar,
};

/// Spin state of the parent along the quantization axis.
/// Unpolarized averages the three (spin 1) or the single (spin 0) state.
/// Longitudinal is the m = 0 state; Transverse is m = +1 or m = -1 (identical distributions).
enum class PolarizationState {
    Unpolarized,
    Longitudinal,
    Transverse,
};

[[nodiscard]] constexpr std::string_view displayName(BosonSpinParity value) noexcept {
    switch (value) {
    case BosonSpinParity::Vector: return "Vector (1-)";
    case BosonSpinParity::AxialVector: return "Axial vector (1+)";
    case BosonSpinParity::Scalar: return "Scalar (0+)";
    case BosonSpinParity::Pseudoscalar: return "Pseudoscalar (0-)";
    }
    return "Unknown";
}

[[nodiscard]] constexpr std::string_view displayName(PolarizationState value) noexcept {
    switch (value) {
    case PolarizationState::Unpolarized: return "Unpolarized";
    case PolarizationState::Longitudinal: return "Longitudinal (m = 0)";
    case PolarizationState::Transverse: return "Transverse (m = +/-1)";
    }
    return "Unknown";
}

[[nodiscard]] constexpr unsigned int spinOf(BosonSpinParity value) noexcept {
    return value == BosonSpinParity::Vector || value == BosonSpinParity::AxialVector ? 1U : 0U;
}

class DecayAngularModel {
public:
    /// Spin-0 bosons only admit PolarizationState::Unpolarized.
    [[nodiscard]] static std::expected<DecayAngularModel, PhysicsError> create(
        BosonSpinParity spinParity, PolarizationState polarization) noexcept;

    [[nodiscard]] BosonSpinParity spinParity() const noexcept { return spinParity_; }
    [[nodiscard]] PolarizationState polarization() const noexcept { return polarization_; }

    /// True when the rest-frame electron direction is uniform on the sphere.
    [[nodiscard]] bool isIsotropic() const noexcept;

    /// Relative density W(cos theta) of the electron direction in the parent rest frame,
    /// scaled so that max over cos theta is exactly 1 for every beta in [0, 1]:
    ///   Vector, m = 0      : 1 - beta^2 cos^2 theta
    ///   Vector, m = +/-1   : 1 - beta^2 sin^2 theta / 2
    ///   Axial,  m = 0      : sin^2 theta
    ///   Axial,  m = +/-1   : (1 + cos^2 theta) / 2
    ///   any unpolarized or spin-0 case: 1
    /// Inputs are clamped to cos theta in [-1, 1] and beta in [0, 1].
    [[nodiscard]] double weight(double cosTheta, double electronBeta) const noexcept;

private:
    DecayAngularModel(BosonSpinParity spinParity, PolarizationState polarization) noexcept
        : spinParity_(spinParity), polarization_(polarization) {}

    BosonSpinParity spinParity_{BosonSpinParity::Vector};
    PolarizationState polarization_{PolarizationState::Unpolarized};
};

/// Electron speed in the rest frame of a parent of mass m: beta = sqrt(1 - 4 m_e^2 / m^2).
[[nodiscard]] std::expected<double, PhysicsError> electronRestFrameBeta(core::Mass parentMass) noexcept;

/// Tree-level partial width Gamma(X -> e+ e-) in MeV for a dimensionless coupling g:
///   Vector       : g^2 m beta (1 + 2 m_e^2/m^2) / (12 pi)
///   AxialVector  : g^2 m beta^3 / (12 pi)
///   Scalar       : g^2 m beta^3 / (8 pi)
///   Pseudoscalar : g^2 m beta / (8 pi)
[[nodiscard]] std::expected<core::Energy, PhysicsError> electronPairWidth(
    BosonSpinParity spinParity, core::Mass parentMass, core::Coupling electronCoupling) noexcept;

/// Proper decay length c tau = hbar c / Gamma in fm.
[[nodiscard]] std::expected<core::Length, PhysicsError> properDecayLength(core::Energy totalWidth) noexcept;

} // namespace x17::physics

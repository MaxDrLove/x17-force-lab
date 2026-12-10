#pragma once

// Hypothetical X17 boson parameters as configured by the user.
// None of these values is an established measurement: X17 is an unconfirmed hypothesis.

#include "core/Provenance.h"
#include "core/Units.h"

#include <optional>
#include <string_view>

namespace x17::models {

/// Spin-parity hypothesis J^P of the mediator.
enum class SpinParity {
    Vector,        // J^P = 1-
    AxialVector,   // J^P = 1+
    Scalar,        // J^P = 0+
    Pseudoscalar,  // J^P = 0-
};

[[nodiscard]] constexpr std::string_view displayName(SpinParity sp) noexcept {
    switch (sp) {
    case SpinParity::Vector: return "Vector";
    case SpinParity::AxialVector: return "Axial vector";
    case SpinParity::Scalar: return "Scalar";
    case SpinParity::Pseudoscalar: return "Pseudoscalar";
    }
    return "Unknown";
}

/// J^P notation, e.g. "1⁻".
[[nodiscard]] constexpr std::string_view jpNotation(SpinParity sp) noexcept {
    switch (sp) {
    case SpinParity::Vector: return "1\u207B";
    case SpinParity::AxialVector: return "1\u207A";
    case SpinParity::Scalar: return "0\u207A";
    case SpinParity::Pseudoscalar: return "0\u207B";
    }
    return "?";
}

/// A parameter value together with its provenance label.
template <typename T>
struct TaggedValue {
    T value{};
    core::Provenance provenance{core::Provenance::HypotheticalParameter};
};

struct X17Hypothesis {
    /// Default mass used by the project specification: 16.9 MeV/c^2, a HYPOTHETICAL value
    /// of the order of the ATOMKI-reported anomalies; it is not a measured particle mass.
    static constexpr core::Mass defaultMass{16.9};

    SpinParity spinParity{SpinParity::Vector};
    TaggedValue<core::Mass> mass{defaultMass, core::Provenance::HypotheticalParameter};
    std::optional<TaggedValue<core::Energy>> width;                // total width Gamma, MeV
    std::optional<TaggedValue<core::Coupling>> electronCoupling;   // dimensionless
    std::optional<TaggedValue<core::Coupling>> protonCoupling;
    std::optional<TaggedValue<core::Coupling>> neutronCoupling;
    std::optional<TaggedValue<double>> branchingRatioToElectrons;  // BR(X -> e+ e-), in [0, 1]
};

} // namespace x17::models

#pragma once

// Replaceable boson models for the X17 hypothesis (docs/PHYSICS.md, "X17 models").
// Every parameter is HYPOTHETICAL: nothing here asserts that a particle exists or that
// any value is established.

#include "core/Provenance.h"
#include "core/Units.h"
#include "physics/DecayModel.h"
#include "physics/ForceMediator.h"
#include "physics/PhysicsError.h"

#include <expected>
#include <memory>
#include <optional>
#include <string_view>

namespace x17::physics {

struct BosonParameters {
    core::Mass mass{};
    std::optional<core::Energy> width;          // total width
    std::optional<core::Coupling> electronCoupling;
    std::optional<core::Coupling> protonCoupling;
    std::optional<core::Coupling> neutronCoupling;
    std::optional<double> branchingRatio;       // BR(X -> e+ e-)
};

/// Generic boson decaying to e+ e-; spin-parity fixes the decay amplitude structure.
class BosonModel {
public:
    virtual ~BosonModel() = default;

    [[nodiscard]] virtual BosonSpinParity spinParity() const noexcept = 0;
    [[nodiscard]] virtual std::string_view name() const noexcept = 0;

    [[nodiscard]] unsigned int spin() const noexcept { return spinOf(spinParity()); }
    [[nodiscard]] const BosonParameters& parameters() const noexcept { return parameters_; }
    [[nodiscard]] static constexpr core::Provenance provenance() noexcept { return core::Provenance::HypotheticalParameter; }

    /// Tree-level Gamma(X -> e+ e-) from the electron coupling (see electronPairWidth).
    [[nodiscard]] std::expected<core::Energy, PhysicsError> electronPairPartialWidth() const noexcept;

    [[nodiscard]] std::expected<DecayAngularModel, PhysicsError> angularModel(PolarizationState polarization) const noexcept {
        return DecayAngularModel::create(spinParity(), polarization);
    }

    /// Equivalent generic mediator, used by the Yukawa potential module.
    [[nodiscard]] std::unique_ptr<ForceMediator> toMediator() const;

protected:
    explicit BosonModel(BosonParameters parameters) noexcept : parameters_(parameters) {}

private:
    BosonParameters parameters_;
};

class X17Model : public BosonModel {
public:
    /// Rejects non-finite values, a non-positive mass, a negative width and a branching
    /// ratio outside [0, 1]. Physical consistency (threshold, width budget, perturbativity)
    /// is assessed separately by diagnostics::PhysicsConsistencyEngine.
    [[nodiscard]] static std::expected<std::unique_ptr<X17Model>, PhysicsError> create(
        BosonSpinParity spinParity, BosonParameters parameters);

protected:
    using BosonModel::BosonModel;
};

class VectorX17 final : public X17Model {
public:
    explicit VectorX17(BosonParameters parameters) noexcept : X17Model(parameters) {}
    [[nodiscard]] BosonSpinParity spinParity() const noexcept override { return BosonSpinParity::Vector; }
    [[nodiscard]] std::string_view name() const noexcept override { return "VectorX17"; }
};

class AxialVectorX17 final : public X17Model {
public:
    explicit AxialVectorX17(BosonParameters parameters) noexcept : X17Model(parameters) {}
    [[nodiscard]] BosonSpinParity spinParity() const noexcept override { return BosonSpinParity::AxialVector; }
    [[nodiscard]] std::string_view name() const noexcept override { return "AxialVectorX17"; }
};

class ScalarX17 final : public X17Model {
public:
    explicit ScalarX17(BosonParameters parameters) noexcept : X17Model(parameters) {}
    [[nodiscard]] BosonSpinParity spinParity() const noexcept override { return BosonSpinParity::Scalar; }
    [[nodiscard]] std::string_view name() const noexcept override { return "ScalarX17"; }
};

class PseudoScalarX17 final : public X17Model {
public:
    explicit PseudoScalarX17(BosonParameters parameters) noexcept : X17Model(parameters) {}
    [[nodiscard]] BosonSpinParity spinParity() const noexcept override { return BosonSpinParity::Pseudoscalar; }
    [[nodiscard]] std::string_view name() const noexcept override { return "PseudoScalarX17"; }
};

} // namespace x17::physics

#pragma once

#include "core/Units.h"

#include <optional>
#include <string_view>

namespace x17::physics {

enum class MediatorKind {
    Scalar,
    Pseudoscalar,
    Vector,
    AxialVector,
};

enum class MediatorParity {
    Positive,
    Negative,
};

enum class FermionSpecies {
    Electron,
    Proton,
    Neutron,
};

struct MediatorParameters {
    core::Mass mass{};
    std::optional<core::Energy> width;
    std::optional<core::Coupling> electronCoupling;
    std::optional<core::Coupling> protonCoupling;
    std::optional<core::Coupling> neutronCoupling;
};

/// Generic mediator properties, independent of the X17 hypothesis model.
class ForceMediator {
public:
    explicit ForceMediator(MediatorParameters parameters) noexcept : parameters_(parameters) {}
    virtual ~ForceMediator() = default;

    [[nodiscard]] virtual MediatorKind kind() const noexcept = 0;
    [[nodiscard]] virtual std::string_view name() const noexcept = 0;
    [[nodiscard]] virtual unsigned int spin() const noexcept = 0;
    [[nodiscard]] virtual MediatorParity parity() const noexcept = 0;

    /// Central, spin-independent static-potential sign; absent for spin-dependent models.
    [[nodiscard]] virtual std::optional<double> centralPotentialSign() const noexcept = 0;
    [[nodiscard]] const MediatorParameters& parameters() const noexcept { return parameters_; }

private:
    MediatorParameters parameters_;
};

class ScalarMediator final : public ForceMediator {
public:
    using ForceMediator::ForceMediator;
    [[nodiscard]] MediatorKind kind() const noexcept override { return MediatorKind::Scalar; }
    [[nodiscard]] std::string_view name() const noexcept override { return "Scalar"; }
    [[nodiscard]] unsigned int spin() const noexcept override { return 0; }
    [[nodiscard]] MediatorParity parity() const noexcept override { return MediatorParity::Positive; }
    [[nodiscard]] std::optional<double> centralPotentialSign() const noexcept override { return -1.0; }
};

class PseudoscalarMediator final : public ForceMediator {
public:
    using ForceMediator::ForceMediator;
    [[nodiscard]] MediatorKind kind() const noexcept override { return MediatorKind::Pseudoscalar; }
    [[nodiscard]] std::string_view name() const noexcept override { return "Pseudoscalar"; }
    [[nodiscard]] unsigned int spin() const noexcept override { return 0; }
    [[nodiscard]] MediatorParity parity() const noexcept override { return MediatorParity::Negative; }
    [[nodiscard]] std::optional<double> centralPotentialSign() const noexcept override { return std::nullopt; }
};

class VectorMediator final : public ForceMediator {
public:
    using ForceMediator::ForceMediator;
    [[nodiscard]] MediatorKind kind() const noexcept override { return MediatorKind::Vector; }
    [[nodiscard]] std::string_view name() const noexcept override { return "Vector"; }
    [[nodiscard]] unsigned int spin() const noexcept override { return 1; }
    [[nodiscard]] MediatorParity parity() const noexcept override { return MediatorParity::Negative; }
    [[nodiscard]] std::optional<double> centralPotentialSign() const noexcept override { return 1.0; }
};

class AxialVectorMediator final : public ForceMediator {
public:
    using ForceMediator::ForceMediator;
    [[nodiscard]] MediatorKind kind() const noexcept override { return MediatorKind::AxialVector; }
    [[nodiscard]] std::string_view name() const noexcept override { return "Axial vector"; }
    [[nodiscard]] unsigned int spin() const noexcept override { return 1; }
    [[nodiscard]] MediatorParity parity() const noexcept override { return MediatorParity::Positive; }
    [[nodiscard]] std::optional<double> centralPotentialSign() const noexcept override { return std::nullopt; }
};

[[nodiscard]] constexpr std::string_view describe(MediatorParity parity) noexcept {
    switch (parity) {
    case MediatorParity::Positive: return "+";
    case MediatorParity::Negative: return "-";
    }
    return "?";
}

} // namespace x17::physics

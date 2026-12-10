#pragma once

// Particle entities of the engine. Rest masses come from CODATA constants (leptons)
// or must be supplied with documented provenance (nuclei); none is invented here.

#include "core/Units.h"
#include "physics/Constants.h"
#include "physics/FourVector.h"
#include "physics/PhysicsError.h"

#include <cmath>
#include <expected>
#include <optional>
#include <string>
#include <utility>

namespace x17::physics {

enum class ParticleKind {
    Electron,
    Positron,
    Nucleus,
};

class Particle {
public:
    /// Relative tolerance on |p^2 - m^2| / E^2 accepted by setFourMomentum.
    static constexpr double onShellRelativeTolerance = 1e-9;

    virtual ~Particle() = default;

    [[nodiscard]] virtual ParticleKind kind() const noexcept = 0;
    [[nodiscard]] virtual std::string name() const = 0;
    /// Electric charge in units of the elementary charge e.
    [[nodiscard]] virtual int charge() const noexcept = 0;
    /// Rest mass when known; nuclei without a supplied mass return std::nullopt.
    [[nodiscard]] virtual std::optional<core::Mass> restMass() const noexcept = 0;

    [[nodiscard]] const FourVector& fourMomentum() const noexcept { return momentum_; }

    /// Assigns a lab four-momentum. When the rest mass is known the vector must be on shell:
    /// |E^2 - |p|^2 - m^2| <= onShellRelativeTolerance * E^2.
    [[nodiscard]] std::expected<void, PhysicsError> setFourMomentum(const FourVector& momentum) noexcept {
        if (!momentum.isFinite()) {
            return std::unexpected(PhysicsError::NonFiniteInput);
        }
        if (momentum.energy().value() <= 0.0) {
            return std::unexpected(PhysicsError::NonPositiveEnergy);
        }
        if (const auto mass = restMass()) {
            const double energy = momentum.energy().value();
            const double offShell = momentum.invariantMassSquared() - mass->value() * mass->value();
            if (std::abs(offShell) > onShellRelativeTolerance * energy * energy) {
                return std::unexpected(PhysicsError::InvalidParameter);
            }
        }
        momentum_ = momentum;
        return {};
    }

protected:
    Particle() = default;
    Particle(const Particle&) = default;
    Particle& operator=(const Particle&) = default;
    Particle(Particle&&) noexcept = default;
    Particle& operator=(Particle&&) noexcept = default;

private:
    FourVector momentum_{};
};

class Electron final : public Particle {
public:
    [[nodiscard]] ParticleKind kind() const noexcept override { return ParticleKind::Electron; }
    [[nodiscard]] std::string name() const override { return "electron"; }
    [[nodiscard]] int charge() const noexcept override { return -1; }
    [[nodiscard]] std::optional<core::Mass> restMass() const noexcept override { return constants::electronMass; }
};

class Positron final : public Particle {
public:
    [[nodiscard]] ParticleKind kind() const noexcept override { return ParticleKind::Positron; }
    [[nodiscard]] std::string name() const override { return "positron"; }
    [[nodiscard]] int charge() const noexcept override { return 1; }
    [[nodiscard]] std::optional<core::Mass> restMass() const noexcept override { return constants::electronMass; }
};

/// Nucleus identified by (Z, N). The rest mass is optional and must come from a documented
/// source (for example a versioned dataset); the software never fills it in by itself.
class Nucleus final : public Particle {
public:
    [[nodiscard]] static std::expected<Nucleus, PhysicsError> create(
        std::string label, unsigned int protonNumber, unsigned int neutronNumber,
        std::optional<core::Mass> mass = std::nullopt) {
        if (protonNumber == 0U) {
            return std::unexpected(PhysicsError::InvalidParameter);
        }
        if (mass && (!mass->isFinite() || mass->value() <= 0.0)) {
            return std::unexpected(PhysicsError::NonPositiveMass);
        }
        return Nucleus{std::move(label), protonNumber, neutronNumber, mass};
    }

    [[nodiscard]] ParticleKind kind() const noexcept override { return ParticleKind::Nucleus; }
    [[nodiscard]] std::string name() const override {
        return label_.empty()
            ? "Z=" + std::to_string(protonNumber_) + ", N=" + std::to_string(neutronNumber_)
            : label_;
    }
    [[nodiscard]] int charge() const noexcept override { return static_cast<int>(protonNumber_); }
    [[nodiscard]] std::optional<core::Mass> restMass() const noexcept override { return mass_; }
    [[nodiscard]] unsigned int protonNumber() const noexcept { return protonNumber_; }
    [[nodiscard]] unsigned int neutronNumber() const noexcept { return neutronNumber_; }
    [[nodiscard]] unsigned int massNumber() const noexcept { return protonNumber_ + neutronNumber_; }

private:
    Nucleus(std::string label, unsigned int protonNumber, unsigned int neutronNumber, std::optional<core::Mass> mass)
        : label_(std::move(label)), protonNumber_(protonNumber), neutronNumber_(neutronNumber), mass_(mass) {}

    std::string label_;
    unsigned int protonNumber_{};
    unsigned int neutronNumber_{};
    std::optional<core::Mass> mass_;
};

} // namespace x17::physics

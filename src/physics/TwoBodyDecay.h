#pragma once

#include "core/Units.h"
#include "physics/FourVector.h"

#include <expected>

namespace x17::physics {

/// A finite direction vector whose magnitude is one within numerical tolerance.
class UnitDirection3 {
public:
    [[nodiscard]] static std::expected<UnitDirection3, PhysicsError> create(const Vector3& direction) noexcept;

    [[nodiscard]] constexpr const Vector3& value() const noexcept { return value_; }

private:
    explicit constexpr UnitDirection3(const Vector3& value) noexcept : value_(value) {}

    Vector3 value_{};
};

struct ElectronPair {
    FourVector electron;
    FourVector positron;
    FourVector parent;
    core::Mass parentMass;
};

class TwoBodyDecay {
public:
    /// Decay a timelike parent into an electron-positron pair.
    ///
    /// direction defines the electron direction in the parent's rest frame.
    /// The positron is emitted back-to-back. The parent boost is then applied
    /// to both products to return laboratory-frame four-momenta.
    [[nodiscard]] static std::expected<ElectronPair, PhysicsError> toElectronPair(
        const FourVector& parent, const UnitDirection3& direction) noexcept;
};

} // namespace x17::physics

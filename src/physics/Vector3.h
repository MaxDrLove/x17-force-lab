#pragma once

#include <cmath>

namespace x17::physics {

/// Plain Cartesian 3-vector of doubles. The physical unit is given by context
/// (MeV/c for momenta, dimensionless for velocities beta).
struct Vector3 {
    double x{0.0};
    double y{0.0};
    double z{0.0};

    [[nodiscard]] constexpr double dot(const Vector3& o) const noexcept { return x * o.x + y * o.y + z * o.z; }
    [[nodiscard]] constexpr double norm2() const noexcept { return dot(*this); }
    [[nodiscard]] double norm() const noexcept { return std::sqrt(norm2()); }
    [[nodiscard]] bool isFinite() const noexcept { return std::isfinite(x) && std::isfinite(y) && std::isfinite(z); }

    [[nodiscard]] friend constexpr Vector3 operator+(const Vector3& a, const Vector3& b) noexcept { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
    [[nodiscard]] friend constexpr Vector3 operator-(const Vector3& a, const Vector3& b) noexcept { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
    [[nodiscard]] friend constexpr Vector3 operator-(const Vector3& a) noexcept { return {-a.x, -a.y, -a.z}; }
    [[nodiscard]] friend constexpr Vector3 operator*(const Vector3& a, double k) noexcept { return {a.x * k, a.y * k, a.z * k}; }
    [[nodiscard]] friend constexpr Vector3 operator*(double k, const Vector3& a) noexcept { return a * k; }
    [[nodiscard]] friend constexpr Vector3 operator/(const Vector3& a, double k) noexcept { return {a.x / k, a.y / k, a.z / k}; }
    friend constexpr bool operator==(const Vector3&, const Vector3&) noexcept = default;
};

} // namespace x17::physics

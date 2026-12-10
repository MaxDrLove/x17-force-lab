#pragma once

// Status of fits and hypothesis evaluations. A hypothesis is reported as
// Compatible / Disfavored / Excluded only after the corresponding calculation
// has actually been executed; the initial state is always "not evaluated".

#include <array>
#include <string_view>

namespace x17::models {

enum class FitStatus {
    NotRun,
    Running,
    Compatible,
    Disfavored,
    Excluded,
};

[[nodiscard]] constexpr std::string_view displayName(FitStatus s) noexcept {
    switch (s) {
    case FitStatus::NotRun: return "Not run";
    case FitStatus::Running: return "Running";
    case FitStatus::Compatible: return "Compatible";
    case FitStatus::Disfavored: return "Disfavored";
    case FitStatus::Excluded: return "Excluded";
    }
    return "Unknown";
}

enum class HypothesisKind {
    StandardModel,
    X17Vector,
    X17Axial,
    Scalar,
    Pseudoscalar,
};

inline constexpr std::array allHypothesisKinds{
    HypothesisKind::StandardModel, HypothesisKind::X17Vector, HypothesisKind::X17Axial,
    HypothesisKind::Scalar, HypothesisKind::Pseudoscalar,
};

[[nodiscard]] constexpr std::string_view displayName(HypothesisKind k) noexcept {
    switch (k) {
    case HypothesisKind::StandardModel: return "STANDARD MODEL";
    case HypothesisKind::X17Vector: return "X17 VECTOR";
    case HypothesisKind::X17Axial: return "X17 AXIAL";
    case HypothesisKind::Scalar: return "SCALAR";
    case HypothesisKind::Pseudoscalar: return "PSEUDOSCALAR";
    }
    return "UNKNOWN";
}

enum class EvaluationStatus {
    NotEvaluated,
    Running,
    Compatible,
    Disfavored,
    Excluded,
};

[[nodiscard]] constexpr std::string_view displayName(EvaluationStatus s) noexcept {
    switch (s) {
    case EvaluationStatus::NotEvaluated: return "Not evaluated";
    case EvaluationStatus::Running: return "Running";
    case EvaluationStatus::Compatible: return "Compatible";
    case EvaluationStatus::Disfavored: return "Disfavored";
    case EvaluationStatus::Excluded: return "Excluded";
    }
    return "Unknown";
}

} // namespace x17::models

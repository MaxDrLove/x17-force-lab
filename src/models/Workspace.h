#pragma once

// In-memory application state (the "Model" of MVC) shared by the controllers.
// Owned by controllers::ApplicationController; no WinUI types.

#include "models/HypothesisStatus.h"
#include "models/SimulationSettings.h"
#include "models/X17Hypothesis.h"

#include <atomic>
#include <cstdint>
#include <map>

namespace x17::models {

enum class ThemePreference {
    System,
    Light,
    Dark,
};

struct AppSettings {
    ThemePreference theme{ThemePreference::System};
};

struct Workspace {
    X17Hypothesis x17{};
    /// Event Simulator settings used by the next run (and saved with the project).
    SimulationSettings simulation{};
    /// Number of Monte-Carlo events produced by completed simulations in this session.
    std::atomic_uint64_t completedMonteCarloEvents{0};
    FitStatus fitStatus{FitStatus::NotRun};
    std::map<HypothesisKind, EvaluationStatus> hypothesisStatus{
        {HypothesisKind::StandardModel, EvaluationStatus::NotEvaluated},
        {HypothesisKind::X17Vector, EvaluationStatus::NotEvaluated},
        {HypothesisKind::X17Axial, EvaluationStatus::NotEvaluated},
        {HypothesisKind::Scalar, EvaluationStatus::NotEvaluated},
        {HypothesisKind::Pseudoscalar, EvaluationStatus::NotEvaluated},
    };
    AppSettings settings{};
};

} // namespace x17::models

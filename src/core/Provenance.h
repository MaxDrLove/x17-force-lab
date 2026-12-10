#pragma once

// Provenance categories that every displayed or stored value must carry.
// The project specification requires a strict distinction between these
// categories; the UI shows the label text (never colour alone).

#include <string_view>

namespace x17::core {

enum class Provenance {
    ExperimentalData,           // measured data with documented source
    PublishedParameter,         // value quoted from a publication / reference table
    HypotheticalParameter,      // assumption chosen by the user or by a default
    SimulatedData,              // produced by a simulation run of this software
    StatisticalResult,          // output of a statistical procedure
    TheoreticalInterpretation,  // model-dependent interpretation / theory curve
    PhysicalConstant,           // CODATA / exact SI constant
    UserInput,                  // value entered by the user, not yet classified
    Computed,                   // deterministic calculation from other labelled values (inherits their status)
};

[[nodiscard]] constexpr std::string_view label(Provenance p) noexcept {
    switch (p) {
    case Provenance::ExperimentalData: return "EXPERIMENTAL DATA";
    case Provenance::PublishedParameter: return "PUBLISHED PARAMETER";
    case Provenance::HypotheticalParameter: return "HYPOTHETICAL";
    case Provenance::SimulatedData: return "SIMULATION";
    case Provenance::StatisticalResult: return "STATISTICAL RESULT";
    case Provenance::TheoreticalInterpretation: return "THEORY";
    case Provenance::PhysicalConstant: return "PHYSICAL CONSTANT";
    case Provenance::UserInput: return "USER INPUT";
    case Provenance::Computed: return "COMPUTED";
    }
    return "UNKNOWN";
}

} // namespace x17::core

#pragma once

#include "core/Provenance.h"
#include "core/Units.h"

#include <expected>
#include <cstddef>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace x17::data {

struct NuclearTransition {
    std::string isotope;
    unsigned int protonNumber{};
    unsigned int neutronNumber{};
    std::optional<core::Energy> excitationEnergy;
    std::optional<core::Energy> excitationEnergyUncertainty;
    std::optional<std::string> initialSpinParity;
    std::optional<std::string> finalSpinParity;
    std::optional<std::string> transitionType;
};

struct NuclearDataset {
    std::string formatVersion;
    std::string name;
    std::string version;
    core::Provenance provenance{core::Provenance::PublishedParameter};
    std::string source;
    std::vector<NuclearTransition> transitions;
};

enum class NuclearAtlasError {
    FileOpenFailed,
    FileReadFailed,
    FileTooLarge,
    InvalidJson,
    UnsupportedFormatVersion,
    MissingField,
    InvalidField,
    InconsistentNucleonCount,
    EmptyDataset,
    TooManyTransitions,
};

[[nodiscard]] constexpr const char* describe(NuclearAtlasError error) noexcept {
    switch (error) {
    case NuclearAtlasError::FileOpenFailed: return "Unable to open the nuclear data file.";
    case NuclearAtlasError::FileReadFailed: return "Unable to read the nuclear data file.";
    case NuclearAtlasError::FileTooLarge: return "The nuclear data file exceeds the 10 MiB size limit.";
    case NuclearAtlasError::InvalidJson: return "The nuclear data file is not valid UTF-8 JSON.";
    case NuclearAtlasError::UnsupportedFormatVersion: return "Unsupported nuclear data format version; version 1.x is required.";
    case NuclearAtlasError::MissingField: return "A required nuclear dataset field is missing.";
    case NuclearAtlasError::InvalidField: return "A nuclear dataset field has an invalid value or type.";
    case NuclearAtlasError::InconsistentNucleonCount: return "Isotope mass number does not equal proton number plus neutron number.";
    case NuclearAtlasError::EmptyDataset: return "The nuclear dataset contains no transitions.";
    case NuclearAtlasError::TooManyTransitions: return "The nuclear dataset exceeds the 10000-transition limit.";
    }
    return "Unknown nuclear dataset error.";
}

class NuclearAtlas {
public:
    static constexpr std::size_t MaximumFileBytes = 10 * 1024 * 1024;
    static constexpr std::size_t MaximumTransitions = 10'000;

    [[nodiscard]] static std::expected<NuclearDataset, NuclearAtlasError> parseJson(
        std::string_view jsonText);
    [[nodiscard]] static std::expected<NuclearDataset, NuclearAtlasError> loadFile(
        const std::filesystem::path& path);
};

} // namespace x17::data

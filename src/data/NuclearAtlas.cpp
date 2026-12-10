#include "data/NuclearAtlas.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <charconv>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <iterator>
#include <limits>
#include <system_error>
#include <utility>

namespace x17::data {

namespace {

using Json = nlohmann::json;
using Error = NuclearAtlasError;

[[nodiscard]] bool hasNonWhitespace(std::string_view value) noexcept {
    return std::ranges::any_of(value, [](unsigned char ch) {
        return std::isspace(ch) == 0;
    });
}

[[nodiscard]] std::expected<std::string, Error> requiredString(const Json& object, const char* key) {
    if (!object.contains(key)) {
        return std::unexpected(Error::MissingField);
    }
    if (!object[key].is_string()) {
        return std::unexpected(Error::InvalidField);
    }
    auto value = object[key].get<std::string>();
    if (value.size() > 4096 || !hasNonWhitespace(value)) {
        return std::unexpected(Error::InvalidField);
    }
    return value;
}

[[nodiscard]] std::expected<std::optional<std::string>, Error> optionalString(
    const Json& object, const char* key) {
    if (!object.contains(key)) {
        return std::unexpected(Error::MissingField);
    }
    if (object[key].is_null()) {
        return std::optional<std::string>{};
    }
    if (!object[key].is_string()) {
        return std::unexpected(Error::InvalidField);
    }
    auto value = object[key].get<std::string>();
    if (value.size() > 256 || !hasNonWhitespace(value)) {
        return std::unexpected(Error::InvalidField);
    }
    return std::optional<std::string>{std::move(value)};
}

[[nodiscard]] std::expected<unsigned int, Error> unsignedInteger(const Json& object, const char* key) {
    if (!object.contains(key)) {
        return std::unexpected(Error::MissingField);
    }
    const auto& value = object[key];
    if (value.is_number_unsigned()) {
        const auto number = value.get<std::uint64_t>();
        if (number <= std::numeric_limits<unsigned int>::max()) {
            return static_cast<unsigned int>(number);
        }
    } else if (value.is_number_integer()) {
        const auto number = value.get<std::int64_t>();
        if (number >= 0 && static_cast<std::uint64_t>(number) <= std::numeric_limits<unsigned int>::max()) {
            return static_cast<unsigned int>(number);
        }
    }
    return std::unexpected(Error::InvalidField);
}

[[nodiscard]] std::expected<std::optional<double>, Error> optionalFiniteNumber(
    const Json& object, const char* key) {
    if (!object.contains(key)) {
        return std::unexpected(Error::MissingField);
    }
    const auto& value = object[key];
    if (value.is_null()) {
        return std::optional<double>{};
    }
    if (!value.is_number()) {
        return std::unexpected(Error::InvalidField);
    }
    const double number = value.get<double>();
    if (!std::isfinite(number) || number < 0.0) {
        return std::unexpected(Error::InvalidField);
    }
    return std::optional<double>{number};
}

[[nodiscard]] std::expected<unsigned int, Error> massNumber(std::string_view isotope) {
    std::size_t digits = 0;
    while (digits < isotope.size() && isotope[digits] >= '0' && isotope[digits] <= '9') {
        ++digits;
    }
    if (digits == 0 || digits == isotope.size() || isotope.front() == '0') {
        return std::unexpected(Error::InvalidField);
    }
    const auto* begin = isotope.data();
    const auto* end = begin + digits;
    unsigned int result{};
    const auto parsed = std::from_chars(begin, end, result);
    if (parsed.ec != std::errc{} || parsed.ptr != end || result == 0) {
        return std::unexpected(Error::InvalidField);
    }
    const auto symbol = isotope.substr(digits);
    if (symbol.empty() || symbol.size() > 3 || symbol.front() < 'A' || symbol.front() > 'Z') {
        return std::unexpected(Error::InvalidField);
    }
    for (std::size_t i = 1; i < symbol.size(); ++i) {
        if (symbol[i] < 'a' || symbol[i] > 'z') {
            return std::unexpected(Error::InvalidField);
        }
    }
    return result;
}

[[nodiscard]] std::expected<core::Provenance, Error> parseProvenance(std::string_view value) {
    if (value == core::label(core::Provenance::PublishedParameter)) {
        return core::Provenance::PublishedParameter;
    }
    if (value == core::label(core::Provenance::ExperimentalData)) {
        return core::Provenance::ExperimentalData;
    }
    if (value == core::label(core::Provenance::UserInput)) {
        return core::Provenance::UserInput;
    }
    return std::unexpected(Error::InvalidField);
}

[[nodiscard]] bool supportedFormatVersion(std::string_view version) noexcept {
    const auto dot = version.find('.');
    if (dot == std::string_view::npos || dot == 0 || dot + 1 == version.size()) {
        return false;
    }
    unsigned int major{};
    unsigned int minor{};
    const auto majorResult = std::from_chars(version.data(), version.data() + dot, major);
    const auto minorResult = std::from_chars(version.data() + dot + 1, version.data() + version.size(), minor);
    return majorResult.ec == std::errc{} && majorResult.ptr == version.data() + dot &&
        minorResult.ec == std::errc{} && minorResult.ptr == version.data() + version.size() && major == 1;
}

[[nodiscard]] std::expected<NuclearTransition, Error> parseTransition(const Json& value) {
    if (!value.is_object()) {
        return std::unexpected(Error::InvalidField);
    }

    NuclearTransition transition;
    const auto isotope = requiredString(value, "isotope");
    const auto protonNumber = unsignedInteger(value, "protonNumber");
    const auto neutronNumber = unsignedInteger(value, "neutronNumber");
    if (!isotope) return std::unexpected(isotope.error());
    if (!protonNumber) return std::unexpected(protonNumber.error());
    if (!neutronNumber) return std::unexpected(neutronNumber.error());

    const auto mass = massNumber(*isotope);
    if (!mass) return std::unexpected(mass.error());
    if (*protonNumber == 0 ||
        static_cast<std::uint64_t>(*protonNumber) + *neutronNumber != *mass) {
        return std::unexpected(Error::InconsistentNucleonCount);
    }

    if (!value.contains("excitationEnergy")) {
        return std::unexpected(Error::MissingField);
    }
    const auto& energy = value["excitationEnergy"];
    if (!energy.is_object()) {
        return std::unexpected(Error::InvalidField);
    }
    const auto unit = requiredString(energy, "unit");
    const auto amount = optionalFiniteNumber(energy, "value");
    const auto uncertainty = optionalFiniteNumber(energy, "uncertainty");
    if (!unit) return std::unexpected(unit.error());
    if (*unit != "MeV") return std::unexpected(Error::InvalidField);
    if (!amount) return std::unexpected(amount.error());
    if (!uncertainty) return std::unexpected(uncertainty.error());

    const auto initialSpinParity = optionalString(value, "initialSpinParity");
    const auto finalSpinParity = optionalString(value, "finalSpinParity");
    const auto transitionType = optionalString(value, "transitionType");
    if (!initialSpinParity) return std::unexpected(initialSpinParity.error());
    if (!finalSpinParity) return std::unexpected(finalSpinParity.error());
    if (!transitionType) return std::unexpected(transitionType.error());

    transition.isotope = *isotope;
    transition.protonNumber = *protonNumber;
    transition.neutronNumber = *neutronNumber;
    if (*amount) transition.excitationEnergy = core::Energy{**amount};
    if (*uncertainty) transition.excitationEnergyUncertainty = core::Energy{**uncertainty};
    transition.initialSpinParity = *initialSpinParity;
    transition.finalSpinParity = *finalSpinParity;
    transition.transitionType = *transitionType;
    return transition;
}

} // namespace

std::expected<NuclearDataset, NuclearAtlasError> NuclearAtlas::parseJson(std::string_view jsonText) {
    if (jsonText.size() > MaximumFileBytes) {
        return std::unexpected(Error::FileTooLarge);
    }
    Json root;
    try {
        root = Json::parse(jsonText.begin(), jsonText.end());
    } catch (const Json::parse_error&) {
        return std::unexpected(Error::InvalidJson);
    }
    if (!root.is_object()) {
        return std::unexpected(Error::InvalidJson);
    }

    const auto formatVersion = requiredString(root, "formatVersion");
    if (!formatVersion) return std::unexpected(formatVersion.error());
    if (!supportedFormatVersion(*formatVersion)) {
        return std::unexpected(Error::UnsupportedFormatVersion);
    }
    if (!root.contains("dataset")) {
        return std::unexpected(Error::MissingField);
    }
    const auto& metadata = root["dataset"];
    if (!metadata.is_object()) {
        return std::unexpected(Error::InvalidField);
    }
    const auto name = requiredString(metadata, "name");
    const auto version = requiredString(metadata, "version");
    const auto provenanceText = requiredString(metadata, "provenance");
    const auto source = requiredString(metadata, "source");
    if (!name) return std::unexpected(name.error());
    if (!version) return std::unexpected(version.error());
    if (!provenanceText) return std::unexpected(provenanceText.error());
    if (!source) return std::unexpected(source.error());
    const auto provenance = parseProvenance(*provenanceText);
    if (!provenance) return std::unexpected(provenance.error());

    if (!root.contains("transitions")) {
        return std::unexpected(Error::MissingField);
    }
    const auto& transitionValues = root["transitions"];
    if (!transitionValues.is_array()) {
        return std::unexpected(Error::InvalidField);
    }
    if (transitionValues.empty()) {
        return std::unexpected(Error::EmptyDataset);
    }
    if (transitionValues.size() > MaximumTransitions) {
        return std::unexpected(Error::TooManyTransitions);
    }

    NuclearDataset result{
        .formatVersion = *formatVersion,
        .name = *name,
        .version = *version,
        .provenance = *provenance,
        .source = *source};
    result.transitions.reserve(transitionValues.size());
    for (const auto& value : transitionValues) {
        auto transition = parseTransition(value);
        if (!transition) return std::unexpected(transition.error());
        result.transitions.push_back(std::move(*transition));
    }
    return result;
}

std::expected<NuclearDataset, NuclearAtlasError> NuclearAtlas::loadFile(
    const std::filesystem::path& path) {
    std::error_code sizeError;
    const auto size = std::filesystem::file_size(path, sizeError);
    if (!sizeError && size > MaximumFileBytes) {
        return std::unexpected(Error::FileTooLarge);
    }

    std::ifstream input(path, std::ios::binary);
    if (!input) {
        return std::unexpected(Error::FileOpenFailed);
    }
    std::string contents{std::istreambuf_iterator<char>{input}, std::istreambuf_iterator<char>{}};
    if (input.bad()) {
        return std::unexpected(Error::FileReadFailed);
    }
    return parseJson(contents);
}

} // namespace x17::data

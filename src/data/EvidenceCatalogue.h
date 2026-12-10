#pragma once

#include "core/Provenance.h"

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace x17::data {

inline constexpr char EvidenceCatalogueVersion[] = "1.1";

struct PublishedValue {
    std::string name;
    double value{};
    std::string unit;
    std::optional<double> uncertainty;
    std::string meaning;
};

struct PublishedMass {
    double value{};
    double statistical{};
    std::optional<double> systematic;
};

struct CouplingExclusion {
    double lower{};
    double upper{};
    double benchmarkMassMeV{};
    std::string assumptions;
};

struct PublishedRegionCount {
    std::string region;
    std::uint64_t observed{};
    double expectedBackground{};
    double backgroundUncertainty{};
};

struct PublishedCountingReference {
    std::string source;
    double luminosityInverseFb{};
    std::vector<PublishedRegionCount> controls;
    PublishedRegionCount signal;
};

struct EvidenceRecord {
    std::string id;
    std::string experiment;
    std::string channel;
    std::string source;
    std::string locator;
    std::string finding;
    std::string limitations;
    core::Provenance provenance{core::Provenance::PublishedParameter};
    std::string massFamily;
    bool baselineMass{};
    std::optional<PublishedMass> mass;
    std::optional<CouplingExclusion> couplingExclusion;
    std::vector<PublishedValue> values;
    std::optional<PublishedCountingReference> countingReference;
};

[[nodiscard]] std::span<const EvidenceRecord> evidenceCatalogue();
[[nodiscard]] std::string evidenceCatalogueScope();
[[nodiscard]] std::string evidenceRecordText(const EvidenceRecord& record);
[[nodiscard]] std::string evidenceCatalogueText();
[[nodiscard]] std::string evidenceCatalogueJson();

} // namespace x17::data

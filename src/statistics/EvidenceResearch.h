#pragma once

#include "data/EvidenceCatalogue.h"
#include "physics/DecayModel.h"
#include "statistics/MassResearch.h"

#include <utility>

namespace x17::statistics {

struct EvidenceScanOptions {
    double minimumElectronCoupling{1e-5};
    double maximumElectronCoupling{1e-2};
    std::size_t couplingPoints{121};
};

struct EvidenceAudit {
    std::string id;
    std::string disposition;
};

struct FamilyFit {
    std::vector<std::string> records;
    double correlation{};
    MassCompatibility fit;
    bool converged{};
    bool boundaryLimited{};
    double hypotheticalRangeFm{};
};

enum class BoundAssessment { ExcludedUnderAssumptions, NotCovered, Boundary };

struct CouplingPoint {
    double epsilon{};
    BoundAssessment assessment{BoundAssessment::NotCovered};
};

struct CouplingScan {
    std::string recordId;
    data::CouplingExclusion bound;
    std::vector<CouplingPoint> points;
    std::size_t excludedPoints{};
};

struct DecayScales {
    double totalWidthEV{};
    double properLengthMm{};
};

struct LifetimeEndpoints {
    DecayScales atShortLifetime;
    DecayScales atLongLifetime;
};

struct ElectronCouplingCeiling {
    physics::BosonSpinParity spin;
    double central{};
    std::optional<std::pair<double, double>> endpointRange;
};

struct LifetimeConversion {
    static constexpr core::Mass referenceMass{17.0}; // fixed hypothesis, not a fitted mass
    std::string recordId;
    double lifetimePs{};
    DecayScales central;
    std::optional<LifetimeEndpoints> endpoints;
    std::vector<ElectronCouplingCeiling> ceilings;
};

struct EvidenceExploration {
    EvidenceScanOptions options;
    std::vector<EvidenceAudit> audit;
    std::vector<FamilyFit> familyFits;
    std::vector<CouplingScan> couplingScans;
    std::vector<LifetimeConversion> lifetimes;
    struct CountingCheck {
        data::PublishedCountingReference input;
        double profiledNullBackground{};
        double sqrtQ0{};
    };
    std::vector<CountingCheck> countingChecks;
};

[[nodiscard]] std::expected<EvidenceExploration, ResearchError> exploreEvidence(
    const MassResearchOptions& massOptions, const EvidenceScanOptions& scanOptions = {},
    std::stop_token stop = {}, const StatisticsProgress& progress = {});
[[nodiscard]] std::string evidenceExplorationReport(const EvidenceExploration& result);

} // namespace x17::statistics

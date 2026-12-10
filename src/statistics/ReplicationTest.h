#pragma once

#include "core/Provenance.h"

#include <cstdint>
#include <expected>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace x17::statistics {

struct ReplicationError {
    std::string message;
};

[[nodiscard]] inline const std::string& describe(const ReplicationError& error) { return error.message; }

struct ReplicationChannel {
    std::string id;
    std::string sampleId;
    std::string selectionId;
    std::string selection;
    double exposure{};
    std::string exposureUnit;
    std::string modelBasis;
    double lowerTransfer{};
    double upperTransfer{};
    double minimumSignalFraction{}; // Minimum signal / on-region background.
};

struct ReplicationPlan {
    std::string protocolId;
    std::string hypothesis;
    std::string predictionSource;
    std::vector<std::string> developmentSampleIds;
    double familyAlpha{};
    std::vector<ReplicationChannel> channels;
};

struct ReplicationCount {
    std::string id;
    std::string sampleId;
    std::string selectionId;
    double exposure{};
    std::string exposureUnit;
    std::string source;
    std::string version;
    core::Provenance provenance{core::Provenance::UserInput};
    std::uint64_t on{};
    std::uint64_t off{};
};

struct ReplicationData {
    std::string protocolId;
    std::string independenceBasis;
    bool disjointFromDevelopment{};
    bool independentOnOff{};
    bool fixedExposure{};
    std::vector<ReplicationCount> channels;
};

struct ReplicationChannelResult {
    double excessP{};
    double deficitP{};
    double adjustedExcessP{};
    double adjustedDeficitP{};
    bool backgroundRejected{};
    bool minimumPredictionRejected{};
};

struct ReplicationResult {
    ReplicationData data;
    double perTestAlpha{};
    std::vector<ReplicationChannelResult> channels; // Plan order, never ranked by outcome.
};

class ReplicationTest {
public:
    static constexpr std::size_t MaximumFileBytes = 256 * 1024;
    static constexpr std::size_t MaximumChannels = 8;

    [[nodiscard]] static std::expected<ReplicationPlan, ReplicationError> parsePlan(std::string_view text);
    [[nodiscard]] static std::expected<ReplicationData, ReplicationError> parseData(std::string_view text);
    [[nodiscard]] static std::expected<ReplicationPlan, ReplicationError> loadPlan(const std::filesystem::path& path);
    [[nodiscard]] static std::expected<ReplicationData, ReplicationError> loadData(const std::filesystem::path& path);
    [[nodiscard]] static std::expected<ReplicationResult, ReplicationError> evaluate(
        const ReplicationPlan& plan, const ReplicationData& data);
    [[nodiscard]] static std::string planJson(const ReplicationPlan& plan);
    [[nodiscard]] static std::string report(const ReplicationPlan& plan, const ReplicationResult& result);
};

} // namespace x17::statistics

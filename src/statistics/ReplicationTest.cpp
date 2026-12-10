#include "statistics/ReplicationTest.h"
#include "statistics/OnOffPower.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <format>
#include <fstream>
#include <set>

namespace x17::statistics {
namespace {

using Json = nlohmann::json;

auto failure(std::string message) { return std::unexpected(ReplicationError{std::move(message)}); }

bool textField(std::string_view value) {
    return !value.empty() && value.size() <= 4096 &&
        std::ranges::any_of(value, [](unsigned char c) { return c > ' '; });
}

bool identifier(std::string_view value) {
    return !value.empty() && value.size() <= 128 && std::ranges::all_of(value, [](unsigned char c) {
        return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
            c == '-' || c == '_' || c == '.' || c == ':';
    });
}

bool exactFields(const Json& value, std::initializer_list<std::string_view> fields) {
    return value.is_object() && value.size() == fields.size() &&
        std::ranges::all_of(fields, [&](auto field) { return value.contains(field); });
}

bool countProvenance(core::Provenance value) {
    return value == core::Provenance::ExperimentalData || value == core::Provenance::PublishedParameter ||
        value == core::Provenance::UserInput || value == core::Provenance::SimulatedData;
}

std::expected<void, ReplicationError> validatePlan(const ReplicationPlan& plan) {
    if (!identifier(plan.protocolId) || !textField(plan.hypothesis) || !textField(plan.predictionSource)) {
        return failure("Supply a protocol identifier, a fixed hypothesis and a sourced prediction.");
    }
    if (plan.channels.empty() || plan.channels.size() > ReplicationTest::MaximumChannels ||
        !std::isfinite(plan.familyAlpha) || plan.familyAlpha <= 0 || plan.familyAlpha >= 1 ||
        plan.familyAlpha / (2.0 * static_cast<double>(plan.channels.size())) == 0) {
        return failure("Use 1 to 8 planned channels and a representable family alpha strictly between 0 and 1.");
    }
    std::set<std::string> development;
    if (plan.developmentSampleIds.size() > 128) return failure("At most 128 development sample identifiers are supported.");
    for (const auto& id : plan.developmentSampleIds) {
        if (!identifier(id) || !development.insert(id).second) {
            return failure("Development sample identifiers must be valid and unique.");
        }
    }
    std::set<std::string> ids, samples;
    for (const auto& channel : plan.channels) {
        if (!identifier(channel.id) || !identifier(channel.sampleId) || !identifier(channel.selectionId) ||
            !ids.insert(channel.id).second || !samples.insert(channel.sampleId).second ||
            development.contains(channel.sampleId)) {
            return failure("Channel/sample identifiers must be unique; a replication sample cannot be a development sample.");
        }
        if (!textField(channel.selection) || !textField(channel.exposureUnit) || !textField(channel.modelBasis) ||
            !std::isfinite(channel.exposure) || channel.exposure <= 0) {
            return failure(channel.id + ": supply the selection, a positive fixed exposure with units, and the model/response basis.");
        }
        const double predictedTransfer = channel.lowerTransfer * (1.0 + channel.minimumSignalFraction);
        if (!std::isfinite(channel.lowerTransfer) || channel.lowerTransfer <= 0 ||
            !std::isfinite(channel.upperTransfer) || channel.upperTransfer < channel.lowerTransfer ||
            !std::isfinite(channel.minimumSignalFraction) || channel.minimumSignalFraction <= 0 ||
            !std::isfinite(predictedTransfer) || predictedTransfer <= 0 ||
            !std::isfinite(1.0 / predictedTransfer) || 1.0 / predictedTransfer <= 0) {
            return failure(channel.id + ": supply positive finite transfer bounds and a positive minimum signal/background prediction.");
        }
    }
    return {};
}

std::expected<void, ReplicationError> validateData(const ReplicationData& data) {
    if (!identifier(data.protocolId) || !textField(data.independenceBasis) ||
        !data.disjointFromDevelopment || !data.independentOnOff || !data.fixedExposure) {
        return failure("Explicitly declare disjoint development/replication samples, independent on/off counts and fixed exposure, with a basis.");
    }
    if (data.channels.empty() || data.channels.size() > ReplicationTest::MaximumChannels) {
        return failure("Supply all 1 to 8 planned channels, including null outcomes.");
    }
    std::set<std::string> ids, samples;
    for (const auto& c : data.channels) {
        if (!identifier(c.id) || !identifier(c.sampleId) || !identifier(c.selectionId) ||
            !ids.insert(c.id).second || !samples.insert(c.sampleId).second ||
            !textField(c.source) || !textField(c.version) || !textField(c.exposureUnit) ||
            !std::isfinite(c.exposure) || c.exposure <= 0 || !countProvenance(c.provenance)) {
            return failure("Every observed channel needs unique identifiers, source, version, count provenance and a positive exposure with units.");
        }
        if (c.on > MaximumOnOffObservedTotal || c.off > MaximumOnOffObservedTotal - c.on) {
            return failure(c.id + ": " + describe(StatisticsError::OnOffCountLimit));
        }
    }
    return {};
}

std::expected<Json, ReplicationError> parse(std::string_view text) {
    if (text.size() > ReplicationTest::MaximumFileBytes) return failure("Replication input exceeds 256 KiB.");
    try {
        bool duplicate = false;
        std::vector<std::set<std::string>> keys;
        auto root = Json::parse(text, [&](int, Json::parse_event_t event, Json& value) {
            if (event == Json::parse_event_t::object_start) keys.emplace_back();
            if (event == Json::parse_event_t::key && !keys.back().insert(value.get<std::string>()).second) duplicate = true;
            if (event == Json::parse_event_t::object_end) keys.pop_back();
            return true;
        });
        if (duplicate) return failure("Duplicate JSON fields are ambiguous and cannot be frozen.");
        return root;
    } catch (const Json::exception& error) {
        return failure(std::string{"Invalid replication JSON: "} + error.what());
    }
}

std::expected<std::string, ReplicationError> readFile(const std::filesystem::path& path) {
    std::ifstream file{path, std::ios::binary};
    if (!file) return failure("Unable to open the replication JSON file.");
    std::string text(ReplicationTest::MaximumFileBytes + 1, '\0');
    file.read(text.data(), static_cast<std::streamsize>(text.size()));
    if (file.bad()) return failure("Unable to read the replication JSON file.");
    text.resize(static_cast<std::size_t>(file.gcount()));
    return text;
}

Json dataJson(const ReplicationData& data) {
    Json channels = Json::array();
    for (const auto& c : data.channels) {
        channels.push_back({{"id", c.id}, {"sampleId", c.sampleId}, {"selectionId", c.selectionId},
            {"exposure", c.exposure}, {"exposureUnit", c.exposureUnit}, {"source", c.source}, {"version", c.version},
            {"provenance", core::label(c.provenance)}, {"countsKind", "unweighted-integer"}, {"on", c.on}, {"off", c.off}});
    }
    return {{"formatVersion", "1.0"}, {"protocolId", data.protocolId},
        {"independence", {{"disjointFromDevelopment", data.disjointFromDevelopment}, {"independentOnOff", data.independentOnOff},
            {"fixedExposure", data.fixedExposure}, {"basis", data.independenceBasis}}}, {"channels", std::move(channels)}};
}

} // namespace

std::expected<ReplicationPlan, ReplicationError> ReplicationTest::parsePlan(std::string_view text) {
    const auto parsed = parse(text);
    if (!parsed) return std::unexpected(parsed.error());
    try {
        const auto& root = *parsed;
        if (!exactFields(root, {"formatVersion", "protocolId", "hypothesis", "predictionSource",
                "developmentSampleIds", "familyAlpha", "channels"}) || root.at("formatVersion") != "1.0") {
            return failure("Use protocol formatVersion 1.0 with exactly the documented fields; observations are forbidden in a plan.");
        }
        ReplicationPlan plan{root.at("protocolId").get<std::string>(), root.at("hypothesis").get<std::string>(),
            root.at("predictionSource").get<std::string>(), root.at("developmentSampleIds").get<std::vector<std::string>>(),
            root.at("familyAlpha").get<double>(), {}};
        const auto& channels = root.at("channels");
        if (!channels.is_array() || channels.empty() || channels.size() > MaximumChannels) {
            return failure("Use 1 to 8 planned channels.");
        }
        for (const auto& c : channels) {
            if (!exactFields(c, {"id", "sampleId", "selectionId", "selection", "exposure", "exposureUnit",
                    "modelBasis", "lowerTransfer", "upperTransfer", "minimumSignalFraction"})) {
                return failure("Every planned channel must provide exactly the documented selection, exposure and prediction fields.");
            }
            plan.channels.push_back({c.at("id").get<std::string>(), c.at("sampleId").get<std::string>(),
                c.at("selectionId").get<std::string>(), c.at("selection").get<std::string>(),
                c.at("exposure").get<double>(), c.at("exposureUnit").get<std::string>(), c.at("modelBasis").get<std::string>(),
                c.at("lowerTransfer").get<double>(), c.at("upperTransfer").get<double>(), c.at("minimumSignalFraction").get<double>()});
        }
        if (const auto valid = validatePlan(plan); !valid) return std::unexpected(valid.error());
        return plan;
    } catch (const Json::exception& error) {
        return failure(std::string{"Invalid protocol fields: "} + error.what());
    }
}

std::expected<ReplicationData, ReplicationError> ReplicationTest::parseData(std::string_view text) {
    const auto parsed = parse(text);
    if (!parsed) return std::unexpected(parsed.error());
    try {
        const auto& root = *parsed;
        if (!exactFields(root, {"formatVersion", "protocolId", "independence", "channels"}) ||
            root.at("formatVersion") != "1.0") return failure("Use observed-count formatVersion 1.0 with only documented fields.");
        const auto& independence = root.at("independence");
        if (!exactFields(independence, {"disjointFromDevelopment", "independentOnOff", "fixedExposure", "basis"})) {
            return failure("Supply all independence and fixed-exposure declarations.");
        }
        ReplicationData data{root.at("protocolId").get<std::string>(), independence.at("basis").get<std::string>(),
            independence.at("disjointFromDevelopment").get<bool>(), independence.at("independentOnOff").get<bool>(),
            independence.at("fixedExposure").get<bool>(), {}};
        const auto& channels = root.at("channels");
        if (!channels.is_array() || channels.empty() || channels.size() > MaximumChannels) {
            return failure("Supply all 1 to 8 planned channels, including null outcomes.");
        }
        for (const auto& c : channels) {
            if (!exactFields(c, {"id", "sampleId", "selectionId", "exposure", "exposureUnit", "source", "version",
                    "provenance", "countsKind", "on", "off"}) || c.at("countsKind") != "unweighted-integer") {
                return failure("Only documented observed fields and unweighted-integer on/off counts are accepted.");
            }
            for (const auto name : {"on", "off"}) {
                const auto& count = c.at(name);
                if (!count.is_number_integer() || (!count.is_number_unsigned() && count.get<std::int64_t>() < 0)) {
                    return failure("Observed on/off counts must be nonnegative JSON integers, not fitted or weighted yields.");
                }
            }
            const auto label = c.at("provenance").get<std::string>();
            auto provenance = core::Provenance::Computed;
            for (const auto value : {core::Provenance::ExperimentalData, core::Provenance::PublishedParameter,
                    core::Provenance::UserInput, core::Provenance::SimulatedData}) {
                if (core::label(value) == label) provenance = value;
            }
            data.channels.push_back({c.at("id").get<std::string>(), c.at("sampleId").get<std::string>(),
                c.at("selectionId").get<std::string>(), c.at("exposure").get<double>(), c.at("exposureUnit").get<std::string>(),
                c.at("source").get<std::string>(), c.at("version").get<std::string>(), provenance,
                c.at("on").get<std::uint64_t>(), c.at("off").get<std::uint64_t>()});
        }
        if (const auto valid = validateData(data); !valid) return std::unexpected(valid.error());
        return data;
    } catch (const Json::exception& error) {
        return failure(std::string{"Invalid observed-count fields: "} + error.what());
    }
}

std::expected<ReplicationPlan, ReplicationError> ReplicationTest::loadPlan(const std::filesystem::path& path) {
    const auto text = readFile(path);
    if (!text) return std::unexpected(text.error());
    return parsePlan(*text);
}

std::expected<ReplicationData, ReplicationError> ReplicationTest::loadData(const std::filesystem::path& path) {
    const auto text = readFile(path);
    if (!text) return std::unexpected(text.error());
    return parseData(*text);
}

std::expected<ReplicationResult, ReplicationError> ReplicationTest::evaluate(
    const ReplicationPlan& plan, const ReplicationData& data) {
    if (const auto valid = validatePlan(plan); !valid) return std::unexpected(valid.error());
    if (const auto valid = validateData(data); !valid) return std::unexpected(valid.error());
    if (data.protocolId != plan.protocolId || data.channels.size() != plan.channels.size()) {
        return failure("The observations must match the frozen protocol and include every planned channel.");
    }
    const double comparisons = 2.0 * static_cast<double>(plan.channels.size());
    ReplicationResult result{data, plan.familyAlpha / comparisons, {}};
    for (const auto& channel : plan.channels) {
        const auto observed = std::ranges::find(data.channels, channel.id, &ReplicationCount::id);
        if (observed == data.channels.end() || observed->sampleId != channel.sampleId ||
            observed->selectionId != channel.selectionId || observed->exposure != channel.exposure ||
            observed->exposureUnit != channel.exposureUnit) {
            return failure(channel.id + ": sample, selection and fixed exposure must exactly match the frozen protocol.");
        }
        const auto excess = onOffUpperTail(observed->on, observed->off, channel.upperTransfer);
        if (!excess) return failure(channel.id + ": " + describe(excess.error()));
        // Swapping the regions evaluates P(N_on <= observed) without subtracting a near-one tail.
        const auto deficit = onOffUpperTail(observed->off, observed->on,
            1.0 / (channel.lowerTransfer * (1.0 + channel.minimumSignalFraction)));
        if (!deficit) return failure(channel.id + ": " + describe(deficit.error()));
        result.channels.push_back({*excess, *deficit, std::min(1.0, comparisons * *excess),
            std::min(1.0, comparisons * *deficit), *excess <= result.perTestAlpha, *deficit <= result.perTestAlpha});
    }
    return result;
}

std::string ReplicationTest::planJson(const ReplicationPlan& plan) {
    Json channels = Json::array();
    for (const auto& c : plan.channels) {
        channels.push_back({{"id", c.id}, {"sampleId", c.sampleId}, {"selectionId", c.selectionId}, {"selection", c.selection},
            {"exposure", c.exposure}, {"exposureUnit", c.exposureUnit}, {"modelBasis", c.modelBasis},
            {"lowerTransfer", c.lowerTransfer}, {"upperTransfer", c.upperTransfer}, {"minimumSignalFraction", c.minimumSignalFraction}});
    }
    return Json{{"formatVersion", "1.0"}, {"protocolId", plan.protocolId}, {"hypothesis", plan.hypothesis},
        {"predictionSource", plan.predictionSource}, {"developmentSampleIds", plan.developmentSampleIds},
        {"familyAlpha", plan.familyAlpha}, {"channels", std::move(channels)}}.dump(2);
}

std::string ReplicationTest::report(const ReplicationPlan& plan, const ReplicationResult& result) {
    std::string text = std::format(
        "INDEPENDENT REPLICATION | conditional count tests, not particle identification\n"
        "Protocol: {} | hypothesis: {}\nPrediction source: {}\n"
        "Family alpha {:.10g}; {} prespecified channels x 2 directions; Bonferroni per-test alpha {:.10g}.\n"
        "H0: no signal, on/off background transfer in [lower, upper]. Excess tail uses the upper bound.\n"
        "Prediction: on-region signal/background >= the frozen minimum. Deficit tail uses the lower bound.\n"
        "Bounds are hard limits, NOT Gaussian standard deviations. No signal is permitted in the control.\n"
        "Conditional binomial tests at fixed exposure; no mass scan, refit, optional stopping or pooling of significances.\n"
        "All planned channels, including zero counts and negative outcomes, follow in plan order.\n\n",
        plan.protocolId, plan.hypothesis, plan.predictionSource, plan.familyAlpha, plan.channels.size(), result.perTestAlpha);
    for (std::size_t i = 0; i < plan.channels.size(); ++i) {
        const auto& c = plan.channels[i];
        const auto& r = result.channels[i];
        const auto& d = *std::ranges::find(result.data.channels, c.id, &ReplicationCount::id);
        text += std::format(
            "{} | {} | source: {} | version: {}\n"
            "Sample {} | selection {} | exposure {:.10g} {}\n"
            "Observed on/off {}/{} | transfer [{:.10g}, {:.10g}] | minimum signal/background {:.10g}\n"
            "Excess p {:.10g} | family-adjusted p {:.10g} | {}\n"
            "Prediction-deficit p {:.10g} | family-adjusted p {:.10g} | {}\n\n",
            c.id, core::label(d.provenance), d.source, d.version, c.sampleId, c.selectionId, c.exposure, c.exposureUnit,
            d.on, d.off, c.lowerTransfer, c.upperTransfer, c.minimumSignalFraction, r.excessP, r.adjustedExcessP,
            r.backgroundRejected ? "BACKGROUND-ONLY REJECTED under the frozen assumptions" : "Background-only NOT rejected",
            r.deficitP, r.adjustedDeficitP, r.minimumPredictionRejected
                ? "MINIMUM SIGNAL PREDICTION REJECTED under the frozen assumptions" : "Minimum prediction NOT rejected; this is NOT validation");
    }
    text += "LIMITATIONS: Independence, provenance, exposure and transfer bounds are user declarations, not authenticated facts. "
        "Bonferroni covers only this frozen family, not earlier exploratory searches or repeated protocols. "
        "Non-rejection can reflect low power. A rejected background model can indicate a modelling error; "
        "a rejected minimum prediction does not exclude every X17 model. Detector response, spin/parity and a fifth force are not measured here. "
        "SIMULATION and USER INPUT remain such; no label is promoted to evidence.\n\n"
        "FROZEN PLAN JSON\n" + planJson(plan) + "\n\nOBSERVATION SNAPSHOT JSON\n" + dataJson(result.data).dump(2) +
        "\n\nVERDICT: X17 and fifth-force confirmation NOT ESTABLISHED.\n";
    return text;
}

} // namespace x17::statistics

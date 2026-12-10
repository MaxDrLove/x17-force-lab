#include "data/EvidenceCatalogue.h"

#include <format>
#include <nlohmann/json.hpp>

namespace x17::data {
namespace {

const std::vector<EvidenceRecord> kRecords{
    {.id = "1504.01527v1", .experiment = "ATOMKI", .channel = "Be-8",
     .source = "https://arxiv.org/abs/1504.01527v1", .locator = "Abstract",
     .finding = "Reported pair-angle anomaly; conditional boson mass.",
     .limitations = "Shared collaboration/systematics; not an independent confirmation.",
     .massFamily = "Be-8", .baselineMass = true, .mass = PublishedMass{16.70, 0.35, 0.50}},
    {.id = "1910.10459v1", .experiment = "ATOMKI", .channel = "He-4",
     .source = "https://arxiv.org/abs/1910.10459v1", .locator = "Abstract",
     .finding = "Reported pair-angle anomaly; conditional boson mass.",
     .limitations = "Alternative to the later He-4 analysis, never combined with it as independent data.",
     .massFamily = "He-4", .baselineMass = true, .mass = PublishedMass{16.84, 0.16, 0.20}},
    {.id = "2209.10795v2", .experiment = "ATOMKI", .channel = "C-12",
     .source = "https://arxiv.org/abs/2209.10795v2", .locator = "Abstract, revised v2",
     .finding = "Reported E1-associated anomaly; conditional mass and branching ratio.",
     .limitations = "v1 is not an extra observation. Full inter-experiment covariance is not supplied.",
     .massFamily = "C-12", .baselineMass = true, .mass = PublishedMass{17.03, 0.11, 0.20},
     .values = {{"Bx", 3.6e-6, "dimensionless", 0.3e-6, "Reported branching ratio, not a discovery probability"}}},
    {.id = "2104.10075v1", .experiment = "ATOMKI", .channel = "He-4",
     .source = "https://arxiv.org/abs/2104.10075v1", .locator = "Abstract",
     .finding = "Later He-4 direct-capture analysis at 510, 610 and 900 keV.",
     .limitations = "Used instead of, never alongside, the earlier He-4 estimate in family scenarios.",
     .massFamily = "He-4", .mass = PublishedMass{16.94, 0.12, 0.21},
     .values = {{"Bx", 5.1e-6, "dimensionless", 1.3e-6, "Reported branching ratio"}}},
    {.id = "2205.07744v1-450", .experiment = "ATOMKI", .channel = "Be-8; proton 450 keV",
     .source = "https://arxiv.org/html/2205.07744v1#S3.T1", .locator = "Table I and systematic uncertainty paragraph",
     .finding = "Published fit row retained, including the poorly determined signal yield.",
     .limitations = "Same apparatus and shared systematics across beam energies; fitted yields are not Poisson event counts.",
     .massFamily = "Be-8", .mass = PublishedMass{16.6, 0.3, 0.2},
     .values = {{"beam_energy", 450, "keV", {}, "Proton beam"},
                {"I_X17", 43, "paper yield units", 49, "Fitted integrated yield"},
                {"I_E1", 30, "paper yield units", 25, "Fitted integrated yield"},
                {"I_M1", 79, "paper yield units", 2, "Fitted integrated yield"},
                {"B_X17", 1.4, "dimensionless", 1.6, "I_X17 / I_E1, not branching relative to gamma"}}},
    {.id = "2205.07744v1-650", .experiment = "ATOMKI", .channel = "Be-8; proton 650 keV",
     .source = "https://arxiv.org/html/2205.07744v1#S3.T1", .locator = "Table I and systematic uncertainty paragraph",
     .finding = "Published off-resonance mass and fitted yields.",
     .limitations = "Same apparatus and shared systematics; one Be-8 row per family scenario.",
     .massFamily = "Be-8", .mass = PublishedMass{16.94, 0.14, 0.2},
     .values = {{"beam_energy", 650, "keV", {}, "Proton beam"},
                {"I_X17", 24, "paper yield units", 16, "Fitted integrated yield"},
                {"I_E1", 46, "paper yield units", 5, "Fitted integrated yield"},
                {"I_M1", 32, "paper yield units", 4, "Fitted integrated yield"},
                {"B_X17", 0.5, "dimensionless", 0.3, "I_X17 / I_E1"}}},
    {.id = "2205.07744v1-800", .experiment = "ATOMKI", .channel = "Be-8; proton 800 keV",
     .source = "https://arxiv.org/html/2205.07744v1#S3.T1", .locator = "Table I and systematic uncertainty paragraph",
     .finding = "Published off-resonance mass and fitted yields.",
     .limitations = "Same apparatus and shared systematics; not a new independent experiment.",
     .massFamily = "Be-8", .mass = PublishedMass{16.81, 0.09, 0.2},
     .values = {{"beam_energy", 800, "keV", {}, "Proton beam"},
                {"I_X17", 33, "paper yield units", 10, "Fitted integrated yield"},
                {"I_E1", 62, "paper yield units", 4, "Fitted integrated yield"},
                {"I_M1", 5.9, "paper yield units", 0.4, "Fitted integrated yield"},
                {"B_X17", 0.53, "dimensionless", 0.14, "I_X17 / I_E1"}}},
    {.id = "2205.07744v1-1100", .experiment = "ATOMKI", .channel = "Be-8; proton 1100 keV",
     .source = "https://arxiv.org/html/2205.07744v1#S3.T1", .locator = "Table I and systematic uncertainty paragraph",
     .finding = "Published mass and fitted yields at the highest beam energy.",
     .limitations = "Same apparatus and shared systematics; fitted yields must not be used as raw counts.",
     .massFamily = "Be-8", .mass = PublishedMass{17.11, 0.12, 0.2},
     .values = {{"beam_energy", 1100, "keV", {}, "Proton beam"},
                {"I_X17", 28, "paper yield units", 8, "Fitted integrated yield"},
                {"I_E1", 66, "paper yield units", 2, "Fitted integrated yield"},
                {"I_M1", 15, "paper yield units", 1, "Fitted integrated yield"},
                {"B_X17", 0.41, "dimensionless", 0.13, "I_X17 / I_E1"}}},
    {.id = "2401.11676v2", .experiment = "HUS/VINATOM with ATOMKI coauthors", .channel = "Be-8; proton 1225 keV",
     .source = "https://arxiv.org/html/2401.11676v2#S3", .locator = "Sections 3 and 4, not the differing abstract wording",
     .finding = "Anomaly reported at 1225 keV; no anomaly at 441 or 800 keV in this setup.",
     .limitations = "Reported beam-spot systematic only; additional external-pair systematic still under evaluation. Shared authors; independence not asserted.",
     .massFamily = "Be-8", .mass = PublishedMass{16.66, 0.47, 0.35},
     .values = {{"beam_energy", 1225, "keV", {}, "Proton beam"},
                {"branching_relative_gamma", 1.1e-5, "dimensionless", {}, "Uncertainty not supplied here"}}},
    {.id = "2308.06473v1", .experiment = "ATOMKI", .channel = "Be-8 giant dipole resonance",
     .source = "https://arxiv.org/abs/2308.06473v1", .locator = "Abstract",
     .finding = "Reported mass 16.95 +/- 0.48 statistical MeV/c^2.",
     .limitations = "No systematic mass uncertainty in the extracted summary: NOT fitted; missing is not zero.",
     .massFamily = "Be-8", .mass = PublishedMass{16.95, 0.48, std::nullopt},
     .values = {{"beam_energy", 4.0, "MeV", {}, "Proton beam"}}},
    {.id = "1912.11389v2", .experiment = "NA64", .channel = "Visible X(16.7) -> e+e-",
     .source = "https://arxiv.org/abs/1912.11389v2", .locator = "Abstract",
     .finding = "Null result; published excluded electron-coupling interval.",
     .limitations = "Applies only to this visible-decay benchmark, not every spin, branching ratio or fitted mass.",
     .couplingExclusion = CouplingExclusion{1.2e-4, 6.8e-4, 16.7,
         "NA64 paper's visible X(16.7) model; epsilon_e = electron coupling / electric charge"},
     .values = {{"electrons_on_target", 8.4e10, "electrons", {}, "Combined 2017 and 2018 exposure"}}},
    {.id = "2411.07994v1-17.6", .experiment = "MEG II", .channel = "Be-8 17.6 MeV transition",
     .source = "https://arxiv.org/abs/2411.07994v1", .locator = "Abstract",
     .finding = "No significant signal; branching-ratio upper limit.",
     .limitations = "Transition-specific ratio relative to gamma; no nuclear-rate mapping to epsilon_e is implemented.",
     .values = {{"R_upper", 1.8e-6, "dimensionless", {}, "Upper limit relative to gamma"},
                {"confidence_level", 0.90, "probability", {}, "Published confidence level"}}},
    {.id = "2411.07994v1-18.1", .experiment = "MEG II", .channel = "Be-8 18.1 MeV transition",
     .source = "https://arxiv.org/abs/2411.07994v1", .locator = "Abstract",
     .finding = "No significant signal; branching-ratio upper limit.",
     .limitations = "Not a mass measurement or a universal exclusion of X17.",
     .values = {{"R_upper", 1.2e-5, "dimensionless", {}, "Upper limit relative to gamma"},
                {"confidence_level", 0.90, "probability", {}, "Published confidence level"}}},
    {.id = "2505.24797v2", .experiment = "PADME", .channel = "e+e- annihilation energy scan",
     .source = "https://arxiv.org/html/2505.24797v2#S7", .locator = "Section 7, full 16.6-17.2 MeV search interval",
     .finding = "Weak excess near 16.90 MeV; mostly background-consistent scan and exclusion limits.",
     .limitations = "Peak location is NOT a Gaussian mass measurement. Published global p is not recomputed or combined. 42-point raw likelihood is not bundled.",
     .values = {{"excess_location", 16.90, "MeV", {}, "Location, not a mass estimate with errors"},
                {"global_p", 0.039, "probability", {}, "Published value; asymmetric error -0.011/+0.015"},
                {"global_p_error_minus", 0.011, "probability", {}, "Lower uncertainty magnitude"},
                {"global_p_error_plus", 0.015, "probability", {}, "Upper uncertainty magnitude"},
                {"global_significance", 1.77, "standard deviations", 0.15, "Full search interval, not 5 sigma"},
                {"scan_points", 42, "energy points", {}, "Published scan size"}}},
    {.id = "2611.03904v1", .experiment = "FASER", .channel = "Long-lived protophobic vector",
     .source = "https://arxiv.org/abs/2611.03904v1", .locator = "Abstract",
     .finding = "No excess; conditional low-coupling window excluded; high-coupling window remains.",
     .limitations = "The attached photonic counting reference is one underlying sample, not independent evidence to combine with this reinterpretation.",
     .couplingExclusion = CouplingExclusion{6e-5, 1.2e-4, 17.0,
         "FASER paper's excluded low-coupling window at 17 MeV, not its full exclusion contour"},
     .countingReference = PublishedCountingReference{"https://arxiv.org/html/2410.10363v1", 57.7,
         {{"Preshower", 15, 18.7, 5.4}, {"Calorimeter", 74, 62.9, 19.7},
          {"Magnet", 34, 43.6, 18.3}, {"Other", 17, 21.9, 7.0}},
         {"Signal", 1, 0.44, 0.39}}},
    {.id = "2612.11335v1", .experiment = "ATOMKI", .channel = "He-4 lifetime study",
     .source = "https://arxiv.org/abs/2612.11335v1", .locator = "Abstract, preprint",
     .finding = "Reported lifetime inferred assuming the anomalous pairs come from X17.",
     .limitations = "Conditional interpretation; not an independent mass estimate or confirmation. No lifetime likelihood implemented.",
     .values = {{"lifetime", 4.9, "ps", 1.2, "Reported uncertainty; stat/syst split unspecified"}}},
    {.id = "2102.01127v2", .experiment = "Aleksejevs et al.", .channel = "Standard Model alternative",
     .source = "https://arxiv.org/abs/2102.01127v2", .locator = "Abstract",
     .finding = "Proposed explanation using higher-order electromagnetic corrections and detector acceptance.",
     .limitations = "Theoretical interpretation, not another experimental sample; implementation not reproduced here.",
     .provenance = core::Provenance::TheoreticalInterpretation}
};

} // namespace

std::span<const EvidenceRecord> evidenceCatalogue() { return kRecords; }

std::string evidenceCatalogueScope() {
    return std::format("Bundled evidence catalogue v{}: curated version-pinned public numerical summaries, Be-8 fitted yields "
           "and FASER photonic region counts, available offline. NOT an exhaustive inventory of all worldwide X17 data. "
           "No raw detector events, digitized plot points, full cross-experiment covariance or reusable experimental "
           "likelihoods are bundled. Missing uncertainties stay null. Article text/figures are not redistributed. "
           "All records enter the research audit; only compatible observables enter numerical fits. "
           "Theory, null results and weak excesses are retained. Software PASS is not experimental confirmation.", EvidenceCatalogueVersion);
}

std::string evidenceRecordText(const EvidenceRecord& record) {
    std::string text = std::format("\n{} | {} | {} | {}\n{} | {}\n{}\n",
        record.id, record.experiment, record.channel, core::label(record.provenance),
        record.source, record.locator, record.finding);
    if (record.mass) {
        text += std::format("Mass {:.6g} +/- {:.6g} (stat) +/- {} (syst) MeV/c^2.\n",
            record.mass->value, record.mass->statistical,
            record.mass->systematic ? std::format("{:.6g}", *record.mass->systematic) : "NOT PROVIDED");
    }
    if (record.couplingExclusion) {
        const auto& bound = *record.couplingExclusion;
        text += std::format("Excluded interval {:.6g} < epsilon_e < {:.6g}; benchmark mass {:.6g} MeV/c^2. {}\n",
            bound.lower, bound.upper, bound.benchmarkMassMeV, bound.assumptions);
    }
    for (const auto& value : record.values) {
        text += std::format("{} = {:.8g} {}{}; {}\n", value.name, value.value,
            value.uncertainty ? std::format("+/- {:.8g} ", *value.uncertainty) : "",
            value.unit, value.meaning);
    }
    if (record.countingReference) {
        const auto& ref = *record.countingReference;
        text += std::format("Underlying photonic selection, {:.3g} fb^-1. Tables 4 and 6: {}\n",
            ref.luminosityInverseFb, ref.source);
        const auto append = [&](const PublishedRegionCount& row) {
            text += std::format("{} | observed {}; predicted background {:.6g} +/- {:.6g} events\n",
                row.region, row.observed, row.expectedBackground, row.backgroundUncertainty);
        };
        for (const auto& row : ref.controls) append(row);
        append(ref.signal);
    }
    text += "Limitations: " + record.limitations + "\n";
    return text;
}

std::string evidenceCatalogueText() {
    std::string text = evidenceCatalogueScope() + "\n";
    for (const auto& record : kRecords) text += evidenceRecordText(record);
    return text;
}

std::string evidenceCatalogueJson() {
    using Json = nlohmann::json;
    Json records = Json::array();
    for (const auto& record : kRecords) {
        Json entry{{"id", record.id}, {"experiment", record.experiment}, {"channel", record.channel},
            {"source", record.source}, {"locator", record.locator}, {"finding", record.finding},
            {"limitations", record.limitations}, {"provenance", core::label(record.provenance)},
            {"massFamily", record.massFamily}, {"baselineMass", record.baselineMass},
            {"mass", nullptr}, {"couplingExclusion", nullptr}, {"values", Json::array()},
            {"rawEventsBundled", false}};
        if (record.mass) {
            entry["mass"] = {{"value", record.mass->value}, {"statistical", record.mass->statistical},
                {"systematic", record.mass->systematic ? Json(*record.mass->systematic) : Json(nullptr)},
                {"unit", "MeV/c^2"}};
        }
        if (record.couplingExclusion) {
            const auto& bound = *record.couplingExclusion;
            entry["couplingExclusion"] = {{"lower", bound.lower}, {"upper", bound.upper},
                {"boundaries", "open"}, {"benchmarkMassMeV", bound.benchmarkMassMeV},
                {"assumptions", bound.assumptions}, {"coupling", "epsilon_e = g_e / electric charge"}};
        }
        for (const auto& value : record.values) {
            entry["values"].push_back({{"name", value.name}, {"value", value.value}, {"unit", value.unit},
                {"uncertainty", value.uncertainty ? Json(*value.uncertainty) : Json(nullptr)}, {"meaning", value.meaning}});
        }
        if (record.countingReference) {
            const auto& ref = *record.countingReference;
            const auto row = [](const PublishedRegionCount& r) -> Json {
                return {{"region", r.region}, {"observed", r.observed}, {"expectedBackground", r.expectedBackground},
                    {"backgroundUncertainty", r.backgroundUncertainty}};
            };
            Json controls = Json::array();
            for (const auto& r : ref.controls) controls.push_back(row(r));
            entry["countingReference"] = {{"source", ref.source}, {"controlTable", 4}, {"signalTable", 6},
                {"luminosityInverseFb", ref.luminosityInverseFb}, {"controls", std::move(controls)}, {"signal", row(ref.signal)}};
        }
        records.push_back(std::move(entry));
    }
    return Json{{"formatVersion", "1.0"}, {"catalogueVersion", EvidenceCatalogueVersion}, {"scope", evidenceCatalogueScope()},
        {"exhaustive", false}, {"records", std::move(records)}}.dump(2);
}

} // namespace x17::data

#include "statistics/GlobalFit.h"
#include "utils/FloatCompare.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <format>
#include <fstream>
#include <limits>
#include <numeric>
#include <set>

namespace x17::statistics {
namespace {

using Json = nlohmann::json;

auto failure(std::string message) { return std::unexpected(GlobalFitError{std::move(message)}); }

bool validText(std::string_view text) {
    return text.size() <= 4096 && std::ranges::any_of(text, [](unsigned char ch) { return !std::isspace(ch); });
}

bool knownKeys(const Json& value, std::initializer_list<std::string_view> allowed) {
    return value.is_object() && std::ranges::all_of(value.items(), [&](const auto& item) {
        return std::ranges::find(allowed, item.key()) != allowed.end();
    });
}

constexpr utils::Tolerance kTemplateMassTolerance{
    32 * std::numeric_limits<double>::epsilon(), 32 * std::numeric_limits<double>::epsilon()};

double sum(const std::vector<double>& values) { return std::accumulate(values.begin(), values.end(), 0.0); }

bool modelProvenance(core::Provenance value) {
    return value == core::Provenance::ExperimentalData || value == core::Provenance::PublishedParameter ||
        value == core::Provenance::UserInput || value == core::Provenance::SimulatedData ||
        value == core::Provenance::TheoreticalInterpretation;
}

std::expected<ModelInputSource, GlobalFitError> readSource(const Json& value) {
    const auto label = value.at("provenance").get<std::string>();
    for (const auto provenance : {core::Provenance::ExperimentalData, core::Provenance::PublishedParameter,
            core::Provenance::UserInput, core::Provenance::SimulatedData, core::Provenance::TheoreticalInterpretation}) {
        if (core::label(provenance) == label) {
            return ModelInputSource{value.at("source").get<std::string>(), value.at("version").get<std::string>(), provenance};
        }
    }
    return failure("Unsupported response/template provenance; supply an explicit data, published, user, simulation or theory label.");
}

std::expected<void, GlobalFitError> validateResponse(const BinnedExperiment& dataset) {
    const auto& response = *dataset.responseModel;
    for (const auto& source : {response.responseSource, response.backgroundSource, response.signalSource}) {
        if (!validText(source.source) || !validText(source.version) || !modelProvenance(source.provenance)) {
            return failure(dataset.id + ": response, background and signal each require a source, version and supported provenance.");
        }
    }
    if (!response.calibrationDisjointFromObserved || !validText(response.calibrationBasis) ||
        response.calibrationSampleIds.size() > 128) {
        return failure(dataset.id + ": declare disjoint calibration/observed samples with a basis and at most 128 calibration IDs.");
    }
    std::set<std::string> samples;
    for (const auto& sample : response.calibrationSampleIds) {
        if (!validText(sample) || !samples.insert(sample).second) return failure(dataset.id + ": calibration sample IDs must be nonblank and unique.");
    }
    const auto& edges = response.trueBinEdges;
    if (edges.size() < 2 || edges.size() > 1001 ||
        !std::ranges::all_of(edges, [](double e) { return std::isfinite(e) && e >= 0; }) ||
        std::adjacent_find(edges.begin(), edges.end(), std::greater_equal<double>{}) != edges.end()) {
        return failure(dataset.id + ": supply 1 to 1000 true bins with finite nonnegative increasing edges.");
    }
    const auto truthBins = edges.size() - 1;
    if (dataset.model.binEdges.size() < 2 || dataset.model.binEdges.size() > 1001 ||
        response.probabilities.size() + 1 != dataset.model.binEdges.size() ||
        response.probabilities.size() * truthBins > GlobalFitEngine::MaximumResponseCells) {
        return failure(dataset.id + ": response rows must match reconstructed bins, with at most 200000 matrix cells.");
    }
    std::vector<double> acceptance(truthBins, 0);
    for (const auto& row : response.probabilities) {
        if (row.size() != truthBins || !std::ranges::all_of(row, [](double p) { return std::isfinite(p) && p >= 0 && p <= 1; })) {
            return failure(dataset.id + ": each response row must contain one probability in [0,1] per true bin.");
        }
        for (std::size_t j = 0; j < truthBins; ++j) acceptance[j] += row[j];
    }
    if (std::ranges::any_of(acceptance, [](double a) { return a > 1.0 + 1e-12; })) {
        return failure(dataset.id + ": response column sums must not exceed one; missing probability is loss, not renormalized.");
    }
    const auto validCounts = [truthBins](const auto& counts) {
        return counts.size() == truthBins && std::ranges::all_of(counts, [](double n) { return std::isfinite(n) && n >= 0; }) &&
            sum(counts) > 0 && sum(counts) <= 1e12;
    };
    if (!validCounts(response.trueBackground) || response.signals.size() < 2 || response.signals.size() > 101) {
        return failure(dataset.id + ": supply a nonnegative true background and 2 to 101 signal templates, each with total yield in (0,1e12].");
    }
    double previous = 0;
    for (const auto& signal : response.signals) {
        if (!std::isfinite(signal.mass) || signal.mass <= 0 || signal.mass < edges.front() || signal.mass > edges.back() ||
            signal.mass <= previous || utils::approxEqual(signal.mass, previous, kTemplateMassTolerance) || !validCounts(signal.expectedCounts)) {
            return failure(dataset.id + ": signal masses must be distinct, increasing and inside the true-bin range; all true yields must be explicit.");
        }
        previous = signal.mass;
    }
    return {};
}

// Called only after response dimensions, probabilities and source records have been validated.
std::expected<PeakSearchModel, GlobalFitError> modelAt(const BinnedExperiment& dataset, double mass) {
    if (!dataset.responseModel) {
        auto model = dataset.model;
        model.peakMass = mass;
        return model;
    }
    const auto& response = *dataset.responseModel;
    const auto selected = std::ranges::find_if(response.signals, [mass](const auto& signal) {
        return utils::approxEqual(signal.mass, mass, kTemplateMassTolerance);
    });
    if (selected == response.signals.end()) {
        return failure(std::format("{}: no signal template at requested mass {:.17g}; interpolation and extrapolation are not supported.",
            dataset.id, mass));
    }
    BinnedCountTemplate counts{.mass = selected->mass};
    for (const auto& row : response.probabilities) {
        counts.signal.push_back(std::inner_product(row.begin(), row.end(), selected->expectedCounts.begin(), 0.0));
        counts.background.push_back(std::inner_product(row.begin(), row.end(), response.trueBackground.begin(), 0.0));
    }
    counts.signalAcceptance = std::min(1.0, sum(counts.signal) / sum(selected->expectedCounts));
    PeakSearchModel model{.binEdges = dataset.model.binEdges, .peakMass = selected->mass,
        .relativeUncertainty = dataset.model.relativeUncertainty, .countTemplate = std::move(counts)};
    if (const auto valid = validate(model); !valid) return failure(dataset.id + ": " + describe(valid.error()));
    return model;
}

std::expected<void, GlobalFitError> validateData(const GlobalFitData& data) {
    if (!data.disjointSamples || !data.independentSystematics || !validText(data.independenceBasis)) {
        return failure("Disjoint samples and independent systematics must be explicitly declared with a basis; correlated data are unsupported.");
    }
    if (data.datasets.size() < 2 || data.datasets.size() > GlobalFitEngine::MaximumDatasets) {
        return failure("Provide 2 to 8 independently selected binned datasets.");
    }
    std::set<std::string> ids;
    std::set<std::string> samples;
    std::set<std::string> calibrationSamples;
    std::size_t totalBins = 0;
    std::size_t responseCells = 0;
    for (const auto& dataset : data.datasets) {
        if (!validText(dataset.id) || !validText(dataset.sampleId) || !validText(dataset.source) ||
            !validText(dataset.version) || !validText(dataset.modelBasis)) {
            return failure("Every dataset needs a nonblank id, sampleId, source, version and modelBasis (at most 4096 bytes each).");
        }
        if (!ids.insert(dataset.id).second || !samples.insert(dataset.sampleId).second) {
            return failure("Duplicate dataset id or sampleId: overlapping samples must not be counted twice.");
        }
        if (dataset.provenance != core::Provenance::ExperimentalData &&
            dataset.provenance != core::Provenance::PublishedParameter &&
            dataset.provenance != core::Provenance::UserInput &&
            dataset.provenance != core::Provenance::SimulatedData) {
            return failure("Counts require EXPERIMENTAL DATA, PUBLISHED PARAMETER, USER INPUT or SIMULATION provenance.");
        }
        if (dataset.metadata.size() > 32 || !std::ranges::all_of(dataset.metadata, [](const auto& entry) {
            return validText(entry.first) && validText(entry.second);
        })) return failure("Metadata must contain at most 32 nonblank string pairs, each at most 4096 bytes.");
        if (dataset.responseModel) {
            if (const auto valid = validateResponse(dataset); !valid) return std::unexpected(valid.error());
            const auto& response = *dataset.responseModel;
            responseCells += response.probabilities.size() * (response.trueBinEdges.size() - 1);
            if (responseCells > GlobalFitEngine::MaximumResponseCells) return failure("The combined response matrices exceed 200000 cells.");
            for (const auto& id : response.calibrationSampleIds) {
                if (!calibrationSamples.insert(id).second ||
                    std::ranges::any_of(data.datasets, [&](const auto& d) { return d.sampleId == id; })) {
                    return failure("Calibration sample overlap with observed data or another channel is unsupported; shared constraints require a covariance model.");
                }
            }
            for (const auto& signal : response.signals) {
                if (const auto model = modelAt(dataset, signal.mass); !model) return std::unexpected(model.error());
            }
        } else {
            if (dataset.model.countTemplate) return failure("Joint fixed templates require their sourced response-model inputs.");
            if (const auto valid = validate(dataset.model); !valid) return failure(dataset.id + ": " + describe(valid.error()));
        }
        if (dataset.counts.size() + 1 != dataset.model.binEdges.size() ||
            std::ranges::any_of(dataset.counts, [](auto n) { return n >= 9'007'199'254'740'992ULL; })) {
            return failure(dataset.id + ": counts must match the bins and be nonnegative integers below 2^53.");
        }
        totalBins += dataset.counts.size();
    }
    if (totalBins > GlobalFitEngine::MaximumBins) return failure("The combined input exceeds 2000 bins.");
    return {};
}

Json sourceJson(const ModelInputSource& source) {
    return {{"source", source.source}, {"version", source.version}, {"provenance", core::label(source.provenance)}};
}

Json responseJson(const ResponseFoldedModel& input, const NuisanceValues& uncertainty) {
    auto response = sourceJson(input.responseSource);
    response["uncertaintyTreatment"] = "fixed-matrix";
    response["trueBinEdges"] = input.trueBinEdges;
    response["probabilities"] = input.probabilities;
    auto background = sourceJson(input.backgroundSource);
    background["expectedCounts"] = input.trueBackground;
    auto signals = sourceJson(input.signalSource);
    signals["templates"] = Json::array();
    for (const auto& signal : input.signals) {
        signals["templates"].push_back({{"mass", signal.mass}, {"expectedCounts", signal.expectedCounts}});
    }
    return {{"type", "response-folded"}, {"relativeUncertainty", uncertainty}, {"response", std::move(response)},
        {"background", std::move(background)}, {"signals", std::move(signals)},
        {"calibration", {{"disjointFromObserved", input.calibrationDisjointFromObserved},
            {"sampleIds", input.calibrationSampleIds}, {"basis", input.calibrationBasis}}}};
}

Json inputJson(const GlobalFitData& data) {
    Json datasets = Json::array();
    bool responseIncluded = false;
    for (const auto& d : data.datasets) {
        responseIncluded = responseIncluded || d.responseModel.has_value();
        const Json model = d.responseModel ? responseJson(*d.responseModel, d.model.relativeUncertainty)
            : Json{{"peakResolution", d.model.peakResolution}, {"referenceOpeningAngleDegrees", d.model.referenceOpeningAngleDegrees},
                {"expectedSignal", d.model.expectedSignal}, {"expectedBackground", d.model.expectedBackground},
                {"backgroundSlope", d.model.backgroundSlope}, {"relativeUncertainty", d.model.relativeUncertainty}};
        datasets.push_back({{"id", d.id}, {"sampleId", d.sampleId}, {"source", d.source}, {"version", d.version},
            {"provenance", core::label(d.provenance)}, {"modelBasis", d.modelBasis}, {"metadata", d.metadata},
            {"massUnit", "MeV/c^2"}, {"countsKind", "unweighted-integer"}, {"binEdges", d.model.binEdges},
            {"counts", d.counts}, {"model", model}});
    }
    return {{"formatVersion", responseIncluded ? "1.1" : "1.0"}, {"independence", {{"disjointSamples", data.disjointSamples},
        {"independentSystematics", data.independentSystematics}, {"basis", data.independenceBasis}}},
        {"datasets", std::move(datasets)}};
}

} // namespace

std::expected<GlobalFitData, GlobalFitError> GlobalFitEngine::parseJson(std::string_view text) {
    if (text.size() > MaximumFileBytes) return failure("The joint-fit input exceeds 2 MiB.");
    try {
        const auto root = Json::parse(text);
        if (!knownKeys(root, {"formatVersion", "independence", "datasets"}) ||
            (root.at("formatVersion") != "1.0" && root.at("formatVersion") != "1.1")) {
            return failure("Use joint-fit formatVersion 1.0 or 1.1 and only documented fields.");
        }
        const auto& independence = root.at("independence");
        if (!knownKeys(independence, {"disjointSamples", "independentSystematics", "basis"})) {
            return failure("Unknown independence fields; covariance input is not supported.");
        }
        GlobalFitData data{independence.at("basis").get<std::string>(),
            independence.at("disjointSamples").get<bool>(), independence.at("independentSystematics").get<bool>(), {}};
        const auto& datasets = root.at("datasets");
        if (!datasets.is_array() || datasets.size() < 2 || datasets.size() > MaximumDatasets) {
            return failure("Provide 2 to 8 independently selected binned datasets.");
        }
        for (const auto& value : datasets) {
            if (!knownKeys(value, {"id", "sampleId", "source", "version", "provenance", "modelBasis",
                    "metadata", "massUnit", "countsKind", "binEdges", "counts", "model"}) ||
                value.at("massUnit") != "MeV/c^2" || value.at("countsKind") != "unweighted-integer") {
                return failure("Only documented spectrum fields, MeV/c^2 edges and unweighted-integer counts are supported.");
            }
            BinnedExperiment d;
            d.id = value.at("id").get<std::string>();
            d.sampleId = value.at("sampleId").get<std::string>();
            d.source = value.at("source").get<std::string>();
            d.version = value.at("version").get<std::string>();
            d.modelBasis = value.at("modelBasis").get<std::string>();
            d.metadata = value.at("metadata").get<std::map<std::string, std::string>>();
            const auto provenance = value.at("provenance").get<std::string>();
            bool recognised = false;
            for (const auto candidate : {core::Provenance::ExperimentalData, core::Provenance::PublishedParameter,
                                         core::Provenance::UserInput, core::Provenance::SimulatedData}) {
                if (provenance == core::label(candidate)) { d.provenance = candidate; recognised = true; break; }
            }
            if (!recognised) return failure(d.id + ": unsupported counts provenance.");
            d.model.binEdges = value.at("binEdges").get<std::vector<double>>();
            if (d.model.binEdges.size() < 2 || d.model.binEdges.size() > 1001) {
                return failure(d.id + ": provide 1 to 1000 bins.");
            }
            d.model.peakMass = std::midpoint(d.model.binEdges.front(), d.model.binEdges.back());
            const auto& counts = value.at("counts");
            if (!counts.is_array()) return failure(d.id + ": counts must be an array.");
            for (const auto& count : counts) {
                if (!count.is_number_integer() || (count.is_number_integer() && !count.is_number_unsigned() &&
                    count.get<std::int64_t>() < 0)) return failure(d.id + ": counts must be nonnegative JSON integers, not fitted or weighted yields.");
                d.counts.push_back(count.get<std::uint64_t>());
            }
            const auto& model = value.at("model");
            if (model.contains("type")) {
                if (root.at("formatVersion") != "1.1" || model.at("type") != "response-folded" ||
                    !knownKeys(model, {"type", "relativeUncertainty", "response", "background", "signals", "calibration"})) {
                    return failure(d.id + ": response-folded models require format 1.1 and only documented fields.");
                }
                const auto& response = model.at("response");
                const auto& background = model.at("background");
                const auto& signals = model.at("signals");
                const auto& calibration = model.at("calibration");
                if (!knownKeys(response, {"source", "version", "provenance", "uncertaintyTreatment", "trueBinEdges", "probabilities"}) ||
                    response.at("uncertaintyTreatment") != "fixed-matrix" ||
                    !knownKeys(background, {"source", "version", "provenance", "expectedCounts"}) ||
                    !knownKeys(signals, {"source", "version", "provenance", "templates"}) ||
                    !knownKeys(calibration, {"disjointFromObserved", "sampleIds", "basis"})) {
                    return failure(d.id + ": only sourced fixed response matrices and true-count templates are supported; covariance/shape variations are not implemented.");
                }
                const auto responseSource = readSource(response), backgroundSource = readSource(background), signalSource = readSource(signals);
                if (!responseSource) return std::unexpected(responseSource.error());
                if (!backgroundSource) return std::unexpected(backgroundSource.error());
                if (!signalSource) return std::unexpected(signalSource.error());
                ResponseFoldedModel folded{.responseSource = *responseSource, .backgroundSource = *backgroundSource, .signalSource = *signalSource,
                    .calibrationBasis = calibration.at("basis").get<std::string>(),
                    .calibrationSampleIds = calibration.at("sampleIds").get<std::vector<std::string>>(),
                    .calibrationDisjointFromObserved = calibration.at("disjointFromObserved").get<bool>(),
                    .trueBinEdges = response.at("trueBinEdges").get<std::vector<double>>(),
                    .probabilities = response.at("probabilities").get<std::vector<std::vector<double>>>(),
                    .trueBackground = background.at("expectedCounts").get<std::vector<double>>()};
                if (!signals.at("templates").is_array()) return failure(d.id + ": signal templates must be an array.");
                for (const auto& signal : signals.at("templates")) {
                    if (!knownKeys(signal, {"mass", "expectedCounts"})) return failure(d.id + ": unknown signal-template fields.");
                    folded.signals.push_back({signal.at("mass").get<double>(), signal.at("expectedCounts").get<std::vector<double>>()});
                }
                d.responseModel = std::move(folded);
            } else {
                if (!knownKeys(model, {"peakResolution", "referenceOpeningAngleDegrees", "expectedSignal",
                        "expectedBackground", "backgroundSlope", "relativeUncertainty"})) {
                    return failure(d.id + ": unsupported parametric model fields.");
                }
                d.model.peakResolution = model.at("peakResolution").get<double>();
                d.model.referenceOpeningAngleDegrees = model.at("referenceOpeningAngleDegrees").get<double>();
                d.model.expectedSignal = model.at("expectedSignal").get<double>();
                d.model.expectedBackground = model.at("expectedBackground").get<double>();
                d.model.backgroundSlope = model.at("backgroundSlope").get<double>();
            }
            const auto uncertainties = model.at("relativeUncertainty").get<std::vector<double>>();
            if (uncertainties.size() != kNuisanceCount) return failure(d.id + ": explicitly supply all five relative uncertainties; missing is not zero.");
            std::ranges::copy(uncertainties, d.model.relativeUncertainty.begin());
            data.datasets.push_back(std::move(d));
        }
        if (const auto valid = validateData(data); !valid) return std::unexpected(valid.error());
        return data;
    } catch (const Json::exception& error) {
        return failure(std::string{"Invalid joint-fit JSON: "} + error.what());
    }
}

std::expected<GlobalFitData, GlobalFitError> GlobalFitEngine::load(const std::filesystem::path& path) {
    std::ifstream file{path, std::ios::binary};
    if (!file) return failure("Unable to open the joint-fit JSON file.");
    std::string text(MaximumFileBytes + 1, '\0');
    file.read(text.data(), static_cast<std::streamsize>(text.size()));
    if (file.bad()) return failure("Unable to read the joint-fit JSON file.");
    text.resize(static_cast<std::size_t>(file.gcount()));
    return parseJson(text);
}

std::expected<GlobalFitResult, GlobalFitError> GlobalFitEngine::run(
    const GlobalFitData& data, const GlobalFitOptions& options,
    std::stop_token stop, const SystematicsProgress& progress) {
    if (const auto valid = validateData(data); !valid) return std::unexpected(valid.error());
    if (!std::isfinite(options.minimumMass) || !std::isfinite(options.maximumMass) ||
        options.minimumMass >= options.maximumMass || options.massPoints < 2 || options.massPoints > 101 ||
        options.toyCount < 1 || options.toyCount > 10'000 || options.seed >= 9'007'199'254'740'992ULL) {
        return failure("Use an increasing finite mass range, 2 to 101 mass points, 1 to 10000 toys and an integer seed below 2^53.");
    }
    const auto total = data.datasets.size() * (options.massPoints + 1) * (options.toyCount + 1);
    if (total > MaximumFitEvaluations) return failure("The requested scan exceeds 200000 fits; reduce datasets, mass points or toys.");
    for (const auto& d : data.datasets) {
        if (!d.responseModel && (options.minimumMass < d.model.binEdges.front() || options.maximumMass > d.model.binEdges.back())) {
            return failure(d.id + ": the entire mass grid must be inside every dataset's bin range.");
        }
    }
    GlobalFitResult result{.data = data, .options = options};
    std::size_t completed = 0;
    if (progress) progress(0, total);
    std::vector<double> masses;
    for (std::size_t j = 0; j < options.massPoints; ++j) {
        masses.push_back(j == 0 ? options.minimumMass : j + 1 == options.massPoints ? options.maximumMass :
            std::lerp(options.minimumMass, options.maximumMass, static_cast<double>(j) / static_cast<double>(options.massPoints - 1)));
    }
    std::vector<std::vector<PeakSearchModel>> models(data.datasets.size());
    for (std::size_t d = 0; d < data.datasets.size(); ++d) {
        for (const auto mass : masses) {
            if (stop.stop_requested()) return failure("Joint fit cancelled; no partial result published.");
            auto model = modelAt(data.datasets[d], mass);
            if (!model) return std::unexpected(model.error());
            models[d].push_back(std::move(*model));
        }
    }
    std::vector<std::vector<std::uint64_t>> counts;
    std::vector<NuisanceValues> globals(data.datasets.size());
    for (const auto& d : data.datasets) counts.push_back(d.counts);
    auto scan = [&](bool observed) -> std::expected<double, GlobalFitError> {
        std::vector<ConstrainedFit> backgrounds;
        for (std::size_t d = 0; d < data.datasets.size(); ++d) {
            if (stop.stop_requested()) return failure("Joint fit cancelled; no partial result published.");
            const auto fitted = fitPeakSearch(models[d].front(), counts[d], {.fixedSignalStrength = 0.0, .globalObservables = globals[d]});
            if (!fitted) return failure(data.datasets[d].id + ": H0 fit failed: " + describe(fitted.error()));
            backgrounds.push_back(*fitted);
            if (progress) progress(++completed, total);
        }
        if (observed) result.backgroundFits = backgrounds;
        double maximum = 0.0;
        for (std::size_t j = 0; j < options.massPoints; ++j) {
            GlobalFitPoint point;
            point.mass = masses[j];
            for (std::size_t d = 0; d < data.datasets.size(); ++d) {
                if (stop.stop_requested()) return failure("Joint fit cancelled; no partial result published.");
                const auto fitted = fitPeakSearch(models[d][j], counts[d], {.globalObservables = globals[d], .start = backgrounds[d]});
                if (!fitted) return failure(data.datasets[d].id + ": H1 fit failed: " + describe(fitted.error()));
                const double difference = fitted->logLikelihood - backgrounds[d].logLikelihood;
                if (!std::isfinite(difference) || difference < -1e-6) {
                    return failure(data.datasets[d].id + ": nested H1 likelihood is below H0; fit not accepted.");
                }
                point.statistic += 2.0 * std::max(0.0, difference);
                if (observed) point.fits.push_back(*fitted);
                if (progress) progress(++completed, total);
            }
            maximum = std::max(maximum, point.statistic);
            if (observed) {
                if (result.scan.empty() || point.statistic > result.scan[result.bestIndex].statistic) result.bestIndex = j;
                result.scan.push_back(std::move(point));
            }
        }
        return maximum;
    };
    const auto observed = scan(true);
    if (!observed) return std::unexpected(observed.error());
    for (std::size_t t = 0; t < options.toyCount; ++t) {
        for (std::size_t d = 0; d < data.datasets.size(); ++d) {
            if (stop.stop_requested()) return failure("Joint fit cancelled; no partial result published.");
            const auto toy = generateBackgroundToy(models[d].front(), result.backgroundFits[d].nuisances,
                options.seed, static_cast<std::uint64_t>(t * data.datasets.size() + d));
            if (!toy) return failure(data.datasets[d].id + ": null generation failed: " + describe(toy.error()));
            counts[d] = toy->counts;
            globals[d] = toy->globalObservables;
        }
        const auto maximum = scan(false);
        if (!maximum) return std::unexpected(maximum.error());
        result.nullMaxima.push_back(*maximum);
        if (*maximum >= *observed) ++result.exceeding;
    }
    if (stop.stop_requested()) return failure("Joint fit cancelled; no partial result published.");
    result.globalPValue = static_cast<double>(result.exceeding) / static_cast<double>(options.toyCount);
    if (result.exceeding == 0) {
        result.zeroExceedanceUpper95 = -std::expm1(std::log(0.05) / static_cast<double>(options.toyCount));
    }
    for (std::size_t d = 0; d < data.datasets.size(); ++d) {
        if (stop.stop_requested()) return failure("Joint fit cancelled; no partial result published.");
        const auto& model = models[d][result.bestIndex];
        const auto& best = result.scan[result.bestIndex].fits[d];
        auto nominal = expectedCounts(model, {});
        auto background = expectedCounts(model, result.backgroundFits[d].nuisances);
        const auto alternative = expectedCounts(model, best.nuisances);
        if (!nominal || !background || !alternative) return failure(data.datasets[d].id + ": fitted prediction is not representable.");
        GlobalFitPrediction prediction{std::move(*nominal), std::move(background->background), {}};
        for (std::size_t i = 0; i < alternative->signal.size(); ++i) {
            const double mean = best.signalStrength * alternative->signal[i] + alternative->background[i];
            if (!std::isfinite(mean) || mean < 0) return failure(data.datasets[d].id + ": fitted total is not representable.");
            prediction.fittedTotal.push_back(mean);
        }
        result.predictions.push_back(std::move(prediction));
    }
    if (stop.stop_requested()) return failure("Joint fit cancelled; no partial result published.");
    return result;
}

std::string GlobalFitEngine::report(const GlobalFitResult& result) {
    const auto& best = result.scan.at(result.bestIndex);
    std::string text = std::format(
        "JOINT BINNED SPECTRUM SEARCH - NOT A PARTICLE OR FORCE CONFIRMATION\n"
        "{} datasets | {} common-mass grid points | {} null toys | seed {}\n"
        "Grid [{:.10g}, {:.10g}] MeV/c^2; best grid mass {:.10g}, q_max {:.10g}{}.\n"
        "Each channel has its own nonnegative signal strength and independent Gaussian-constrained normalization/shape nuisances as specified.\n"
        "H0/H1 use the model recorded per channel: Gaussian signal / exponential background, or sourced response-folded templates.\n"
        "Input models are not automatically a validated Standard Model / X17 production calculation.\n"
        "Disjoint events and independent systematic constraints are DECLARED, not verified: {}\n"
        "Grid-global tail: {} / {} null maxima >= observed; empirical p = {:.10g}.\n",
        result.data.datasets.size(), result.scan.size(), result.nullMaxima.size(), result.options.seed,
        result.options.minimumMass, result.options.maximumMass, best.mass, best.statistic,
        result.bestIndex == 0 || result.bestIndex + 1 == result.scan.size() ? " (GRID BOUNDARY)" : "",
        result.data.independenceBasis, result.exceeding, result.nullMaxima.size(), result.globalPValue);
    if (result.zeroExceedanceUpper95) {
        text += std::format("ZERO EXCEEDANCES: not zero true p, not infinite significance. Exact one-sided 95% "
            "binomial upper bound {:.10g} for this fixed generating model.\n", *result.zeroExceedanceUpper95);
    }
    if (std::ranges::any_of(result.data.datasets, [](const auto& d) { return d.responseModel.has_value(); })) {
        text += "FIXED RESPONSE WARNING: matrix and true-bin shapes are held fixed. Finite calibration/template statistics, "
            "shape variations and shared covariance are NOT propagated. Only explicit signal-efficiency and background-normalization "
            "uncertainties are supported for folded models. No interpolation or extrapolation of missing mass templates.\n";
    }
    text += "Finite Monte Carlo precision; no Gaussian sigma conversion or 5-sigma discovery claim. "
        "The plug-in null uses fitted H0 nuisances; unknown background/response misspecification is not calibrated. "
        "The trial correction covers this prespecified grid only. All toys must fit; none are silently discarded.\n"
        "Profile fits use the existing numerical optimizer, not a proof of a continuous global optimum.\n\n";
    for (std::size_t d = 0; d < result.data.datasets.size(); ++d) {
        const auto& input = result.data.datasets[d];
        const auto& fit = best.fits[d];
        text += std::format("{} | {} | {} | version {} | sample {}\nModel basis: {}\n"
            "At best common mass: mu {:.10g}, q_channel {:.10g}, logL(H0) {:.10g}, logL(H1) {:.10g}\n",
            input.id, core::label(input.provenance), input.source, input.version, input.sampleId, input.modelBasis,
            fit.signalStrength, 2 * std::max(0.0, fit.logLikelihood - result.backgroundFits[d].logLikelihood),
            result.backgroundFits[d].logLikelihood, fit.logLikelihood);
        const auto& prediction = result.predictions.at(d);
        if (input.responseModel) {
            const auto& response = *input.responseModel;
            text += "MODEL: RESPONSE-FOLDED | reconstructed rows x true columns; lost events are not renormalized.\n";
            const auto sourceLine = [](std::string_view kind, const ModelInputSource& source) {
                return std::format("{}: {} | {} | version {}\n", kind, core::label(source.provenance), source.source, source.version);
            };
            text += sourceLine("Response", response.responseSource);
            text += sourceLine("True background", response.backgroundSource);
            text += sourceLine("True signal", response.signalSource);
            text += std::format("Calibration disjointness is DECLARED, not verified: {}\n"
                "Nominal accepted signal {:.10g} | signal acceptance {:.10g}; accepted background {:.10g} / true background {:.10g}.\n",
                response.calibrationBasis, sum(prediction.nominal.signal), prediction.nominal.signalFractionInRange,
                sum(prediction.nominal.background), sum(response.trueBackground));
        } else {
            text += "MODEL: Gaussian signal / exponential background (parametric).\n";
        }
        for (std::size_t k = 0; k < kNuisanceCount; ++k) {
            text += std::format("{}: H0 pull {:.10g}, H1 pull {:.10g}\n", name(kNuisances[k]),
                result.backgroundFits[d].nuisances[k], fit.nuisances[k]);
        }
        text += "RECONSTRUCTED BIN DIAGNOSTICS: low | high MeV/c^2 | observed | nominal signal(mu=1) | nominal background | fitted H0 | fitted H1\n";
        for (std::size_t i = 0; i < input.counts.size(); ++i) {
            text += std::format("{:.10g} | {:.10g} | {} | {:.10g} | {:.10g} | {:.10g} | {:.10g}\n",
                input.model.binEdges[i], input.model.binEdges[i + 1], input.counts[i],
                prediction.nominal.signal[i], prediction.nominal.background[i],
                prediction.fittedBackground[i], prediction.fittedTotal[i]);
        }
        text += "These residual inputs are diagnostics, not a calibrated goodness-of-fit p-value.\n\n";
    }
    text += "\nALL MASS POINTS: mass MeV/c^2 | joint q | channel strengths in input order\n";
    for (const auto& point : result.scan) {
        text += std::format("{:.10g} | {:.10g}", point.mass, point.statistic);
        for (const auto& fit : point.fits) text += std::format(" | {:.10g}", fit.signalStrength);
        text += "\n";
    }
    text += "\nNULL MAXIMA (SIMULATION):\n";
    for (const auto maximum : result.nullMaxima) text += std::format("{:.17g}\n", maximum);
    text += "\nINPUT SNAPSHOT (JSON, including counts, uncertainties and source metadata):\n" + inputJson(result.data).dump(2);
    return text + "\n\nVERDICT: X17 / fifth-force confirmation NOT ESTABLISHED. "
        "A peak is not particle identification; source authentication, validated background/detector models, "
        "independent replication and model-specific couplings/quantum numbers are still required. "
        "SIMULATION or USER INPUT counts are not experimental evidence.\n";
}

} // namespace x17::statistics

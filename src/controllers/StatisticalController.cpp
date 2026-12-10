#include "controllers/StatisticalController.h"
#include "statistics/OnOffPower.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <chrono>
#include <cmath>
#include <format>
#include <limits>
#include <utility>

namespace x17::controllers {

namespace {

std::expected<std::uint64_t, statistics::StatisticsError> observedInteger(double value) {
    if (!std::isfinite(value)) {
        return std::unexpected(statistics::StatisticsError::NonFiniteInput);
    }
    if (value < 0.0 || std::floor(value) != value || value >= 9'007'199'254'740'992.0) {
        return std::unexpected(statistics::StatisticsError::InvalidObservedCount);
    }
    return static_cast<std::uint64_t>(value);
}

constexpr double kExactIntegerLimit = 9'007'199'254'740'992.0; // 2^53

[[nodiscard]] bool integerIn(double value, double minimum, double maximum) {
    return std::isfinite(value) && std::floor(value) == value && value >= minimum && value <= maximum;
}

[[nodiscard]] std::expected<std::uint64_t, statistics::SystematicsError> seedFrom(double value) {
    if (!integerIn(value, 0.0, kExactIntegerLimit - 1.0)) {
        return std::unexpected(statistics::SystematicsError::InvalidRandomSeed);
    }
    return static_cast<std::uint64_t>(value);
}

[[nodiscard]] bool isSeparator(char character) {
    return character == ',' || character == ';' || character == ' ' || character == '\t' ||
           character == '\r' || character == '\n';
}

} // namespace

std::expected<void, statistics::ReplicationError> StatisticalController::freezeReplication(
    const std::filesystem::path& protocolPath, bool observationsUnseen) {
    if (replication_) return std::unexpected(statistics::ReplicationError{"The protocol is already frozen for this session; it cannot be replaced."});
    if (!observationsUnseen) {
        return std::unexpected(statistics::ReplicationError{"Confirm that the replication counts have not been inspected before freezing the protocol."});
    }
    auto plan = statistics::ReplicationTest::loadPlan(protocolPath);
    if (!plan) return std::unexpected(plan.error());
    const auto time = std::format("{:%FT%TZ}", std::chrono::floor<std::chrono::seconds>(std::chrono::system_clock::now()));
    auto json = statistics::ReplicationTest::planJson(*plan);
    auto report = std::format("LOCAL PROTOCOL FREEZE: {} (system clock, not a certified timestamp).\n"
        "Export and externally register the protocol before observing the replication counts. "
        "This session lock cannot prove absence of prior inspection or repeated protocols.\n\nFROZEN PLAN JSON\n{}\n", time, json);
    replication_ = ReplicationWorkflow{std::move(*plan), time, std::move(json), false, {}, {}, std::move(report)};
    return {};
}

std::expected<void, statistics::ReplicationError> StatisticalController::markReplicationProtocolExported() {
    if (!replication_) return std::unexpected(statistics::ReplicationError{"Freeze a protocol before exporting it."});
    replication_->protocolExported = true;
    return {};
}

std::expected<void, statistics::ReplicationError> StatisticalController::evaluateReplication(
    const std::filesystem::path& observationsPath) {
    if (!replication_ || !replication_->protocolExported) {
        return std::unexpected(statistics::ReplicationError{"Freeze and successfully export the protocol before importing observations."});
    }
    if (replication_->result) {
        return std::unexpected(statistics::ReplicationError{"This frozen protocol has already been evaluated; its original result is retained."});
    }
    auto data = statistics::ReplicationTest::loadData(observationsPath);
    auto result = data ? statistics::ReplicationTest::evaluate(replication_->plan, *data)
        : std::expected<statistics::ReplicationResult, statistics::ReplicationError>{std::unexpected(data.error())};
    if (!result) {
        replication_->error = result.error();
        return std::unexpected(result.error());
    }
    auto report = std::format("LOCAL PROTOCOL FREEZE: {} (system clock, not a certified timestamp).\n"
        "Protocol exported before this import; absence of prior inspection is declared, not verified. "
        "One completed evaluation per application session; restarting does not justify a new confirmatory test.\n\n",
        replication_->frozenAtUtc) + statistics::ReplicationTest::report(replication_->plan, *result);
    replication_->result = std::move(*result);
    replication_->error.reset();
    replication_->report = std::move(report);
    return {};
}

std::expected<std::string, statistics::StatisticsError> StatisticalController::observedOnOffReport(
    double onCount, double offCount, double transfer, double upperMarginPercent) {
    const auto on = observedInteger(onCount);
    const auto off = observedInteger(offCount);
    if (!on) return std::unexpected(on.error());
    if (!off) return std::unexpected(off.error());
    const double upper = transfer * (1.0 + upperMarginPercent / 100.0);
    if (!std::isfinite(upperMarginPercent) || upperMarginPercent < 0 || !std::isfinite(upper)) {
        return std::unexpected(statistics::StatisticsError::InvalidOnOffTransfer);
    }
    const auto nominal = statistics::onOffUpperTail(*on, *off, transfer);
    if (!nominal) return std::unexpected(nominal.error());
    const auto worst = upper == transfer ? nominal : statistics::onOffUpperTail(*on, *off, upper);
    if (!worst) return std::unexpected(worst.error());
    return std::format("USER INPUT | observed on/off: {}/{} | nominal transfer {:.8g} | upper transfer {:.8g}\n"
        "Local excess p (nominal): {:.8g} | p at upper transfer: {:.8g}\n"
        "Conditioned on the total count; the latter tail is conservative only if the true transfer is bounded above as stated. "
        "Neither tail is a discovery probability or corrected for choosing a region or mass after inspection.",
        *on, *off, transfer, upper, *nominal, *worst);
}

std::expected<GlobalFitWorkflowResult, statistics::GlobalFitError> StatisticalController::runGlobalFit(
    const GlobalFitInput& input, std::stop_token stop, const statistics::SystematicsProgress& progress) {
    if (!integerIn(input.massPoints, 2, 101) || !integerIn(input.toyCount, 1, 10000) ||
        !integerIn(input.seed, 0, kExactIntegerLimit - 1)) {
        return std::unexpected(statistics::GlobalFitError{
            "Use integer mass points (2-101), toys (1-10000) and seed (0 to 2^53-1)."});
    }
    if (stop.stop_requested()) {
        return std::unexpected(statistics::GlobalFitError{"Joint fit cancelled; no partial result published."});
    }
    const auto data = statistics::GlobalFitEngine::load(input.path);
    if (!data) return std::unexpected(data.error());
    auto result = statistics::GlobalFitEngine::run(*data, {input.minimumMass, input.maximumMass,
        static_cast<std::size_t>(input.massPoints), static_cast<std::size_t>(input.toyCount),
        static_cast<std::uint64_t>(input.seed)}, stop, progress);
    if (!result) return std::unexpected(result.error());
    auto report = statistics::GlobalFitEngine::report(*result);
    if (stop.stop_requested()) {
        return std::unexpected(statistics::GlobalFitError{"Joint fit cancelled; no partial result published."});
    }
    return GlobalFitWorkflowResult{std::move(*result), std::move(report)};
}

std::expected<void, services::JobError> StatisticalController::startGlobalFit(const GlobalFitInput& input) {
    return globalFitJob_.start([input](std::stop_token stop, const auto& progress) {
        return runGlobalFit(input, stop, progress);
    });
}

std::expected<ResearchWorkflowResult, statistics::ResearchError> StatisticalController::runResearch(
    const ResearchInput& input, std::stop_token stop, const statistics::StatisticsProgress& progress) {
    if (!integerIn(input.maximumDepth, 1.0, 96.0)) {
        return std::unexpected(statistics::ResearchError::InvalidOptions);
    }
    if (!integerIn(input.couplingPoints, 2.0, 1001.0)) {
        return std::unexpected(statistics::ResearchError::InvalidExplorationOptions);
    }
    const statistics::MassResearchOptions options{
        input.minimumMass, input.maximumMass, input.tolerance,
        static_cast<std::size_t>(input.maximumDepth), input.systematicCorrelation};
    auto research = statistics::researchMass(statistics::publishedMassMeasurements(), options, stop,
        [&progress](std::size_t completed, std::size_t total) {
            if (progress) {
                progress(completed * 20 / total, 100);
            }
        });
    if (!research) {
        return std::unexpected(research.error());
    }
    auto exploration = statistics::exploreEvidence(options,
        {input.minimumElectronCoupling, input.maximumElectronCoupling, static_cast<std::size_t>(input.couplingPoints)},
        stop, [&progress](std::size_t completed, std::size_t total) {
            if (progress) progress(20 + completed * 55 / total, 100);
        });
    if (!exploration) return std::unexpected(exploration.error());
    const diagnostics::ValidationSuiteOptions validationOptions{
        .parentMassMeV = research->fit.mass,
        .spinParity = physics::BosonSpinParity::Vector,
        .randomSeed = 17,
        .threadCount = 1};
    auto validations = diagnostics::ValidationSuite::run(validationOptions, stop,
        [&progress](std::size_t completed, std::size_t total) {
            if (progress) {
                progress(75 + completed * 25 / total, 100);
            }
        });
    if (!validations) {
        return std::unexpected(validations.error() == diagnostics::ValidationError::Cancelled
            ? statistics::ResearchError::Cancelled : statistics::ResearchError::ValidationFailure);
    }
    if (stop.stop_requested()) {
        return std::unexpected(statistics::ResearchError::Cancelled);
    }
    const auto validationCount = [&validations](diagnostics::ValidationStatus status) {
        return std::ranges::count(*validations, status, &diagnostics::ValidationResult::status);
    };
    std::string report = std::format(
        "RESEARCH COVERAGE | bundled inputs only; no discovery verdict\n"
        "CALCULATED - Mass consistency: {} baseline measurements, {} pairwise comparisons and {} family/correlation fits. "
        "See convergence and boundary flags for each fit.\n"
        "CONDITIONAL - Lifetime and couplings: {} lifetime record(s) interpreted separately from {} published benchmark scans. "
        "Spin-dependent ceilings are not spin identification.\n"
        "SOFTWARE VALIDATION - {} physics checks executed: {} PASS, {} WARNING, {} FAIL. "
        "They check numerical code and simulated kinematics, not the experimental detector response.\n"
        "PUBLISHED COUNTS - FASER photonic control and signal regions: see the counting cross-check, not an independent X17 search.\n"
        "CONTEXT ONLY - MEG II transition limits need a nuclear production model; PADME's published global p is not a reusable likelihood.\n"
        "EXPERIMENTAL COVERAGE - The four questions below cannot be evaluated with the bundled inputs. "
        "Blocked experimental analyses are not skipped software tests; simulated data cannot replace the missing measurements.\n"
        "EXPERIMENTAL DATA REQUIRED - Standard Model backgrounds versus a new particle: need calibrated IPC/external-pair predictions, "
        "control-region counts, acceptance, energy/angular response and systematic covariance. "
        "The separate joint search accepts supplied fixed response matrices and true-bin templates; it does not infer their validity or missing covariance.\n"
        "EXPERIMENTAL DATA REQUIRED - Spin/parity and branching fractions: need differential angular spectra, polarization and channel efficiencies.\n"
        "EXPERIMENTAL DATA REQUIRED - Independent replication and global significance: need independent samples, overlap information, "
        "a prespecified search and null calibration. Use the separate joint search only for suitable disjoint count spectra. "
        "For future independent counts, freeze and export a replication protocol before importing observations; "
        "its excess and prediction-deficit tests are not run on this catalogue.\n"
        "EXPERIMENTAL DATA REQUIRED - A fifth force: a conditional Yukawa range is not a force measurement. "
        "Need source/probe couplings and independent force-versus-distance data with backgrounds and uncertainties.\n\n",
        research->measurements.size(), research->contrasts.size(), exploration->familyFits.size(),
        exploration->lifetimes.size(), exploration->couplingScans.size(), validations->size(),
        validationCount(diagnostics::ValidationStatus::Pass), validationCount(diagnostics::ValidationStatus::Warning),
        validationCount(diagnostics::ValidationStatus::Fail));
    report += statistics::massResearchReport(*research);
    report += std::format("\nENGINE VALIDATIONS: Vector hypothesis, mass {:.8g} MeV/c^2, seed 17, one CPU worker.\n"
                          "These tests validate software and simulated kinematics, NOT the existence of X17.\n", research->fit.mass);
    for (const auto& test : *validations) {
        report += std::format("{} {}: {} = {:.8g} (PASS <= {:.8g}, FAIL > {:.8g}). {}\n",
            diagnostics::label(test.status), diagnostics::name(test.kind), test.figureOfMerit,
            test.measured, test.passTolerance, test.failTolerance, test.details);
    }
    report += statistics::evidenceExplorationReport(*exploration);
    if (stop.stop_requested()) return std::unexpected(statistics::ResearchError::Cancelled);
    return ResearchWorkflowResult{std::move(*research), std::move(*validations), std::move(report), std::move(*exploration)};
}

std::expected<void, services::JobError> StatisticalController::startResearch(const ResearchInput& input) {
    return researchJob_.start([input](std::stop_token stop, const auto& progress) {
        return runResearch(input, stop, progress);
    });
}

std::expected<PoissonAnalysisResult, statistics::StatisticsError>
StatisticalController::analyzePoisson(const PoissonAnalysisInput& input) const {
    const auto count = observedInteger(input.observedCount);
    if (!count) {
        return std::unexpected(count.error());
    }
    if (!std::isfinite(input.backgroundMean) || input.backgroundMean < 0.0 ||
        !std::isfinite(input.signalMean) || input.signalMean < 0.0) {
        return std::unexpected(statistics::StatisticsError::InvalidExpectedCount);
    }

    const auto observed = *count;
    const double alternativeMean = input.backgroundMean + input.signalMean;
    const std::array<std::uint64_t, 1> observedBins{observed};
    const std::array<double, 1> nullMeans{input.backgroundMean};
    const std::array<double, 1> alternativeMeans{alternativeMean};
    const auto comparison = statistics::PoissonLikelihood::compare(
        observedBins, nullMeans, alternativeMeans);
    if (!comparison) {
        return std::unexpected(comparison.error());
    }
    const auto pValue = statistics::PoissonLikelihood::upperTailPValue(
        observed, input.backgroundMean);
    if (!pValue) {
        return std::unexpected(pValue.error());
    }

    return PoissonAnalysisResult{
        .observedCount = observed,
        .backgroundMean = input.backgroundMean,
        .signalMean = input.signalMean,
        .nullLogLikelihood = comparison->nullLogLikelihood,
        .alternativeLogLikelihood = comparison->alternativeLogLikelihood,
        .twiceLogLikelihoodRatio = comparison->twiceLogLikelihoodRatio,
        .localUpperTailPValue = *pValue};
}

std::expected<statistics::PoissonPseudoExperimentResult, statistics::StatisticsError>
StatisticalController::estimatePoissonPower(const PoissonPseudoExperimentInput& input,
    std::stop_token stop, const statistics::StatisticsProgress& progress) const {
    if (!std::isfinite(input.experimentCount)) {
        return std::unexpected(statistics::StatisticsError::InvalidExperimentCount);
    }
    if (input.experimentCount < 1.0 ||
        std::floor(input.experimentCount) != input.experimentCount ||
        input.experimentCount > static_cast<double>(
            statistics::PoissonPseudoExperiments::MaximumExperimentCount)) {
        return std::unexpected(statistics::StatisticsError::InvalidExperimentCount);
    }
    if (!std::isfinite(input.randomSeed) || input.randomSeed < 0.0 ||
        std::floor(input.randomSeed) != input.randomSeed ||
        input.randomSeed >= 9'007'199'254'740'992.0) {
        return std::unexpected(statistics::StatisticsError::InvalidRandomSeed);
    }

    return statistics::PoissonPseudoExperiments::estimatePower(
        input.backgroundMean,
        input.signalMean,
        input.nominalSignificance,
        static_cast<std::size_t>(input.experimentCount),
        static_cast<std::uint64_t>(input.randomSeed), stop, progress);
}

std::expected<PoissonInferenceResult, statistics::StatisticsError>
StatisticalController::inferPoisson(const PoissonInferenceInput& input) const {
    const auto observed = observedInteger(input.observedCount);
    if (!observed) {
        return std::unexpected(observed.error());
    }
    const auto profile = statistics::ProfileLikelihood::poisson(
        *observed, input.testedSignal, input.backgroundMean, input.backgroundStandardDeviation);
    if (!profile) {
        return std::unexpected(profile.error());
    }
    const auto interval = statistics::PoissonLikelihood::meanInterval(*observed, input.intervalProbability);
    if (!interval) {
        return std::unexpected(interval.error());
    }
    const auto posterior = statistics::BayesianPosterior::poissonGamma(
        *observed, input.exposure, input.priorShape, input.priorRate, input.intervalProbability);
    if (!posterior) {
        return std::unexpected(posterior.error());
    }
    return PoissonInferenceResult{*profile, *interval, *posterior};
}

std::expected<statistics::PeakSearchModel, statistics::SystematicsError> StatisticalController::peakSearchModel(
    const PeakSearchInput& input) {
    if (!integerIn(input.binCount, 1.0, 1000.0) || !std::isfinite(input.minimumMass) ||
        !std::isfinite(input.maximumMass) || !(input.minimumMass < input.maximumMass)) {
        return std::unexpected(statistics::SystematicsError::InvalidBinning);
    }
    statistics::PeakSearchModel model{
        .peakMass = input.peakMass,
        .peakResolution = input.peakResolution,
        .referenceOpeningAngleDegrees = input.openingAngleDegrees,
        .expectedSignal = input.expectedSignal,
        .expectedBackground = input.expectedBackground,
        .backgroundSlope = input.backgroundSlope};
    const auto bins = static_cast<std::size_t>(input.binCount);
    model.binEdges.reserve(bins + 1);
    for (std::size_t i = 0; i < bins; ++i) {
        model.binEdges.push_back(input.minimumMass +
            (input.maximumMass - input.minimumMass) * static_cast<double>(i) / static_cast<double>(bins));
    }
    model.binEdges.push_back(input.maximumMass);
    for (std::size_t k = 0; k < statistics::kNuisanceCount; ++k) {
        const double percent = input.uncertaintyPercent[k];
        if (!(percent >= 0.0 && percent <= 100.0)) {
            return std::unexpected(statistics::SystematicsError::InvalidUncertainty);
        }
        model.relativeUncertainty[k] = percent / 100.0;
    }
    if (const auto valid = statistics::validate(model); !valid) {
        return std::unexpected(valid.error());
    }
    return model;
}

std::expected<std::vector<std::uint64_t>, statistics::SystematicsError> StatisticalController::parseCounts(
    std::string_view text) {
    std::vector<std::uint64_t> counts;
    std::size_t position = 0;
    while (position < text.size()) {
        if (isSeparator(text[position])) {
            ++position;
            continue;
        }
        std::size_t end = position;
        while (end < text.size() && !isSeparator(text[end])) {
            ++end;
        }
        const auto token = text.substr(position, end - position);
        std::uint64_t value{};
        const auto [last, error] = std::from_chars(token.data(), token.data() + token.size(), value);
        if (error != std::errc{} || last != token.data() + token.size() ||
            static_cast<double>(value) >= kExactIntegerLimit) {
            return std::unexpected(statistics::SystematicsError::InvalidObservedCount);
        }
        if (counts.size() == 1000) {
            return std::unexpected(statistics::SystematicsError::MismatchedBins);
        }
        counts.push_back(value);
        position = end;
    }
    return counts;
}

std::string StatisticalController::formatCounts(std::span<const std::uint64_t> counts) {
    std::string text;
    for (const auto count : counts) {
        if (!text.empty()) {
            text += ", ";
        }
        text += std::to_string(count);
    }
    return text;
}

std::expected<std::vector<std::uint64_t>, statistics::SystematicsError> StatisticalController::generatePeakSearchData(
    const PeakSearchInput& input, double signalStrength, double randomSeed) {
    const auto model = peakSearchModel(input);
    if (!model) {
        return std::unexpected(model.error());
    }
    const auto seed = seedFrom(randomSeed);
    if (!seed) {
        return std::unexpected(seed.error());
    }
    return statistics::generatePseudoData(*model, signalStrength, *seed);
}

std::expected<statistics::SignalStrengthResult, statistics::SystematicsError> StatisticalController::analyzePeakSearch(
    const PeakSearchInput& input, std::span<const std::uint64_t> observed) {
    const auto model = peakSearchModel(input);
    if (!model) {
        return std::unexpected(model.error());
    }
    return statistics::analyzeSignalStrength(*model, observed);
}

std::expected<statistics::LikelihoodScan, statistics::SystematicsError> StatisticalController::scanPeakSearch(
    const PeakSearchInput& input, std::span<const std::uint64_t> observed, const PeakSearchScanInput& scan,
    std::stop_token stop, const statistics::SystematicsProgress& progress) {
    const auto model = peakSearchModel(input);
    if (!model) {
        return std::unexpected(model.error());
    }
    if (!integerIn(scan.pointCount, 2.0, 1000.0)) {
        return std::unexpected(statistics::SystematicsError::InvalidScan);
    }
    if (!integerIn(scan.quadratureOrder, 2.0, 20.0)) {
        return std::unexpected(statistics::SystematicsError::InvalidQuadratureOrder);
    }
    return statistics::scanSignalStrength(*model, observed, scan.maximumSignalStrength,
        static_cast<std::size_t>(scan.pointCount), static_cast<std::size_t>(scan.quadratureOrder), stop, progress);
}

std::expected<statistics::TestStatisticDistribution, statistics::SystematicsError>
StatisticalController::peakSearchPseudoExperiments(const PeakSearchInput& input,
    std::span<const std::uint64_t> observed, const PeakSearchToyInput& toys, std::stop_token stop,
    const statistics::SystematicsProgress& progress) {
    const auto model = peakSearchModel(input);
    if (!model) {
        return std::unexpected(model.error());
    }
    if (!integerIn(toys.toyCount, 1.0, static_cast<double>(statistics::kMaximumToys))) {
        return std::unexpected(statistics::SystematicsError::InvalidToyCount);
    }
    const auto seed = seedFrom(toys.randomSeed);
    if (!seed) {
        return std::unexpected(seed.error());
    }
    return statistics::discoveryTestDistribution(*model, observed, static_cast<std::size_t>(toys.toyCount),
        *seed, stop, progress);
}

std::expected<statistics::LookElsewhereResult, statistics::SystematicsError>
StatisticalController::peakSearchLookElsewhere(const PeakSearchInput& input,
    std::span<const std::uint64_t> observed, const LookElsewhereInput& scan, std::stop_token stop,
    const statistics::SystematicsProgress& progress) {
    const auto model = peakSearchModel(input);
    if (!model) {
        return std::unexpected(model.error());
    }
    if (!integerIn(scan.massPoints, 2.0, 1000.0)) {
        return std::unexpected(statistics::SystematicsError::InvalidScan);
    }
    if (!integerIn(scan.toyCount, 1.0, static_cast<double>(statistics::kMaximumToys))) {
        return std::unexpected(statistics::SystematicsError::InvalidToyCount);
    }
    const auto seed = seedFrom(scan.randomSeed);
    if (!seed) {
        return std::unexpected(seed.error());
    }
    return statistics::lookElsewhere(*model, observed, scan.minimumMass, scan.maximumMass,
        static_cast<std::size_t>(scan.massPoints), static_cast<std::size_t>(scan.toyCount), *seed, stop, progress);
}

std::expected<void, services::JobError> StatisticalController::startPeakSearchScan(
    const PeakSearchInput& input, std::vector<std::uint64_t> observed, const PeakSearchScanInput& scan) {
    return peakSearchJob_.start([input, observed = std::move(observed), scan](
        std::stop_token stop, const statistics::SystematicsProgress& progress)
            -> std::expected<PeakSearchJobResult, statistics::SystematicsError> {
        auto result = scanPeakSearch(input, observed, scan, stop, progress);
        if (!result) {
            return std::unexpected(result.error());
        }
        return PeakSearchJobResult{std::move(*result)};
    });
}

std::expected<void, services::JobError> StatisticalController::startPeakSearchPseudoExperiments(
    const PeakSearchInput& input, std::vector<std::uint64_t> observed, const PeakSearchToyInput& toys) {
    return peakSearchJob_.start([input, observed = std::move(observed), toys](
        std::stop_token stop, const statistics::SystematicsProgress& progress)
            -> std::expected<PeakSearchJobResult, statistics::SystematicsError> {
        auto result = peakSearchPseudoExperiments(input, observed, toys, stop, progress);
        if (!result) {
            return std::unexpected(result.error());
        }
        return PeakSearchJobResult{std::move(*result)};
    });
}

std::expected<void, services::JobError> StatisticalController::startPeakSearchLookElsewhere(
    const PeakSearchInput& input, std::vector<std::uint64_t> observed, const LookElsewhereInput& scan) {
    return peakSearchJob_.start([input, observed = std::move(observed), scan](
        std::stop_token stop, const statistics::SystematicsProgress& progress)
            -> std::expected<PeakSearchJobResult, statistics::SystematicsError> {
        auto result = peakSearchLookElsewhere(input, observed, scan, stop, progress);
        if (!result) {
            return std::unexpected(result.error());
        }
        return PeakSearchJobResult{std::move(*result)};
    });
}

std::expected<visualization::Chart, visualization::ChartError> StatisticalController::likelihoodScanChart(
    const statistics::LikelihoodScan& scan) {
    std::vector<visualization::Series> series;
    double highest = 0.0;
    const auto addSeries = [&](std::string id, std::string label, double statistics::LikelihoodScanPoint::* member) {
        visualization::Series line{.id = std::move(id), .label = std::move(label),
                                   .provenance = core::Provenance::StatisticalResult};
        for (const auto& point : scan.points) {
            const double value = point.*member;
            if (std::isfinite(value)) {
                line.points.push_back({point.signalStrength, value});
                highest = std::max(highest, value);
            }
        }
        if (!line.points.empty()) {
            series.push_back(std::move(line));
        }
    };
    addSeries("profiled", "Nuisances profiled (total)", &statistics::LikelihoodScanPoint::profiled);
    addSeries("statistical", "Nuisances fixed at best fit (statistical only)",
              &statistics::LikelihoodScanPoint::statisticalOnly);
    addSeries("marginalised", "Nuisances marginalised (Gaussian priors)", &statistics::LikelihoodScanPoint::marginalised);
    if (series.empty()) {
        return std::unexpected(visualization::ChartError::EmptyData);
    }
    return visualization::makeLinePlot(
        "Signal-strength likelihood scan",
        std::format("-2 Delta ln L(mu): best fit mu = {:.6g}; marginal likelihood by Gauss-Hermite order {} "
                    "({} nodes); 95 % credible upper limit {:.6g} for a flat prior on [0, {:.6g}]. "
                    "STATISTICAL RESULT from user-supplied or SIMULATION counts, not experimental data.",
            scan.bestSignalStrength, scan.quadratureOrder, scan.quadratureNodes, scan.credibleUpperLimit95,
            scan.maximumSignalStrength),
        std::move(series),
        visualization::Axis{"Signal strength mu", "", 0.0, scan.maximumSignalStrength},
        visualization::Axis{"-2 Delta ln L", "", 0.0, highest > 0.0 ? 1.05 * highest : 1.0});
}

std::expected<visualization::Chart, visualization::ChartError> StatisticalController::testStatisticChart(
    const statistics::TestStatisticDistribution& distribution) {
    if (distribution.nullStatistics.empty()) {
        return std::unexpected(visualization::ChartError::EmptyData);
    }
    const double largest = std::max(distribution.observedStatistic,
        *std::ranges::max_element(distribution.nullStatistics));
    const std::array inputs{visualization::HistogramInput{
        .id = "null-q0",
        .label = std::format("Background-only q0 ({} pseudo-experiments)", distribution.nullStatistics.size()),
        .provenance = core::Provenance::SimulatedData,
        .values = distribution.nullStatistics}};
    return visualization::makeHistogramOverlay(
        "Discovery test statistic under the background-only hypothesis",
        std::format("Observed q0 = {:.6g}; empirical p-value estimate {:.6g} +/- {:.3g} ({} of {} converged pseudo-experiments "
                    "with q0 >= observed, {} excluded fits); asymptotic p-value {:.6g}. Seed {}. SIMULATION. "
                    "Zero exceedances do not give a zero true p-value or a 1/N upper bound.",
            distribution.observedStatistic, distribution.empiricalPValue, distribution.empiricalPValueError,
            distribution.exceeding, distribution.nullStatistics.size(), distribution.failedFits,
            distribution.asymptoticPValue, distribution.seed),
        inputs, 40, visualization::Axis{"Discovery statistic q0", "", 0.0, largest > 0.0 ? 1.05 * largest : 1.0},
        "Pseudo-experiments", "");
}

std::expected<visualization::Chart, visualization::ChartError> StatisticalController::lookElsewhereChart(
    const statistics::LookElsewhereResult& result) {
    if (result.scan.size() < 2) {
        return std::unexpected(visualization::ChartError::EmptyData);
    }
    visualization::Series local{.id = "local-p", .label = "Local asymptotic p-value",
                                .provenance = core::Provenance::StatisticalResult};
    double lowest = 1.0;
    for (const auto& point : result.scan) {
        if (point.localPValue > 0.0) {
            local.points.push_back({point.mass, point.localPValue});
            lowest = std::min(lowest, point.localPValue);
        }
    }
    if (local.points.empty()) {
        return std::unexpected(visualization::ChartError::EmptyData);
    }
    const double minimumMass = result.scan.front().mass;
    const double maximumMass = result.scan.back().mass;
    std::vector<visualization::Series> series{std::move(local)};
    if (result.globalPValue > 0.0) {
        series.push_back({.id = "global-p", .label = "Global p-value of the largest excess",
                          .provenance = core::Provenance::StatisticalResult,
                          .points = {{minimumMass, result.globalPValue}, {maximumMass, result.globalPValue}}});
        lowest = std::min(lowest, result.globalPValue);
    }
    const double converged = static_cast<double>(result.nullMaxima.size());
    return visualization::makeLinePlot(
        "Local p-value against the hypothesised peak mass",
        std::format("Largest local excess at {:.6g} MeV/c^2: q0 = {:.6g}, local p = {:.6g}; global p {}"
                    " from {} converged background-only pseudo-experiments (seed {}, {} excluded fits). "
                    "STATISTICAL RESULT from user-supplied or SIMULATION counts, not experimental data.",
            result.scan[result.bestIndex].mass, result.maximumStatistic, result.minimumLocalPValue,
            result.exceeding == 0 ? std::format("estimate = 0 (MC resolution {:.3g}, NOT an upper bound)", 1.0 / converged)
                                  : std::format("= {:.6g} +/- {:.3g}", result.globalPValue, result.globalPValueError),
            result.nullMaxima.size(), result.seed, result.failedFits),
        std::move(series),
        visualization::Axis{"Hypothesised peak mass", "MeV/c^2", minimumMass, maximumMass},
        visualization::Axis{"p-value", "", std::pow(10.0, std::floor(std::log10(lowest))), 1.0,
                            visualization::AxisScale::Logarithmic});
}

std::expected<void, services::JobError> StatisticalController::startPoissonPower(
    const PoissonPseudoExperimentInput& input) {
    return pseudoExperiments_.start([this, input](
        std::stop_token stop, const statistics::StatisticsProgress& progress) {
        return estimatePoissonPower(input, stop, progress);
    });
}

std::expected<visualization::Chart, visualization::ChartError> StatisticalController::researchMassChart(
    const statistics::MassResearchResult& result) {
    if (result.measurements.empty()) return std::unexpected(visualization::ChartError::EmptyData);
    std::vector<visualization::Series> series;
    double minimum = result.fit.mass - result.fit.standardError;
    double maximum = result.fit.mass + result.fit.standardError;
    const auto add = [&](std::string label, double mass, double uncertainty, core::Provenance provenance) {
        const double index = static_cast<double>(series.size() + 1);
        minimum = std::min(minimum, mass - uncertainty);
        maximum = std::max(maximum, mass + uncertainty);
        series.push_back({.id = std::to_string(series.size()), .label = std::move(label), .provenance = provenance,
            .points = {{index, mass - uncertainty}, {index, mass + uncertainty},
                       {index, mass}, {index - 0.08, mass}, {index + 0.08, mass}}});
    };
    for (const auto& measurement : result.measurements) {
        add(std::format("{}. {}", series.size() + 1, measurement.nucleus), measurement.mass,
            std::hypot(measurement.statistical, measurement.systematic), measurement.provenance);
    }
    add(std::format("{}. Common fit", series.size() + 1), result.fit.mass, result.fit.standardError,
        core::Provenance::StatisticalResult);
    const double padding = std::max(0.05, (maximum - minimum) * 0.12);
    return visualization::makeLinePlot("Published masses and common fit",
        std::format("Crosses mark central masses. Bars show individual statistical/systematic errors in quadrature "
            "and one standard error for the common fit (assumed systematic correlation {:.3g}). "
            "The common fit reuses these measurements; it is NOT an independent confirmation. {}",
            result.options.systematicCorrelation,
            result.boundaryLimited || !result.converged ? "Boundary/depth limit: compatibility p-value NOT CALIBRATED."
                                                       : "Compatibility is not evidence for a new particle."),
        std::move(series), {"Measurement index (legend)", "", 0.0, static_cast<double>(result.measurements.size() + 2)},
        {"Mass", "MeV/c^2", minimum - padding, maximum + padding});
}

std::expected<visualization::Chart, visualization::ChartError> StatisticalController::researchConvergenceChart(
    const statistics::MassResearchResult& result) {
    if (result.steps.empty()) return std::unexpected(visualization::ChartError::EmptyData);
    visualization::Series lower{.id = "lower", .label = "Lower search bound",
        .provenance = core::Provenance::Computed};
    visualization::Series upper{.id = "upper", .label = "Upper search bound",
        .provenance = core::Provenance::Computed};
    for (std::size_t i = 0; i < result.steps.size(); ++i) {
        lower.points.push_back({static_cast<double>(i), result.steps[i].lower});
        upper.points.push_back({static_cast<double>(i), result.steps[i].upper});
    }
    lower.points.push_back({static_cast<double>(result.steps.size()), result.finalLower});
    upper.points.push_back({static_cast<double>(result.steps.size()), result.finalUpper});
    return visualization::makeLinePlot("Recursive search convergence",
        "Numerical search bounds, NOT an experimental confidence interval. Every recorded refinement is shown; "
        "convergence does not establish X17 or a fifth force.",
        {std::move(lower), std::move(upper)},
        {"Refinement", "", 0.0, static_cast<double>(result.steps.size())},
        {"Search bound", "MeV/c^2", result.options.minimumMass, result.options.maximumMass});
}

std::expected<visualization::Chart, visualization::ChartError> StatisticalController::jointScanChart(
    const statistics::GlobalFitResult& result) {
    if (result.scan.size() < 2) return std::unexpected(visualization::ChartError::EmptyData);
    visualization::Series scan{.id = "joint-q0", .label = "Joint test statistic",
        .provenance = core::Provenance::StatisticalResult};
    double maximum = 0.0;
    for (const auto& point : result.scan) {
        scan.points.push_back({point.mass, point.statistic});
        maximum = std::max(maximum, point.statistic);
    }
    return visualization::makeLinePlot("Joint spectrum mass scan",
        std::format("All {} tested masses, without interpolation of the physical model. "
            "{} / {} null maxima exceed the observed maximum. Lines only connect grid points. "
            "Read the full report for the global calibration and model assumptions; this statistic is NOT sigma.",
            result.scan.size(), result.exceeding, result.nullMaxima.size()),
        {std::move(scan)}, {"Tested mass", "MeV/c^2", result.scan.front().mass, result.scan.back().mass},
        {"Joint q0", "", 0.0, maximum > 0.0 ? maximum * 1.1 : 1.0});
}

std::expected<visualization::Chart, visualization::ChartError> StatisticalController::jointSpectrumChart(
    const statistics::GlobalFitResult& result, std::size_t datasetIndex) {
    if (datasetIndex >= result.data.datasets.size() || datasetIndex >= result.predictions.size() ||
        result.bestIndex >= result.scan.size()) return std::unexpected(visualization::ChartError::InvalidGrid);
    const auto& dataset = result.data.datasets[datasetIndex];
    const auto& prediction = result.predictions[datasetIndex];
    const auto& edges = dataset.model.binEdges;
    if (dataset.counts.empty() || edges.size() != dataset.counts.size() + 1 ||
        prediction.fittedBackground.size() != dataset.counts.size() ||
        prediction.fittedTotal.size() != dataset.counts.size()) {
        return std::unexpected(visualization::ChartError::InvalidGrid);
    }
    std::vector<visualization::Series> series{
        {.id = "observed", .label = "Observed counts", .provenance = dataset.provenance},
        {.id = "background", .label = "Background-only fit H0", .provenance = core::Provenance::StatisticalResult},
        {.id = "total", .label = "Signal + background fit H1", .provenance = core::Provenance::StatisticalResult}};
    double maximum = 0.0;
    for (auto& line : series) line.binEdges = edges;
    for (std::size_t i = 0; i < dataset.counts.size(); ++i) {
        const double center = (edges[i] + edges[i + 1]) / 2.0;
        const std::array values{static_cast<double>(dataset.counts[i]),
            prediction.fittedBackground[i], prediction.fittedTotal[i]};
        for (std::size_t j = 0; j < values.size(); ++j) {
            series[j].points.push_back({center, values[j]});
            maximum = std::max(maximum, values[j]);
        }
    }
    auto chart = visualization::makeLinePlot("Observed and predicted spectrum: " + dataset.id,
        std::format("{} | {} | version {}. Integrated events per original bin, NOT a density; "
            "H1 is evaluated at the best grid mass {:.6g} MeV/c^2. {}"
            "A visual comparison is not a calibrated goodness-of-fit test.",
            core::label(dataset.provenance), dataset.source, dataset.version, result.scan[result.bestIndex].mass,
            dataset.responseModel ? "Fixed response and templates; losses are retained, shape/calibration uncertainty is not propagated. " : ""),
        std::move(series), {"Reconstructed mass", "MeV/c^2", edges.front(), edges.back()},
        {"Events per bin", "", 0.0, maximum > 0.0 ? maximum * 1.15 : 1.0});
    if (chart) chart->kind = visualization::ChartKind::Histogram1D;
    return chart;
}

std::expected<visualization::Chart, visualization::ChartError> StatisticalController::replicationChart(
    const statistics::ReplicationPlan& plan, const statistics::ReplicationResult& result) {
    if (plan.channels.empty() || result.channels.size() != plan.channels.size()) {
        return std::unexpected(visualization::ChartError::InvalidGrid);
    }
    visualization::Series excess{.id = "excess", .label = "Excess above background (adjusted p)",
        .provenance = core::Provenance::StatisticalResult};
    visualization::Series deficit{.id = "deficit", .label = "Deficit below prediction (adjusted p)",
        .provenance = core::Provenance::StatisticalResult};
    std::string channels;
    for (std::size_t i = 0; i < plan.channels.size(); ++i) {
        const double index = static_cast<double>(i + 1);
        excess.points.push_back({index, result.channels[i].adjustedExcessP});
        deficit.points.push_back({index, result.channels[i].adjustedDeficitP});
        channels += std::format("{}{}: {}", i == 0 ? "" : "; ", i + 1, plan.channels[i].id);
    }
    const double end = static_cast<double>(plan.channels.size()) + 0.5;
    return visualization::makeLinePlot("Independent replication: both test directions",
        "Bonferroni-adjusted probabilities for ALL planned channels, including negative outcomes. "
        "An adjusted p <= family alpha rejects the corresponding hypothesis, not all X17 models. "
        "Non-rejection is not confirmation. Lines only guide the eye; channels are not pooled. " + channels,
        {std::move(excess), std::move(deficit),
            {.id = "alpha", .label = std::format("Family alpha = {:.4g}", plan.familyAlpha),
             .provenance = core::Provenance::UserInput, .points = {{0.5, plan.familyAlpha}, {end, plan.familyAlpha}}}},
        {"Channel (frozen plan order)", "", 0.5, end}, {"Adjusted probability", "", 0.0, 1.05});
}

} // namespace x17::controllers

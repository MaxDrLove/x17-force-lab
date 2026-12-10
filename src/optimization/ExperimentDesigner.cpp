#include "optimization/ExperimentDesigner.h"

#include <algorithm>
#include <cmath>
#include <cctype>
#include <functional>
#include <format>
#include <limits>
#include <ranges>
#include <utility>

namespace x17::optimization {

namespace {

constexpr double MaximumYieldPerEvent = 1e12;

[[nodiscard]] bool hasText(std::string_view value) noexcept {
    return std::ranges::any_of(value, [](unsigned char character) {
        return std::isspace(character) == 0;
    });
}

[[nodiscard]] bool validConstraint(const std::optional<double>& value, bool allowZero = false) noexcept {
    return !value || (std::isfinite(*value) && (allowZero ? *value >= 0.0 : *value > 0.0));
}

[[nodiscard]] bool satisfies(
    const ExperimentCandidate& candidate, const ExperimentDesignConstraints& constraints) noexcept {
    return (!constraints.maximumBeamEnergyMeV ||
            candidate.beamEnergyMeV <= *constraints.maximumBeamEnergyMeV) &&
        (!constraints.maximumDetectorResolutionMeV ||
            candidate.detectorResolutionMeV <= *constraints.maximumDetectorResolutionMeV) &&
        (!constraints.minimumAngularAcceptance ||
            candidate.angularAcceptance >= *constraints.minimumAngularAcceptance) &&
        (!constraints.maximumEventCount || candidate.eventCount <= *constraints.maximumEventCount);
}

[[nodiscard]] double poissonKl(double sourceMean, double referenceMean) noexcept {
    const double difference = sourceMean - referenceMean;
    const double relativeDifference = difference / referenceMean;
    const double logRatio = std::isfinite(relativeDifference) && relativeDifference > -1.0
        ? std::log1p(relativeDifference)
        : std::log(sourceMean) - std::log(referenceMean);
    const double divergence = sourceMean * logRatio - difference;
    return std::max(0.0, divergence);
}

[[nodiscard]] bool isKnownObjective(SensitivityObjective objective) noexcept {
    return objective == SensitivityObjective::Discovery || objective == SensitivityObjective::Exclusion;
}

} // namespace

std::expected<ExperimentDesignResult, ExperimentDesignerError> ExperimentDesigner::rank(
    const std::vector<ExperimentCandidate>& candidates,
    const ExperimentDesignConstraints& constraints,
    SensitivityObjective objective) {
    if (candidates.empty()) {
        return std::unexpected(ExperimentDesignerError::NoCandidates);
    }
    if (candidates.size() > MaximumCandidates) {
        return std::unexpected(ExperimentDesignerError::TooManyCandidates);
    }
    if (!isKnownObjective(objective)) {
        return std::unexpected(ExperimentDesignerError::UnknownObjective);
    }
    if (!validConstraint(constraints.maximumBeamEnergyMeV) ||
        !validConstraint(constraints.maximumDetectorResolutionMeV) ||
        !validConstraint(constraints.minimumAngularAcceptance, true) ||
        (constraints.minimumAngularAcceptance && *constraints.minimumAngularAcceptance > 1.0) ||
        (constraints.maximumEventCount &&
            (*constraints.maximumEventCount == 0 || *constraints.maximumEventCount > MaximumEventCount))) {
        return std::unexpected(ExperimentDesignerError::InvalidConstraint);
    }

    ExperimentDesignResult result;
    result.objective = objective;
    result.rankings.reserve(candidates.size());
    for (const auto& candidate : candidates) {
        if (!hasText(candidate.isotope)) {
            return std::unexpected(ExperimentDesignerError::EmptyIsotope);
        }
        if (!hasText(candidate.transition)) {
            return std::unexpected(ExperimentDesignerError::EmptyTransition);
        }
        if (!hasText(candidate.predictionBasis)) {
            return std::unexpected(ExperimentDesignerError::EmptyPredictionBasis);
        }
        if (!std::isfinite(candidate.beamEnergyMeV) ||
            !std::isfinite(candidate.detectorResolutionMeV) ||
            !std::isfinite(candidate.angularAcceptance) ||
            !std::isfinite(candidate.expectedH0YieldPerEvent) ||
            !std::isfinite(candidate.expectedH1YieldPerEvent)) {
            return std::unexpected(ExperimentDesignerError::NonFiniteInput);
        }
        if (candidate.beamEnergyMeV <= 0.0) {
            return std::unexpected(ExperimentDesignerError::NonPositiveBeamEnergy);
        }
        if (candidate.detectorResolutionMeV <= 0.0) {
            return std::unexpected(ExperimentDesignerError::NonPositiveResolution);
        }
        if (candidate.angularAcceptance <= 0.0 || candidate.angularAcceptance > 1.0) {
            return std::unexpected(ExperimentDesignerError::InvalidAcceptance);
        }
        if (candidate.eventCount == 0 || candidate.eventCount > MaximumEventCount) {
            return std::unexpected(ExperimentDesignerError::InvalidEventCount);
        }
        if (candidate.expectedH0YieldPerEvent <= 0.0 ||
            candidate.expectedH0YieldPerEvent > MaximumYieldPerEvent ||
            candidate.expectedH1YieldPerEvent <= 0.0 ||
            candidate.expectedH1YieldPerEvent > MaximumYieldPerEvent) {
            return std::unexpected(ExperimentDesignerError::InvalidPrediction);
        }
        if (!satisfies(candidate, constraints)) {
            ++result.constraintRejectedCount;
            continue;
        }

        const double exposure = static_cast<double>(candidate.eventCount) * candidate.angularAcceptance;
        const double meanH0 = exposure * candidate.expectedH0YieldPerEvent;
        const double meanH1 = exposure * candidate.expectedH1YieldPerEvent;
        if (!std::isfinite(meanH0) || !std::isfinite(meanH1)) {
            return std::unexpected(ExperimentDesignerError::NonFiniteInput);
        }
        if (meanH0 <= 0.0 || meanH1 <= 0.0) {
            return std::unexpected(ExperimentDesignerError::InvalidPredictedMean);
        }
        const double klH1H0 = poissonKl(meanH1, meanH0);
        const double klH0H1 = poissonKl(meanH0, meanH1);
        if (!std::isfinite(klH1H0) || !std::isfinite(klH0H1)) {
            return std::unexpected(ExperimentDesignerError::NonFiniteInput);
        }
        const double discovery = std::sqrt(2.0 * klH1H0);
        const double exclusion = std::sqrt(2.0 * klH0H1);
        result.rankings.push_back({
            .candidate = candidate,
            .expectedEventsH0 = meanH0,
            .expectedEventsH1 = meanH1,
            .klH1GivenH0 = klH1H0,
            .klH0GivenH1 = klH0H1,
            .expectedLogLikelihoodRatioUnderH1 = klH1H0,
            .expectedLogLikelihoodRatioUnderH0 = -klH0H1,
            .expectedDiscoverySensitivity = discovery,
            .expectedExclusionSensitivity = exclusion,
            .objectiveScore = objective == SensitivityObjective::Discovery ? discovery : exclusion});
    }

    if (result.rankings.empty()) {
        return std::unexpected(ExperimentDesignerError::NoCandidatesSatisfyConstraints);
    }
    std::ranges::stable_sort(result.rankings, std::ranges::greater{}, &RankedExperiment::objectiveScore);
    return result;
}

std::expected<DiscoveryStudy, ExperimentDesignerError> ExperimentDesigner::studyDiscovery(
    const ExperimentCandidate& candidate, const DiscoveryStudyOptions& options,
    const ExperimentDesignConstraints& constraints) {
    const auto ranked = rank({candidate}, constraints);
    if (!ranked) return std::unexpected(ranked.error());
    if (!std::isfinite(options.falsePositiveThreshold) || options.falsePositiveThreshold <= 0.0 ||
        options.falsePositiveThreshold >= 1.0 || !std::isfinite(options.targetPower) ||
        options.targetPower <= 0.0 || options.targetPower >= 1.0 ||
        !std::isfinite(options.relativeBackgroundStress) || options.relativeBackgroundStress < 0.0 ||
        options.relativeBackgroundStress > 1.0 ||
        !std::isfinite(options.targetControlRelativePrecision) ||
        options.targetControlRelativePrecision <= 0.0 || options.targetControlRelativePrecision >= 1.0) {
        return std::unexpected(ExperimentDesignerError::InvalidDiscoverySettings);
    }
    if (options.controlRegionBackgroundYieldPerEvent.has_value() != options.signalToControlBackgroundTransfer.has_value()) {
        return std::unexpected(ExperimentDesignerError::InvalidControlRegion);
    }
    if (!std::isfinite(options.relativeTransferUpperMargin) || options.relativeTransferUpperMargin < 0.0 ||
        (!options.signalToControlBackgroundTransfer && options.relativeTransferUpperMargin != 0.0)) {
        return std::unexpected(ExperimentDesignerError::InvalidTransferBound);
    }
    if (options.controlRegionBackgroundYieldPerEvent &&
        (!std::isfinite(*options.controlRegionBackgroundYieldPerEvent) ||
         *options.controlRegionBackgroundYieldPerEvent <= 0.0 ||
         *options.controlRegionBackgroundYieldPerEvent > MaximumYieldPerEvent ||
         !std::isfinite(*options.signalToControlBackgroundTransfer) ||
         *options.signalToControlBackgroundTransfer <= 0.0)) {
        return std::unexpected(ExperimentDesignerError::InvalidControlRegion);
    }
    if (candidate.expectedH1YieldPerEvent <= candidate.expectedH0YieldPerEvent) {
        return std::unexpected(ExperimentDesignerError::DiscoveryNeedsExcess);
    }
    DiscoveryStudy result{candidate, options, constraints.maximumEventCount.value_or(MaximumEventCount),
                          std::nullopt, std::nullopt, {}};
    auto events = candidate.eventCount;
    if (options.controlRegionBackgroundYieldPerEvent) {
        const double transferred = *options.controlRegionBackgroundYieldPerEvent *
            *options.signalToControlBackgroundTransfer;
        const double ratio = transferred / candidate.expectedH0YieldPerEvent;
        if (!std::isfinite(transferred) || !std::isfinite(ratio) || ratio <= 0.0) {
            return std::unexpected(ExperimentDesignerError::InvalidControlRegion);
        }
        if (!std::isfinite(*options.signalToControlBackgroundTransfer * (1.0 + options.relativeTransferUpperMargin))) {
            return std::unexpected(ExperimentDesignerError::InvalidTransferBound);
        }
        result.controlToSignalBackgroundRatio = ratio;
        const double requiredControlEvents = std::ceil(
            1.0 / (options.targetControlRelativePrecision * options.targetControlRelativePrecision));
        const double requiredIncidentEvents = std::ceil(requiredControlEvents /
            (candidate.angularAcceptance * *options.controlRegionBackgroundYieldPerEvent));
        if (!std::isfinite(requiredControlEvents) || !std::isfinite(requiredIncidentEvents)) {
            return std::unexpected(ExperimentDesignerError::InvalidControlRegion);
        }
        result.requiredIncidentEventsForControl = requiredIncidentEvents;
    }
    for (std::size_t i = 0; i < 5; ++i) {
        const double exposure = static_cast<double>(events) * candidate.angularAcceptance;
        const double background = exposure * candidate.expectedH0YieldPerEvent;
        const double signal = exposure * (candidate.expectedH1YieldPerEvent - candidate.expectedH0YieldPerEvent);
        const auto nominal = statistics::PoissonLikelihood::discoveryPower(background, signal, options.falsePositiveThreshold);
        if (!nominal) return std::unexpected(ExperimentDesignerError::PowerCalculationFailed);
        const auto falseAlarm = statistics::PoissonLikelihood::upperTailPValue(
            nominal->criticalCount, background * (1.0 + options.relativeBackgroundStress));
        const auto lowPower = statistics::PoissonLikelihood::upperTailPValue(
            nominal->criticalCount, background * (1.0 - options.relativeBackgroundStress) + signal);
        if (!falseAlarm || !lowPower) return std::unexpected(ExperimentDesignerError::PowerCalculationFailed);
        std::optional<double> expectedControlEvents;
        std::optional<double> controlStatisticalRelativePrecision;
        std::optional<statistics::OnOffPower> onOff;
        if (options.controlRegionBackgroundYieldPerEvent) {
            const double expected = exposure * *options.controlRegionBackgroundYieldPerEvent;
            if (!std::isfinite(expected) || expected <= 0.0) {
                return std::unexpected(ExperimentDesignerError::InvalidControlRegion);
            }
            expectedControlEvents = expected;
            controlStatisticalRelativePrecision = 1.0 / std::sqrt(expected);
            const double transfer = *options.signalToControlBackgroundTransfer;
            if (expected + expected * transfer + signal <= statistics::MaximumOnOffTotalMean) {
                const auto rates = statistics::onOffPower(expected, signal, transfer,
                    transfer * (1.0 + options.relativeTransferUpperMargin), options.falsePositiveThreshold);
                if (!rates) return std::unexpected(ExperimentDesignerError::PowerCalculationFailed);
                onOff = *rates;
            }
        }
        result.exposures.push_back({events, background, signal, *nominal, *falseAlarm, *lowPower,
                                    expectedControlEvents, controlStatisticalRelativePrecision, onOff});
        if (events > result.eventLimit / 2) break;
        events *= 2;
    }
    return result;
}

std::string ExperimentDesigner::discoveryReport(const DiscoveryStudy& study) {
    std::string text = std::format(
        "PROSPECTIVE DISCOVERY POWER - COMPUTED FROM USER INPUT, NOT EVIDENCE\n"
        "{} | {} | prediction basis: {}\n"
        "Beam {:.6g} MeV | resolution {:.6g} MeV | acceptance {:.6g} | H0/H1 yields per event {:.8g}/{:.8g}\n"
        "One prespecified Poisson excess count; fixed known background. Local alpha {:.8g}; target power {:.6g}; "
        "assumed background stress +/-{:.6g}%. Exposure cap {} incident events.\n"
        "At each exposure, reject H0 for count >= k. The nominal threshold k is held fixed for the stress tests. "
        "Only background changes; the signal prediction is held fixed.\n",
        study.candidate.isotope, study.candidate.transition, study.candidate.predictionBasis,
        study.candidate.beamEnergyMeV, study.candidate.detectorResolutionMeV, study.candidate.angularAcceptance,
        study.candidate.expectedH0YieldPerEvent, study.candidate.expectedH1YieldPerEvent,
        study.options.falsePositiveThreshold, study.options.targetPower, 100.0 * study.options.relativeBackgroundStress,
        study.eventLimit);
    if (study.options.controlRegionBackgroundYieldPerEvent) {
        text += std::format("Separate control-region planning: assumed background yield/event {:.8g}; "
            "signal/control transfer {:.8g}; transferred signal-region background prediction {:.8g}/event "
            "({:.6g}x the candidate H0 yield); target relative Poisson counting precision {:.6g}%; "
            "estimated incident events needed {:.8g}.\n"
            "The original k and nominal power still assume known H0 background. For the on/off comparison, "
            "the signal-region background is transfer times control mean, NOT substituted from candidate H0. "
            "A mismatch means the two calculations use different backgrounds.\n"
            "On/off: independent Poisson regions, no signal leakage. Conditional binomial excess test "
            "using upper transfer {:.8g} (+{:.6g}% hard bound, not a Gaussian error); false alarm and power "
            "summed at the nominal transfer. Not a mass scan.\n",
            *study.options.controlRegionBackgroundYieldPerEvent, *study.options.signalToControlBackgroundTransfer,
            *study.options.controlRegionBackgroundYieldPerEvent * *study.options.signalToControlBackgroundTransfer,
            *study.controlToSignalBackgroundRatio, 100.0 * study.options.targetControlRelativePrecision,
            *study.requiredIncidentEventsForControl, *study.options.signalToControlBackgroundTransfer *
                (1.0 + study.options.relativeTransferUpperMargin), 100.0 * study.options.relativeTransferUpperMargin);
        if (*study.requiredIncidentEventsForControl > static_cast<double>(study.eventLimit)) {
            text += "Target control precision is beyond the incident-event cap.\n";
        }
    } else {
        text += "No control-region rate supplied: background validation is NOT planned by this study.\n";
    }
    text += study.options.controlRegionBackgroundYieldPerEvent
        ? "events | b | s | k | nominal false alarm | nominal power | +stress false alarm | -stress power | control count | control rel. error | on/off false alarm | on/off power\n"
        : "events | b | s | k | nominal false alarm | nominal power | +stress false alarm | -stress power\n";
    for (const auto& point : study.exposures) {
        text += std::format("{} | {:.8g} | {:.8g} | {} | {:.8g} | {:.8g} | {:.8g} | {:.8g}",
            point.eventCount, point.expectedBackground, point.expectedSignal, point.nominal.criticalCount,
            point.nominal.falsePositiveRate, point.nominal.power, point.falsePositiveRateAtHighBackground,
            point.powerAtLowBackground);
        if (point.expectedControlEvents && point.controlStatisticalRelativePrecision) {
            text += std::format(" | {:.8g} | {:.8g}%",
                *point.expectedControlEvents, 100.0 * *point.controlStatisticalRelativePrecision);
            text += point.onOff ? std::format(" | {:.8g} | {:.8g}", point.onOff->falsePositiveRate, point.onOff->power)
                : std::format(" | N/A | N/A (expected total exceeds {:.0f})", statistics::MaximumOnOffTotalMean);
        }
        if (point.falsePositiveRateAtHighBackground > study.options.falsePositiveThreshold) {
            text += " | WARNING: stressed false alarm exceeds alpha";
        }
        text += '\n';
    }
    const auto reached = std::ranges::find_if(study.exposures, [&](const auto& point) {
        return point.nominal.power >= study.options.targetPower;
    });
    text += reached == study.exposures.end() ? "Target power NOT REACHED on the tested exposure grid.\n"
        : std::format("First tested exposure reaching nominal target power: {} incident events; not a minimum-exposure guarantee.\n",
                      reached->eventCount);
    if (study.options.controlRegionBackgroundYieldPerEvent) {
        const auto found = std::ranges::find_if(study.exposures, [&](const auto& point) {
            return point.onOff && point.onOff->power >= study.options.targetPower;
        });
        text += found == study.exposures.end() ? "No evaluated on/off exposure reached target power.\n" :
            std::format("First tested exposure reaching on/off target power: {} incident events.\n", found->eventCount);
    }
    return text +
        "The doubling grid is not exhaustive. Discrete count thresholds can make power non-monotonic. "
        "Do not repeatedly inspect accumulated data at these thresholds; choose the analysis and stopping rule before unblinding.\n"
        "No nuisance profiling, background-shape validation, efficiency uncertainty, mass scan or multiple-testing correction. "
        "Stress scenarios are not confidence intervals. More exposure cannot repair a wrong background model. "
        "A predicted detection probability is neither a measured significance nor the probability that X17 or a fifth force exists.\n";
}

} // namespace x17::optimization

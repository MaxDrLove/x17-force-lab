#include "pch.h"

#include "ExperimentDesignerPage.xaml.h"
#if __has_include("ExperimentDesignerPage.g.cpp")
#include "ExperimentDesignerPage.g.cpp"
#endif

#include "PageCommon.h"

#include <cmath>
#include <format>
#include <limits>
#include <optional>
#include <string>
#include <utility>

namespace mux = winrt::Microsoft::UI::Xaml;

namespace winrt::X17ForceLab::implementation {

namespace {

[[nodiscard]] std::optional<double> optionalNumber(double value) noexcept {
    return std::isnan(value) ? std::nullopt : std::optional<double>{value};
}

[[nodiscard]] std::string stringValue(const mux::Controls::TextBox& box) {
    return winrt::to_string(box.Text());
}

[[nodiscard]] std::string_view objectiveName(x17::optimization::SensitivityObjective objective) noexcept {
    switch (objective) {
    case x17::optimization::SensitivityObjective::Discovery: return "discovery (H1 expected)";
    case x17::optimization::SensitivityObjective::Exclusion: return "exclusion (H0 expected)";
    }
    return "unknown";
}

} // namespace

void ExperimentDesignerPage::OnNavigatedTo(
    const Microsoft::UI::Xaml::Navigation::NavigationEventArgs& args) {
    if (const auto* services = x17::views::shellServicesFrom(args.Parameter())) {
        Attach(*services);
    }
}

void ExperimentDesignerPage::Attach(const x17::views::ShellServices& services) {
    m_services = services;
    const auto& page = m_services.controller->navigation().descriptor(
        x17::controllers::PageId::ExperimentDesigner);
    x17::views::applyHeader(page, PageTitle(), PageSubtitle());
    RefreshCandidateList();
}

void ExperimentDesignerPage::ShowError(x17::optimization::ExperimentDesignerError error) {
    DesignerErrorInfoBar().Message(to_hstring(x17::optimization::describe(error)));
    DesignerErrorInfoBar().IsOpen(true);
    DesignerSummaryText().Text(L"No experiment-design result produced.");
    DesignerResultsText().Text(L"");
}

void ExperimentDesignerPage::RefreshCandidateList() {
    DiscoveryReportBox().Text(L"No discovery study has been run for this candidate set.");
    DiscoveryErrorInfoBar().IsOpen(false);
    CandidateList().Items().Clear();
    const auto candidates = m_services.controller->experimentDesigner().candidates();
    for (std::size_t index = 0; index < candidates.size(); ++index) {
        const auto& candidate = candidates[index];
        CandidateList().Items().Append(box_value(to_hstring(std::format(
            "{}. {} — {} | {:.6g} MeV | {} events",
            index + 1, candidate.isotope, candidate.transition,
            candidate.beamEnergyMeV, candidate.eventCount))));
    }
}

void ExperimentDesignerPage::AddCandidateButton_Click(
    const IInspectable&, const mux::RoutedEventArgs&) {
    const double eventCountValue = EventCountBox().Value();
    if (!std::isfinite(eventCountValue) || eventCountValue < 1.0 ||
        eventCountValue > static_cast<double>(x17::optimization::ExperimentDesigner::MaximumEventCount) ||
        std::floor(eventCountValue) != eventCountValue) {
        ShowError(x17::optimization::ExperimentDesignerError::InvalidEventCount);
        return;
    }

    x17::optimization::ExperimentCandidate candidate{
        .isotope = stringValue(IsotopeBox()),
        .transition = stringValue(TransitionBox()),
        .beamEnergyMeV = BeamEnergyBox().Value(),
        .detectorResolutionMeV = ResolutionBox().Value(),
        .angularAcceptance = AcceptanceBox().Value(),
        .eventCount = static_cast<std::uint64_t>(eventCountValue),
        .expectedH0YieldPerEvent = H0YieldBox().Value(),
        .expectedH1YieldPerEvent = H1YieldBox().Value(),
        .predictionBasis = stringValue(PredictionBasisBox())};
    const auto added = m_services.controller->experimentDesigner().addCandidate(std::move(candidate));
    if (!added) {
        ShowError(added.error());
        return;
    }

    DesignerErrorInfoBar().IsOpen(false);
    RefreshCandidateList();
    DesignerSummaryText().Text(to_hstring(std::format(
        "{} candidate(s) added. Rank them to compare the user-supplied predictions.",
        m_services.controller->experimentDesigner().candidates().size())));
    DesignerResultsText().Text(L"Candidate set changed; rank the current set to update results.");
}

void ExperimentDesignerPage::RemoveCandidateButton_Click(
    const IInspectable&, const mux::RoutedEventArgs&) {
    const auto selectedIndex = CandidateList().SelectedIndex();
    if (selectedIndex < 0 || !m_services.controller->experimentDesigner().removeCandidate(
        static_cast<std::size_t>(selectedIndex))) {
        ShowError(x17::optimization::ExperimentDesignerError::NoCandidateSelected);
        return;
    }
    DesignerErrorInfoBar().IsOpen(false);
    RefreshCandidateList();
    DesignerSummaryText().Text(to_hstring(std::format(
        "{} candidate(s) remain. Rank the current set to update results.",
        m_services.controller->experimentDesigner().candidates().size())));
    DesignerResultsText().Text(L"Candidate set changed; rank the current set to update results.");
}

void ExperimentDesignerPage::ClearCandidatesButton_Click(
    const IInspectable&, const mux::RoutedEventArgs&) {
    m_services.controller->experimentDesigner().clearCandidates();
    RefreshCandidateList();
    DesignerErrorInfoBar().IsOpen(false);
    DesignerSummaryText().Text(L"No candidate has been ranked.");
    DesignerResultsText().Text(L"Ranked results will appear here.");
}

std::expected<x17::optimization::ExperimentDesignConstraints, x17::optimization::ExperimentDesignerError>
ExperimentDesignerPage::ReadConstraints() {
    x17::optimization::ExperimentDesignConstraints constraints{
        .maximumBeamEnergyMeV = optionalNumber(MaximumBeamEnergyBox().Value()),
        .maximumDetectorResolutionMeV = optionalNumber(MaximumResolutionBox().Value()),
        .minimumAngularAcceptance = optionalNumber(MinimumAcceptanceBox().Value())};
    const double maximumEventCount = MaximumEventCountBox().Value();
    if (!std::isnan(maximumEventCount)) {
        if (!std::isfinite(maximumEventCount) || maximumEventCount < 1.0 ||
            maximumEventCount > static_cast<double>(
                x17::optimization::ExperimentDesigner::MaximumEventCount) ||
            std::floor(maximumEventCount) != maximumEventCount) {
            return std::unexpected(x17::optimization::ExperimentDesignerError::InvalidConstraint);
        }
        constraints.maximumEventCount = static_cast<std::uint64_t>(maximumEventCount);
    }
    return constraints;
}

void ExperimentDesignerPage::RankCandidatesButton_Click(
    const IInspectable&, const mux::RoutedEventArgs&) {
    const auto constraints = ReadConstraints();
    if (!constraints) {
        ShowError(constraints.error());
        return;
    }
    x17::optimization::SensitivityObjective objective{};
    switch (ObjectiveBox().SelectedIndex()) {
    case 0: objective = x17::optimization::SensitivityObjective::Discovery; break;
    case 1: objective = x17::optimization::SensitivityObjective::Exclusion; break;
    default:
        ShowError(x17::optimization::ExperimentDesignerError::UnknownObjective);
        return;
    }

    const auto result = m_services.controller->experimentDesigner().rank(
        *constraints, objective);
    if (!result) {
        ShowError(result.error());
        return;
    }
    DesignerErrorInfoBar().IsOpen(false);
    DesignerSummaryText().Text(to_hstring(std::format(
        "Best candidate: {} → {} | {} sensitivity = {:.6g} | {} ranked, {} rejected by constraints",
        result->rankings.front().candidate.isotope,
        result->rankings.front().candidate.transition,
        objectiveName(objective), result->rankings.front().objectiveScore,
        result->rankings.size(), result->constraintRejectedCount)));

    std::string details =
        "COMPUTED FROM USER INPUT — NOT EXPERIMENTAL DATA\n"
        "Poisson means = predicted yield per event × incident events × angular acceptance.\n";
    for (std::size_t index = 0; index < result->rankings.size(); ++index) {
        const auto& ranked = result->rankings[index];
        details += std::format(
            "\n{}. {} | {} | beam {:.6g} MeV | resolution {:.6g} MeV | acceptance {:.6g} | "
            "{} events\n"
            "   H0 mean {:.8g} | H1 mean {:.8g} | KL(H1||H0) {:.8g} | KL(H0||H1) {:.8g}\n"
            "   E_H1[log LR] {:.8g} | E_H0[log LR] {:.8g} | discovery Z_A {:.8g} | "
            "exclusion Z_A {:.8g}\n"
            "   Prediction basis: {}\n",
            index + 1, ranked.candidate.isotope, ranked.candidate.transition,
            ranked.candidate.beamEnergyMeV, ranked.candidate.detectorResolutionMeV,
            ranked.candidate.angularAcceptance, ranked.candidate.eventCount,
            ranked.expectedEventsH0, ranked.expectedEventsH1, ranked.klH1GivenH0,
            ranked.klH0GivenH1, ranked.expectedLogLikelihoodRatioUnderH1,
            ranked.expectedLogLikelihoodRatioUnderH0, ranked.expectedDiscoverySensitivity,
            ranked.expectedExclusionSensitivity, ranked.candidate.predictionBasis);
    }
    DesignerResultsText().Text(to_hstring(details));
}

void ExperimentDesignerPage::ShowDiscoveryError(x17::optimization::ExperimentDesignerError error) {
    const auto message = x17::optimization::describe(error);
    DiscoveryErrorInfoBar().Message(to_hstring(message));
    DiscoveryErrorInfoBar().IsOpen(true);
    DiscoveryReportBox().Text(L"");
    m_services.controller->logger().warning("experiment-design", std::string{message});
}

void ExperimentDesignerPage::StudyDiscoveryButton_Click(const IInspectable&, const mux::RoutedEventArgs&) {
    const auto index = CandidateList().SelectedIndex();
    if (index < 0) {
        ShowDiscoveryError(x17::optimization::ExperimentDesignerError::NoCandidateSelected);
        return;
    }
    const auto constraints = ReadConstraints();
    if (!constraints) {
        ShowDiscoveryError(constraints.error());
        return;
    }
    const auto result = m_services.controller->experimentDesigner().studyDiscovery(
        static_cast<std::size_t>(index),
        {.falsePositiveThreshold = DiscoveryAlphaBox().Value(),
         .targetPower = DiscoveryTargetPowerBox().Value(),
         .relativeBackgroundStress = DiscoveryStressBox().Value() / 100.0,
         .targetControlRelativePrecision = ControlPrecisionBox().Value(),
         .controlRegionBackgroundYieldPerEvent = optionalNumber(ControlYieldBox().Value()),
         .signalToControlBackgroundTransfer = optionalNumber(ControlTransferBox().Value()),
         .relativeTransferUpperMargin = TransferMarginBox().Value() / 100.0},
        *constraints);
    if (!result) {
        ShowDiscoveryError(result.error());
        return;
    }
    DiscoveryErrorInfoBar().IsOpen(false);
    DiscoveryReportBox().Text(to_hstring(x17::optimization::ExperimentDesigner::discoveryReport(*result)));
    m_services.controller->logger().info("experiment-design", "Completed prospective Poisson power study from user predictions; not evidence.");
}

} // namespace winrt::X17ForceLab::implementation

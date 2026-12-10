#include "controllers/NavigationController.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <ranges>
#include <string>

namespace x17::controllers {

namespace {

constexpr std::array<PageDescriptor, 13> kPages{{
    {PageId::Dashboard, "dashboard", "Dashboard", "Overview of the current hypothesis, simulations and fit status", "\uE80F", NavigationSection::Overview, 2, "home overview status summary"},
    {PageId::EventSimulator, "event-simulator", "Event Simulator", "Seeded decays, spin/polarization models and a parametric detector", "\uE768", NavigationSection::Simulation, 4, "monte carlo decay events isotropic phase space e+e- pair detector spin"},
    {PageId::X17Explorer, "x17-explorer", "X17 Explorer", "Hypothetical X17 parameters: mass, width, couplings, spin-parity", "\uE945", NavigationSection::Simulation, 3, "boson mass width coupling spin parity yukawa range"},
    {PageId::IpcStandardModel, "ipc-standard-model", "IPC / Standard Model", "Approximate parametric pair-mass spectrum for E0, E1 and M1 transitions", "\uE8F1", NavigationSection::Simulation, 6, "internal pair creation background approximate parametric e0 e1 m1"},
    {PageId::NuclearAtlas, "nuclear-atlas", "Nuclear Atlas", "Nuclear transitions loaded from versioned data files", "\uE909", NavigationSection::Simulation, 9, "isotope transition 8be 4he 12c 3he 3h 2h nucleus"},
    {PageId::FifthForce, "fifth-force", "Fifth Force", "Generic mediator models and Yukawa potentials", "\uE71B", NavigationSection::Simulation, 10, "mediator scalar pseudoscalar vector axial yukawa potential"},
    {PageId::ParameterSpace, "parameter-space", "Parameter Space", "1D / 2D scans of mass, width and couplings", "\uE81E", NavigationSection::Analysis, 8, "scan exclusion allowed disfavored contour"},
    {PageId::StatisticalAnalysis, "statistical-analysis", "Statistical Analysis", "Published-mass research, systematic uncertainties and calibrated peak-search tools", "\uE9D2", NavigationSection::Analysis, 7, "likelihood poisson log likelihood ratio local p-value chi-square pseudo-experiments false-positive power recursive research systematics published"},
    {PageId::ExperimentDesigner, "experiment-designer", "Experiment Designer", "Search for the most discriminating virtual experiment", "\uE90F", NavigationSection::Analysis, 11, "sensitivity design optimisation kl divergence"},
    {PageId::DataExplorer, "data-explorer", "Data Explorer", "Inspect published, imported and simulated records with provenance", "\uE8B7", NavigationSection::Data, 12, "dataset import json provenance records pagination"},
    {PageId::Results, "results", "Results", "Automatic scientific report of completed analyses", "\uE8A5", NavigationSection::Data, 12, "report export summary reproducibility"},
    {PageId::Settings, "settings", "Settings", "Appearance and application preferences", "\uE713", NavigationSection::Footer, 2, "theme dark light preferences"},
    {PageId::About, "about", "About", "Software information and scientific disclaimer", "\uE946", NavigationSection::Footer, 2, "version disclaimer license"},
}};

[[nodiscard]] std::string toLower(std::string_view s) {
    std::string out(s);
    std::ranges::transform(out, out.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return out;
}

} // namespace

std::span<const PageDescriptor> NavigationController::pages() const noexcept {
    return kPages;
}

const PageDescriptor& NavigationController::descriptor(PageId id) const noexcept {
    // kPages is ordered by PageId.
    return kPages[static_cast<std::size_t>(id)];
}

std::optional<PageId> NavigationController::findByTag(std::string_view tag) const noexcept {
    const auto it = std::ranges::find(kPages, tag, &PageDescriptor::tag);
    if (it == kPages.end()) {
        return std::nullopt;
    }
    return it->id;
}

std::vector<PageId> NavigationController::search(std::string_view query) const {
    std::vector<std::string> terms;
    for (auto word : std::views::split(query, ' ')) {
        std::string_view w(word.begin(), word.end());
        if (!w.empty()) {
            terms.push_back(toLower(w));
        }
    }
    std::vector<PageId> result;
    if (terms.empty()) {
        return result;
    }
    for (const auto& page : kPages) {
        const std::string haystack = toLower(page.title) + ' ' + toLower(page.subtitle) + ' ' + toLower(page.keywords);
        const bool all = std::ranges::all_of(terms, [&](const std::string& t) { return haystack.contains(t); });
        if (all) {
            result.push_back(page.id);
        }
    }
    return result;
}

std::string_view NavigationController::sectionName(NavigationSection section) noexcept {
    switch (section) {
    case NavigationSection::Overview: return "Overview";
    case NavigationSection::Simulation: return "Models & simulation";
    case NavigationSection::Analysis: return "Analysis";
    case NavigationSection::Data: return "Data & results";
    case NavigationSection::Footer: return "";
    }
    return "";
}

static_assert([] {
    for (std::size_t i = 0; i < kPages.size(); ++i) {
        if (static_cast<std::size_t>(kPages[i].id) != i) {
            return false;
        }
    }
    return true;
}(), "kPages must be ordered by PageId");

} // namespace x17::controllers

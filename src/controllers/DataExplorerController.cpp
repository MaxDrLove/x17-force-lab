#include "controllers/DataExplorerController.h"

#include "statistics/MassResearch.h"
#include "data/EvidenceCatalogue.h"

#include <algorithm>
#include <format>
#include <nlohmann/json.hpp>

namespace x17::controllers {

std::expected<DataPage, DataViewError> DataExplorerController::page(
    DataView view, std::size_t offset, const data::NuclearDataset* nuclear,
    const simulation::MonteCarloResult* simulation) {
    DataPage result;
    result.offset = offset;
    switch (view) {
    case DataView::PublishedMasses:
        result.title = "Published mass estimates (not raw events)";
        result.source = "Version-pinned publication abstracts; same collaboration; correlations unknown.";
        result.version = "2026-12-10";
        result.provenance = core::Provenance::PublishedParameter;
        result.columns = {"Record/version", "Nucleus", "Mass [MeV/c^2]", "Stat [MeV/c^2]", "Syst [MeV/c^2]", "Source"};
        result.totalRows = statistics::publishedMassMeasurements().size();
        break;
    case DataView::NuclearTransitions:
        result.title = nuclear ? nuclear->name : "No nuclear dataset loaded. Import one in Nuclear Atlas.";
        result.source = nuclear ? nuclear->source : "No source supplied.";
        result.version = nuclear ? nuclear->version : "Not provided";
        result.provenance = nuclear ? nuclear->provenance : core::Provenance::UserInput;
        result.columns = {"Isotope", "Z", "N", "Excitation [MeV]", "Uncertainty [MeV]", "Initial J^P", "Final J^P", "Type"};
        result.totalRows = nuclear ? nuclear->transitions.size() : 0;
        break;
    case DataView::SimulatedEvents:
        result.title = simulation ? "Generated events: truth and detector energies" : "No event payload. Run Event Simulator.";
        result.source = simulation ? std::format("SIMULATION; seed {}; {} of {} requested events; {}. Not experimental data.",
            simulation->randomSeed, simulation->completedEvents, simulation->requestedEvents,
            simulation->status == simulation::MonteCarloStatus::Completed ? "completed run" : "cancelled/partial run")
            : "Project files retain metadata, not event payloads.";
        result.version = "Session data";
        result.provenance = core::Provenance::SimulatedData;
        result.columns = {"Event", "Truth mass [MeV/c^2]", "Truth E- [MeV]", "Truth E+ [MeV]",
                          "Detector status", "Detector E- [MeV]", "Detector E+ [MeV]"};
        result.totalRows = simulation ? simulation->events.size() : 0;
        break;
    case DataView::EvidenceCatalogue:
        result.title = "Bundled evidence catalogue (not raw events; not exhaustive)";
        result.source = data::evidenceCatalogueScope();
        result.version = data::EvidenceCatalogueVersion;
        result.provenance = core::Provenance::Computed;
        result.columns = {"Record/version", "Provenance", "Published values, source and limitations"};
        result.totalRows = data::evidenceCatalogue().size();
        break;
    default: return std::unexpected(DataViewError::InvalidView);
    }
    if (offset > result.totalRows || (offset == result.totalRows && offset != 0)) {
        return std::unexpected(DataViewError::InvalidPage);
    }
    const auto end = offset + std::min(PageSize, result.totalRows - offset);
    for (std::size_t i = offset; i < end; ++i) {
        if (view == DataView::PublishedMasses) {
            const auto& value = statistics::publishedMassMeasurements()[i];
            result.rows.push_back({value.id, value.nucleus, std::format("{:.8g}", value.mass),
                std::format("{:.8g}", value.statistical), std::format("{:.8g}", value.systematic), value.source});
        } else if (view == DataView::NuclearTransitions) {
            const auto& value = nuclear->transitions[i];
            result.rows.push_back({value.isotope, std::to_string(value.protonNumber), std::to_string(value.neutronNumber),
                value.excitationEnergy ? std::format("{:.12g}", value.excitationEnergy->value()) : "Not provided",
                value.excitationEnergyUncertainty ? std::format("{:.12g}", value.excitationEnergyUncertainty->value()) : "Not provided",
                value.initialSpinParity.value_or("Not provided"), value.finalSpinParity.value_or("Not provided"),
                value.transitionType.value_or("Not provided")});
        } else if (view == DataView::EvidenceCatalogue) {
            const auto& record = data::evidenceCatalogue()[i];
            result.rows.push_back({record.id, std::string{core::label(record.provenance)}, data::evidenceRecordText(record)});
        } else {
            const auto& event = simulation->events[i];
            const auto mass = physics::pairInvariantMass(event.electron, event.positron);
            if (!mass || !event.electron.isFinite() || !event.positron.isFinite() ||
                (event.isReconstructed() && (!event.detectedElectron.isFinite() || !event.detectedPositron.isFinite()))) {
                return std::unexpected(DataViewError::InvalidEvent);
            }
            result.rows.push_back({std::to_string(event.eventIndex), std::format("{:.12g}", mass->value()),
                std::format("{:.12g}", event.electron.energy().value()), std::format("{:.12g}", event.positron.energy().value()),
                !event.hasDetectorResponse ? "Not applied" : event.isReconstructed() ? "Reconstructed" : "Rejected",
                event.isReconstructed() ? std::format("{:.12g}", event.detectedElectron.energy().value()) : "Not available",
                event.isReconstructed() ? std::format("{:.12g}", event.detectedPositron.energy().value()) : "Not available"});
        }
    }
    return result;
}

std::string DataExplorerController::text(const DataPage& page) {
    std::string result;
    const auto append = [&](const std::vector<std::string>& values) {
        for (std::size_t i = 0; i < values.size(); ++i) {
            if (i != 0) result += "\t";
            result += values[i];
        }
        result += "\n";
    };
    append(page.columns);
    for (const auto& row : page.rows) append(row);
    return result;
}

std::string DataExplorerController::json(const DataPage& page) {
    return nlohmann::json{{"formatVersion", "1.0"}, {"title", page.title}, {"source", page.source},
        {"version", page.version}, {"provenance", core::label(page.provenance)}, {"rowOffset", page.offset},
        {"totalRecords", page.totalRows}, {"exportedRecords", page.rows.size()},
        {"scope", "Displayed page only; values are strings and unavailable values are explicitly labelled."},
        {"columns", page.columns}, {"rows", page.rows}}.dump(2);
}

} // namespace x17::controllers

#pragma once

#include "data/NuclearAtlas.h"
#include "simulation/MonteCarloEngine.h"

#include <expected>
#include <string>
#include <vector>

namespace x17::controllers {

enum class DataView { PublishedMasses, NuclearTransitions, SimulatedEvents, EvidenceCatalogue };
enum class DataViewError { InvalidPage, InvalidView, InvalidEvent };
[[nodiscard]] constexpr const char* describe(DataViewError error) noexcept {
    switch (error) {
    case DataViewError::InvalidPage: return "The requested data page is outside the available records.";
    case DataViewError::InvalidView: return "Select a supported dataset view.";
    case DataViewError::InvalidEvent: return "An event contains invalid four-momenta; no data page was produced.";
    }
    return "Unknown data explorer error.";
}

struct DataPage {
    std::string title;
    std::string source;
    std::string version;
    core::Provenance provenance{core::Provenance::UserInput};
    std::size_t offset{};
    std::size_t totalRows{};
    std::vector<std::string> columns;
    std::vector<std::vector<std::string>> rows;
};

class DataExplorerController {
public:
    static constexpr std::size_t PageSize = 100;
    [[nodiscard]] static std::expected<DataPage, DataViewError> page(
        DataView view, std::size_t offset, const data::NuclearDataset* nuclear,
        const simulation::MonteCarloResult* simulation);
    [[nodiscard]] static std::string text(const DataPage& page);
    /// Exports only the displayed page, with its offset, total size and provenance.
    [[nodiscard]] static std::string json(const DataPage& page);
};

} // namespace x17::controllers

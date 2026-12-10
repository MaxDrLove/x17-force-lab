#pragma once

#include "models/Workspace.h"

#include <string>
#include <vector>

namespace x17::controllers {

/// Display-ready value: the text, its provenance label (always shown in the UI) and an optional note.
struct DisplayValue {
    std::string text;
    std::string provenance;
    std::string note;
};

struct HypothesisStatusRow {
    std::string hypothesis;
    std::string status;
    bool evaluated{false};
};

struct DashboardSnapshot {
    DisplayValue x17Mass;
    DisplayValue interactionRange;
    DisplayValue electronCoupling;
    DisplayValue neutronCoupling;
    DisplayValue protonCoupling;
    DisplayValue monteCarloEvents;
    DisplayValue fitStatus;
    std::string spinParity;
    std::vector<HypothesisStatusRow> hypotheses;
};

/// Converts the workspace model into dashboard display data. Never fabricates values:
/// anything not configured or not computed is reported as such.
class DashboardController {
public:
    explicit DashboardController(const models::Workspace& workspace) noexcept : workspace_(workspace) {}

    [[nodiscard]] DashboardSnapshot snapshot() const;

private:
    const models::Workspace& workspace_;
};

} // namespace x17::controllers

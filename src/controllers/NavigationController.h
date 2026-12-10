#pragma once

#include <optional>
#include <span>
#include <string_view>
#include <vector>

namespace x17::controllers {

enum class PageId {
    Dashboard,
    EventSimulator,
    X17Explorer,
    IpcStandardModel,
    NuclearAtlas,
    FifthForce,
    ParameterSpace,
    StatisticalAnalysis,
    ExperimentDesigner,
    DataExplorer,
    Results,
    Settings,
    About,
};

enum class NavigationSection {
    Overview,
    Simulation,
    Analysis,
    Data,
    Footer,
};

struct PageDescriptor {
    PageId id;
    std::string_view tag;          // stable identifier used by the view for routing
    std::string_view title;
    std::string_view subtitle;
    std::string_view glyph;        // Segoe Fluent Icons code point (UTF-8)
    NavigationSection section;
    int plannedPhase;              // development phase delivering the module's core features
    std::string_view keywords;     // additional search terms
};

/// Catalogue of application destinations and search over it. Pure C++ (no WinUI).
class NavigationController {
public:
    [[nodiscard]] std::span<const PageDescriptor> pages() const noexcept;
    [[nodiscard]] const PageDescriptor& descriptor(PageId id) const noexcept;
    [[nodiscard]] std::optional<PageId> findByTag(std::string_view tag) const noexcept;

    /// Case-insensitive search in titles, subtitles and keywords. Every whitespace-separated
    /// term must match. An empty query returns no result.
    [[nodiscard]] std::vector<PageId> search(std::string_view query) const;

    [[nodiscard]] static std::string_view sectionName(NavigationSection section) noexcept;
};

} // namespace x17::controllers

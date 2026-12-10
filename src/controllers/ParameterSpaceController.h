#pragma once

#include "optimization/ParameterSpaceExplorer.h"

#include <expected>
#include <span>

namespace x17::controllers {

/// Coordinates parameter scans for views; classifications stay unknown without supplied evidence.
class ParameterSpaceController {
public:
    [[nodiscard]] std::expected<optimization::ScanResult, optimization::ParameterSpaceError> scan(
        std::span<const optimization::ScanAxis> axes,
        const optimization::RegionEvaluator& evaluator = {}) const;
};

} // namespace x17::controllers

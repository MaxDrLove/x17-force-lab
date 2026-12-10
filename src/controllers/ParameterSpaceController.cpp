#include "controllers/ParameterSpaceController.h"

namespace x17::controllers {

std::expected<optimization::ScanResult, optimization::ParameterSpaceError>
ParameterSpaceController::scan(
    std::span<const optimization::ScanAxis> axes,
    const optimization::RegionEvaluator& evaluator) const {
    return optimization::ParameterSpaceExplorer::scan(axes, evaluator);
}

} // namespace x17::controllers

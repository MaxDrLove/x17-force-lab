#pragma once

#include "optimization/ExperimentDesigner.h"

#include <expected>
#include <cstddef>
#include <utility>
#include <vector>

namespace x17::controllers {

class ExperimentDesignerController {
public:
    [[nodiscard]] std::expected<void, optimization::ExperimentDesignerError> addCandidate(
        optimization::ExperimentCandidate candidate) {
        if (candidates_.size() >= optimization::ExperimentDesigner::MaximumCandidates) {
            return std::unexpected(optimization::ExperimentDesignerError::TooManyCandidates);
        }
        const auto validation = optimization::ExperimentDesigner::rank({candidate});
        if (!validation) {
            return std::unexpected(validation.error());
        }
        candidates_.push_back(std::move(candidate));
        return {};
    }

    [[nodiscard]] bool removeCandidate(std::size_t index) noexcept {
        if (index >= candidates_.size()) {
            return false;
        }
        candidates_.erase(candidates_.begin() + static_cast<std::ptrdiff_t>(index));
        return true;
    }

    void clearCandidates() noexcept { candidates_.clear(); }
    [[nodiscard]] const std::vector<optimization::ExperimentCandidate>& candidates() const noexcept {
        return candidates_;
    }

    [[nodiscard]] std::expected<void, optimization::ExperimentDesignerError> replaceCandidates(
        std::vector<optimization::ExperimentCandidate> candidates) {
        if (!candidates.empty()) {
            const auto validation = optimization::ExperimentDesigner::rank(candidates);
            if (!validation) {
                return std::unexpected(validation.error());
            }
        }
        candidates_ = std::move(candidates);
        return {};
    }

    [[nodiscard]] std::expected<optimization::ExperimentDesignResult,
        optimization::ExperimentDesignerError> rank(
            const optimization::ExperimentDesignConstraints& constraints = {},
            optimization::SensitivityObjective objective = optimization::SensitivityObjective::Discovery) const {
        return optimization::ExperimentDesigner::rank(
            std::vector<optimization::ExperimentCandidate>(candidates_.begin(), candidates_.end()),
            constraints, objective);
    }

    [[nodiscard]] std::expected<optimization::DiscoveryStudy, optimization::ExperimentDesignerError> studyDiscovery(
        std::size_t index, const optimization::DiscoveryStudyOptions& options,
        const optimization::ExperimentDesignConstraints& constraints = {}) const {
        if (index >= candidates_.size()) {
            return std::unexpected(optimization::ExperimentDesignerError::NoCandidateSelected);
        }
        return optimization::ExperimentDesigner::studyDiscovery(candidates_[index], options, constraints);
    }

private:
    std::vector<optimization::ExperimentCandidate> candidates_;
};

} // namespace x17::controllers

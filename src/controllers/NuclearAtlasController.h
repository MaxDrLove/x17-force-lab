#pragma once

#include "data/NuclearAtlas.h"

#include <expected>
#include <filesystem>
#include <optional>

namespace x17::controllers {

/// Loads user-supplied versioned nuclear datasets without bundling or inventing measurements.
class NuclearAtlasController {
public:
    [[nodiscard]] std::expected<void, data::NuclearAtlasError> loadFile(
        const std::filesystem::path& path);
    [[nodiscard]] const std::optional<data::NuclearDataset>& dataset() const noexcept { return dataset_; }
    [[nodiscard]] const std::optional<std::filesystem::path>& sourcePath() const noexcept { return sourcePath_; }
    void clear() noexcept { dataset_.reset(); sourcePath_.reset(); }

private:
    std::optional<data::NuclearDataset> dataset_;
    std::optional<std::filesystem::path> sourcePath_;
};

} // namespace x17::controllers

#include "controllers/NuclearAtlasController.h"

#include <utility>

namespace x17::controllers {

std::expected<void, data::NuclearAtlasError> NuclearAtlasController::loadFile(
    const std::filesystem::path& path) {
    auto loaded = data::NuclearAtlas::loadFile(path);
    if (!loaded) {
        dataset_.reset();
        sourcePath_.reset();
        return std::unexpected(loaded.error());
    }
    dataset_ = std::move(*loaded);
    sourcePath_ = path;
    return {};
}

} // namespace x17::controllers

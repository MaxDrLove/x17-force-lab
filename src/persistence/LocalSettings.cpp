#include "persistence/LocalSettings.h"

#include <Windows.h>

#include <filesystem>
#include <fstream>
#include <string_view>

namespace x17::persistence {

namespace {

[[nodiscard]] std::expected<std::filesystem::path, std::string> settingsPath() {
    const auto required = GetEnvironmentVariableW(L"LOCALAPPDATA", nullptr, 0);
    if (required == 0) {
        return std::unexpected("The LOCALAPPDATA environment variable is unavailable.");
    }

    std::wstring localAppData(required, L'\0');
    const auto length = GetEnvironmentVariableW(
        L"LOCALAPPDATA", localAppData.data(), static_cast<DWORD>(localAppData.size()));
    if (length == 0 || length >= localAppData.size()) {
        return std::unexpected("The LOCALAPPDATA path could not be read.");
    }
    localAppData.resize(length);
    return std::filesystem::path{localAppData} / L"X17ForceLab" / L"settings.ini";
}

[[nodiscard]] std::optional<models::ThemePreference> parseTheme(int value) noexcept {
    switch (value) {
    case 0: return models::ThemePreference::System;
    case 1: return models::ThemePreference::Light;
    case 2: return models::ThemePreference::Dark;
    default: return std::nullopt;
    }
}

} // namespace

std::expected<std::optional<models::ThemePreference>, std::string> loadThemePreference() {
    const auto path = settingsPath();
    if (!path) return std::unexpected(path.error());

    std::error_code fileError;
    if (!std::filesystem::exists(*path, fileError)) {
        if (fileError) return std::unexpected("The saved settings file could not be checked.");
        return std::optional<models::ThemePreference>{};
    }

    std::ifstream input(*path);
    if (!input) return std::unexpected("The saved settings file could not be opened.");
    int value = -1;
    std::string extra;
    if (!(input >> value) || (input >> extra)) {
        return std::unexpected("The saved theme preference is malformed.");
    }
    const auto theme = parseTheme(value);
    if (!theme) return std::unexpected("The saved theme preference is out of range.");
    return theme;
}

std::expected<void, std::string> saveThemePreference(models::ThemePreference theme) {
    const auto path = settingsPath();
    if (!path) return std::unexpected(path.error());
    const auto value = [&] {
        switch (theme) {
        case models::ThemePreference::System: return 0;
        case models::ThemePreference::Light: return 1;
        case models::ThemePreference::Dark: return 2;
        }
        return -1;
    }();
    if (value < 0) return std::unexpected("The selected theme preference is invalid.");

    std::error_code directoryError;
    std::filesystem::create_directories(path->parent_path(), directoryError);
    if (directoryError) {
        return std::unexpected("The local settings directory could not be created.");
    }

    auto temporaryPath = *path;
    temporaryPath += L".tmp";
    {
        std::ofstream output(temporaryPath, std::ios::trunc);
        if (!output || !(output << value << '\n') || !output.flush()) {
            return std::unexpected("The theme preference could not be written.");
        }
    }
    if (!MoveFileExW(temporaryPath.c_str(), path->c_str(),
            MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        return std::unexpected("The theme preference could not be saved.");
    }
    return {};
}

} // namespace x17::persistence

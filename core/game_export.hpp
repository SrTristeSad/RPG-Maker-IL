#pragma once
#include "project_io.hpp"
#include <cstddef>
#include <filesystem>
#include <string_view>

namespace il {
inline constexpr std::string_view runtimeTemplateVersion="RPG-Maker-IL Windows runtime template 1\n";
inline constexpr const char* exportedExecutable="Game.exe";
inline constexpr const char* exportedProject="game.ilproject";
inline constexpr const char* exportedTemplateMarker="template-version.txt";
inline constexpr const char* exportedSaveFolder="saves";

struct GameExportResult {
    std::size_t runtimeFiles=0,artLicenseFiles=0;
};

// Export an editable snapshot into a *new* portable Windows game directory.
// The runtime template must come from the matching Windows staged build.
// The parent must exist. No existing game or project files are overwritten.
GameExportResult exportWindowsGame(const ProjectDocument&,const std::filesystem::path& runtimeTemplate,
                                   const std::filesystem::path& destination);
std::filesystem::path exportedSavePath(const std::filesystem::path& gameDirectory,std::size_t slot);
}

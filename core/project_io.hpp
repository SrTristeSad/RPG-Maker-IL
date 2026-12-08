#pragma once
#include "project.hpp"
#include "map_grid.hpp"
#include "tileset.hpp"
#include "tile_properties.hpp"
#include <filesystem>
#include <string>
#include <string_view>

namespace il {
// Foundation format: a project and its initial map in one versioned document.
struct ProjectDocument {
    Project project;
    MapGrid map;
    TilesetSheets sheets{};
    TileProperties properties{};
};
std::string encodeProject(const ProjectDocument& document);
ProjectDocument decodeProject(std::string_view json);
ProjectDocument loadProject(const std::filesystem::path& path);
// Write to a temporary sibling directory, then replace the destination.
// Throws on failure. No crash-durable fsync guarantee.
void saveProject(const std::filesystem::path& path, const ProjectDocument& document);
}

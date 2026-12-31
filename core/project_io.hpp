#pragma once
#include "project.hpp"
#include "map_grid.hpp"
#include "tileset.hpp"
#include "tile_properties.hpp"
#include "map_catalog.hpp"
#include "player.hpp"
#include "events.hpp"
#include "database.hpp"
#include "encounters.hpp"
#include "audio.hpp"
#include "vehicles.hpp"
#include "map_tilesets.hpp"
#include "asset_library.hpp"
#include <map>
#include <optional>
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
    std::string initialMapName="MAP001";
    std::vector<MapRecord> maps{};
    MapId nextMapId=2;
    std::optional<PlayerStart> playerStart{};
    std::string characterPng{};
    std::vector<MapEvent> events{};
    CommonEvents commonEvents{};
    Database database{};
    std::optional<std::vector<RecordId>> startingParty{};
    std::vector<EncounterTable> encounters{};
    AudioLibrary audio{};
    PictureLibrary pictures{};
    std::vector<VehicleDefinition> vehicles{};
    std::vector<ArtCredit> artCredits{};
    std::vector<TilesetProfile> tilesetProfiles{};
    std::map<MapId,TilesetId> mapTilesets{};
};
void validateRpgReferences(const ProjectDocument& document);
std::vector<RecordId> initialParty(const ProjectDocument& document);
std::vector<MapInfo> mapInfos(const ProjectDocument& document);
std::string encodeProject(const ProjectDocument& document);
ProjectDocument decodeProject(std::string_view json);
ProjectDocument loadProject(const std::filesystem::path& path);
// Write to a temporary sibling directory, then replace the destination.
// Throws on failure. No crash-durable fsync guarantee.
void saveProject(const std::filesystem::path& path, const ProjectDocument& document);
}


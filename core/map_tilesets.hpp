#pragma once
#include "map_catalog.hpp"
#include "tileset.hpp"
#include "tile_properties.hpp"
#include <cstdint>
#include <string>
#include <vector>

namespace il {
struct ProjectDocument;
using TilesetId=std::uint32_t;
constexpr TilesetId defaultTilesetId=0,maxTilesetId=999;
constexpr std::size_t maxTilesetProfiles=16,maxProjectTilesetBytes=8*1024*1024;
struct TilesetProfile {
    TilesetId id=0;
    std::string name;
    TilesetSheets sheets{};
    TileProperties properties{};
};
TilesetId mapTilesetId(const ProjectDocument&,MapId);
std::string tilesetName(const ProjectDocument&,TilesetId);
const TilesetSheets& tilesetSheets(const ProjectDocument&,TilesetId);
TilesetSheets& tilesetSheets(ProjectDocument&,TilesetId);
const TileProperties& tilesetProperties(const ProjectDocument&,TilesetId);
TileProperties& tilesetProperties(ProjectDocument&,TilesetId);
const TilesetSheets& mapSheets(const ProjectDocument&,MapId);
const TileProperties& mapProperties(const ProjectDocument&,MapId);
TileProperties& mapProperties(ProjectDocument&,MapId);
void validateMapTilesets(const ProjectDocument&);
TilesetId createTilesetProfile(ProjectDocument&,std::string name,bool copy=false,TilesetId source=defaultTilesetId);
void renameTilesetProfile(ProjectDocument&,TilesetId,std::string name);
void assignMapTileset(ProjectDocument&,MapId,TilesetId);
void removeTilesetProfile(ProjectDocument&,TilesetId);
}

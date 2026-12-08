#pragma once
#include "map_grid.hpp"
#include <cstdint>
#include <string>
#include <vector>

namespace il {
using MapId=std::uint32_t;
constexpr MapId initialMapId=1;
constexpr MapId maxMapId=999999;
constexpr std::size_t maxMapCount=128;
constexpr std::size_t maxProjectCells=262144;
struct MapRecord {
    MapId id,parent;
    std::string name;
    MapGrid grid;
};
struct MapInfo {
    MapId id,parent;
    std::string name;
    int width,height;
};
void validateMapCatalog(const std::vector<MapInfo>& maps,MapId nextId);
MapGrid resizeMap(const MapGrid& source,int width,int height);
}

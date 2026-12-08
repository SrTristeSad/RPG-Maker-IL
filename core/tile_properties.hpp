#pragma once
#include "map_grid.hpp"
#include <cstdint>
#include <map>

namespace il {
using TileFlags=std::uint16_t;
enum class Direction { Down, Left, Right, Up };
constexpr TileFlags blockDown=1,blockLeft=2,blockRight=4,blockUp=8;
constexpr TileFlags blockAll=15,aboveCharacter=16,ladderFlag=32,bushFlag=64,
                    counterFlag=128,damageFlag=256;
constexpr TileFlags terrainMask=0x7000,validTileFlags=0x71ff;
constexpr std::size_t maxTileProperties=8192;
TileFlags directionBit(Direction d) noexcept;
bool validProperties(TileId id,TileFlags flags) noexcept;
class TileProperties {
public:
    TileFlags flags(TileId id) const noexcept;
    void set(TileId id,TileFlags flags);
    const std::map<TileId,TileFlags>& entries() const noexcept {return entries_;}
private:
    std::map<TileId,TileFlags> entries_;
};
// Test the first nonempty, non-star tile, from the top layer down.
bool tilePassable(const MapGrid& map,const TileProperties& properties,int x,int y,Direction d);
bool canStep(const MapGrid& map,const TileProperties& properties,int x,int y,Direction d);
bool hasTileAttribute(const MapGrid& map,const TileProperties& properties,int x,int y,TileFlags attribute);
int terrainTag(const MapGrid& map,const TileProperties& properties,int x,int y);
}

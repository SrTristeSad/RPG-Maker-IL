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
// Three previously unused bits encode an explicit navigation surface.
enum class Navigation : TileFlags { Legacy=0, Dry=1, Shallow=2, Deep=3, Waterfall=4, NoLanding=5 };
constexpr TileFlags navigationMask=0x0e00,terrainMask=0x7000,validTileFlags=0x7fff;
constexpr TileFlags navigationFlags(Navigation n) noexcept {return static_cast<TileFlags>(static_cast<TileFlags>(n)<<9);}
constexpr Navigation navigationType(TileFlags flags) noexcept {return static_cast<Navigation>((flags&navigationMask)>>9);}
bool waterSurface(Navigation n) noexcept;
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
// First nonempty, non-star surface, shared by foot and vessel collision.
// Legacy surface derives shallow/deep from terrain tags 1/2 of that tile.
Navigation navigationSurface(const MapGrid&,const TileProperties&,int x,int y);
// Test the first nonempty, non-star tile, from the top layer down.
bool tilePassable(const MapGrid& map,const TileProperties& properties,int x,int y,Direction d);
bool canStep(const MapGrid& map,const TileProperties& properties,int x,int y,Direction d);
bool hasTileAttribute(const MapGrid& map,const TileProperties& properties,int x,int y,TileFlags attribute);
int terrainTag(const MapGrid& map,const TileProperties& properties,int x,int y);
}


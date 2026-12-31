#pragma once
#include "map_grid.hpp"
#include <array>
#include <cstdint>
namespace il {
enum Neighbor : std::uint8_t {
    North=1, East=2, South=4, West=8,
    NorthEast=16, SouthEast=32, SouthWest=64, NorthWest=128
};
// Diagonals count only when both adjacent cardinal neighbors connect.
std::uint8_t normalizeFloorMask(std::uint8_t mask) noexcept;
// Ordered N,E,S,W,NE,SE,SW,NW; zero means absent.
std::uint8_t floorMaskFrom(TileId center,const std::array<TileId,8>& neighbors) noexcept;
constexpr std::array<int,8> neighborDx{0,1,0,-1,1,1,-1,-1};
constexpr std::array<int,8> neighborDy{-1,0,1,0,-1,1,1,-1};
std::uint8_t floorMask(const MapGrid& map,int x,int y,int layer);
enum class CornerShape { Interior, Concave, HorizontalEdge, VerticalEdge, Convex };
struct FloorQuarter {
    CornerShape shape;
    int sourceX,sourceY; // 24 px quarter coordinates in a 96 x 144 block.
};
// Order: top-left, top-right, bottom-left, bottom-right.
std::array<FloorQuarter,4> floorQuarters(std::uint8_t mask) noexcept;
constexpr TileId a2TileBase=4096;
constexpr int a2TileCount=32;
bool isA2Tile(TileId id) noexcept;
constexpr TileId a1TileBase=4160;
constexpr int a1TileCount=16;
bool isA1Tile(TileId id) noexcept;
bool isWaterfall(TileId id) noexcept;
constexpr TileId a3TileBase=4224,a4TileBase=4288;
constexpr int a3TileCount=32,a4TileCount=48;
bool isA3Tile(TileId id) noexcept;
bool isA4Tile(TileId id) noexcept;
bool isAutotile(TileId id) noexcept;
struct PixelRect { int x,y,width,height; };
// Full block bounds, including every animation frame; used by sparse palettes.
PixelRect autotileBlockBounds(TileId id);
// Compute 4 source rectangles from one standard 768 x 576 A2 sheet.
std::array<PixelRect,4> a2SourceRects(TileId id,std::uint8_t mask);
std::array<PixelRect,4> a3SourceRects(TileId id,std::uint8_t mask);
std::array<PixelRect,4> a4SourceRects(TileId id,std::uint8_t mask);
// Tick is a nonnegative animation counter, not a saved tile variant.
std::array<PixelRect,4> a1SourceRects(TileId id,std::uint8_t mask,std::uint32_t tick);
}


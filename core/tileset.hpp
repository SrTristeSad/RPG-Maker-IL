#pragma once
#include "map_grid.hpp"
#include <array>
#include <cstddef>
#include <string>
#include <string_view>

namespace il {
using TilesetSheets = std::array<std::string,9>; // B, C, D, E, A2, A1, A3, A4, A5.
constexpr std::size_t a2SheetSlot=4;
constexpr std::size_t a1SheetSlot=5;
constexpr std::size_t a3SheetSlot=6,a4SheetSlot=7,a5SheetSlot=8;
constexpr TileId a5TileBase=4352;
constexpr int a5TileCount=128;
constexpr bool isA5Tile(TileId id) noexcept {return id>=a5TileBase && id<a5TileBase+a5TileCount;}
constexpr std::size_t maxTilesetBytes = 2 * 1024 * 1024;
constexpr int tilesetTileSize = 48;
constexpr int tilesetMaxSide = 768;
constexpr TileId importedTileBase = 1024;
constexpr TileId importedTilesPerSheet = 256;
struct SheetSize { int width; int height; };
// Bounded PNG header inspection, without tile-size restrictions.
SheetSize pngImageSize(std::string_view png);
SheetSize pngSheetSize(std::string_view png);
void validateSheets(const TilesetSheets& sheets);
}

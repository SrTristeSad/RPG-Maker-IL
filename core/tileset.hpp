#pragma once
#include "map_grid.hpp"
#include <array>
#include <cstddef>
#include <string>
#include <string_view>

namespace il {
using TilesetSheets = std::array<std::string,6>; // B, C, D, E, A2, A1; raw PNG bytes.
constexpr std::size_t a2SheetSlot=4;
constexpr std::size_t a1SheetSlot=5;
constexpr std::size_t maxTilesetBytes = 2 * 1024 * 1024;
constexpr int tilesetTileSize = 48;
constexpr int tilesetMaxSide = 768;
constexpr TileId importedTileBase = 1024;
constexpr TileId importedTilesPerSheet = 256;
struct SheetSize { int width; int height; };
SheetSize pngSheetSize(std::string_view png);
void validateSheets(const TilesetSheets& sheets);
}

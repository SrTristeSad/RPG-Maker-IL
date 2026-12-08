#include "map_grid.hpp"
#include <stdexcept>
namespace il {
MapGrid::MapGrid(int width, int height) : width_(width), height_(height) {
    if (width < 1 || height < 1 || width > maxDimension || height > maxDimension)
        throw std::invalid_argument("Invalid map dimensions");
    tiles_.resize(static_cast<std::size_t>(width) * height * layerCount, emptyTile);
}
bool MapGrid::contains(int x, int y, int layer) const noexcept {
    return x >= 0 && x < width_ && y >= 0 && y < height_ && layer >= 0 && layer < layerCount;
}
std::size_t MapGrid::index(int x, int y, int layer) const {
    if (!contains(x, y, layer)) throw std::out_of_range("Map tile outside bounds");
    return (static_cast<std::size_t>(layer) * height_ + y) * width_ + x;
}
TileId MapGrid::tile(int x, int y, int layer) const { return tiles_.at(index(x,y,layer)); }
void MapGrid::setTile(int x, int y, int layer, TileId value) { tiles_.at(index(x,y,layer)) = value; }
}

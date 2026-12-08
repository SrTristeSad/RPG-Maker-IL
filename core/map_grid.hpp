#pragma once
#include <cstddef>
#include <cstdint>
#include <vector>
namespace il {
using TileId = std::uint32_t;
class MapGrid {
public:
    static constexpr int layerCount = 4;
    static constexpr int maxDimension = 256;
    static constexpr TileId emptyTile = 0;
    MapGrid(int width, int height);
    int width() const noexcept { return width_; }
    int height() const noexcept { return height_; }
    bool contains(int x, int y, int layer) const noexcept;
    TileId tile(int x, int y, int layer) const;
    void setTile(int x, int y, int layer, TileId value);
private:
    std::size_t index(int x, int y, int layer) const;
    int width_, height_;
    std::vector<TileId> tiles_;
};
}

#pragma once
#include <cstddef>
#include <cstdint>
#include <vector>
namespace il {
using TileId = std::uint32_t;
class MapGrid {
public:
    static constexpr int layerCount = 4;
    static constexpr int regionChannel=4,shadowChannel=5;
    static constexpr TileId autoShadow=16;
    static constexpr int maxDimension = 256;
    static constexpr TileId emptyTile = 0;
    MapGrid(int width, int height);
    int width() const noexcept { return width_; }
    int height() const noexcept { return height_; }
    bool contains(int x, int y, int layer) const noexcept;
    TileId tile(int x, int y, int layer) const;
    void setTile(int x, int y, int layer, TileId value);
    // Metadata channels never count as graphical tile layers.
    bool containsChannel(int x,int y,int channel) const noexcept;
    TileId channel(int x,int y,int channel) const;
    void setChannel(int x,int y,int channel,TileId value);
    static bool validChannelValue(int channel,TileId value) noexcept;
    TileId region(int x,int y) const { return channel(x,y,regionChannel); }
    TileId shadowOverride(int x,int y) const { return channel(x,y,shadowChannel); }
private:
    std::size_t index(int x, int y, int layer) const;
    int width_, height_;
    std::vector<TileId> tiles_;
    std::vector<std::uint8_t> regions_,shadows_;
};
}

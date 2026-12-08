#include "map_grid.hpp"
#include <stdexcept>
namespace il {
MapGrid::MapGrid(int width, int height) : width_(width), height_(height) {
    if (width < 1 || height < 1 || width > maxDimension || height > maxDimension)
        throw std::invalid_argument("Invalid map dimensions");
    tiles_.resize(static_cast<std::size_t>(width) * height * layerCount, emptyTile);
    regions_.resize(static_cast<std::size_t>(width)*height,0);
    shadows_.resize(regions_.size(),static_cast<std::uint8_t>(autoShadow));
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
bool MapGrid::containsChannel(int x,int y,int channel) const noexcept {
    return channel>=0 && channel<=shadowChannel && contains(x,y,0);
}
bool MapGrid::validChannelValue(int channel,TileId value) noexcept {
    return (channel>=0 && channel<layerCount) ||
           (channel==regionChannel && value<=255) ||
           (channel==shadowChannel && value<=autoShadow);
}
TileId MapGrid::channel(int x,int y,int channel) const {
    if (!containsChannel(x,y,channel)) throw std::out_of_range("Invalid map channel");
    if (channel<layerCount) return tile(x,y,channel);
    const auto i=index(x,y,0);
    return channel==regionChannel?regions_[i]:shadows_[i];
}
void MapGrid::setChannel(int x,int y,int channel,TileId value) {
    if (!containsChannel(x,y,channel)) throw std::out_of_range("Invalid map channel");
    if (!validChannelValue(channel,value)) throw std::invalid_argument("Invalid metadata value");
    if (channel<layerCount) {setTile(x,y,channel,value);return;}
    const auto i=index(x,y,0);
    (channel==regionChannel?regions_:shadows_)[i]=static_cast<std::uint8_t>(value);
}
}

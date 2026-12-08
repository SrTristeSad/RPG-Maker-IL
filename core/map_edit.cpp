#include "map_edit.hpp"
#include "tileset.hpp"
#include "autotile.hpp"
#include <algorithm>
#include <cstdint>
#include <map>
#include <stdexcept>
#include <tuple>
#include <utility>

namespace il {
namespace {
int checkedLayer(int layer) { return layer==automaticLayer ? 0 : layer; }
TileId floodTarget(const MapGrid& grid,int x,int y,int layer,TileId brush) {
    if (layer!=automaticLayer) return grid.channel(x,y,layer);
    if (isGroundTile(brush)) return grid.tile(x,y,0);
    const auto upper=grid.tile(x,y,3);
    return upper ? upper : grid.tile(x,y,2);
}
}
bool isGroundTile(TileId tile) noexcept {
    // Current A placeholder IDs; imported B-E and other existing IDs are upper.
    return (tile>=1 && tile<=24) || isA2Tile(tile) || isA1Tile(tile) || isA3Tile(tile) || isA4Tile(tile) || isA5Tile(tile);
}
TileStack readTileStack(const MapGrid& map,int x,int y) {
    TileStack stack{};
    for (int z=0;z<MapGrid::layerCount;++z) stack[z]=map.tile(x,y,z);
    return stack;
}
TileId automaticShadow(TileId ground,TileId west,TileId northwest) noexcept {
    const auto wall=[](TileId id){return isA3Tile(id)||isA4Tile(id);};
    return (isA2Tile(ground)||isA5Tile(ground)) && wall(west) && wall(northwest) ? 5u : 0u;
}
TileId effectiveShadow(const MapGrid& map,int x,int y) {
    const auto manual=map.shadowOverride(x,y);
    if (manual!=MapGrid::autoShadow) return manual;
    if (x==0 || y==0) return 0;
    return automaticShadow(map.tile(x,y,0),map.tile(x-1,y,0),map.tile(x-1,y-1,0));
}
TileStack automaticPlacement(TileStack before,TileId tile) noexcept {
    if (isGroundTile(tile)) { before[0]=tile; before[1]=0; }
    else if (!tile) { before[2]=0; before[3]=0; }
    else if (before[3]==tile) { /* repeated top tile is a no-op */ }
    else if (!before[2] && !before[3]) { before[2]=tile; }
    else if (!before[2]) { before[2]=before[3]; before[3]=tile; }
    else if (!before[3]) { if (before[2]!=tile) before[3]=tile; }
    else { before[2]=before[3]; before[3]=tile; }
    return before;
}
bool ellipseContains(int x,int y,int x1,int y1,int x2,int y2) noexcept {
    if (x1>x2) std::swap(x1,x2);
    if (y1>y2) std::swap(y1,y2);
    if (x<x1 || x>x2 || y<y1 || y>y2) return false;
    const auto w=static_cast<std::int64_t>(x2)-x1+1;
    const auto h=static_cast<std::int64_t>(y2)-y1+1;
    if (w>MapGrid::maxDimension || h>MapGrid::maxDimension) return false;
    const auto dx=2*(static_cast<std::int64_t>(x)-x1)+1-w;
    const auto dy=2*(static_cast<std::int64_t>(y)-y1)+1-h;
    return dx*dx*h*h + dy*dy*w*w <= w*w*h*h;
}
TileBrush::TileBrush(TileId tile):tiles_{tile} {}
TileBrush::TileBrush(int width,int height,std::vector<TileId> tiles)
    :width_(width),height_(height),tiles_(std::move(tiles)) {
    if (width<1 || height<1 || width>16 || height>16 ||
        tiles_.size()!=static_cast<std::size_t>(width)*height)
        throw std::invalid_argument("Invalid brush dimensions");
}
TileId TileBrush::at(int x,int y) const {
    if (x<0 || x>=width_ || y<0 || y>=height_) throw std::out_of_range("Invalid brush coordinate");
    return tiles_[static_cast<std::size_t>(y)*width_+x];
}
TileId TileBrush::repeated(int x,int y) const {
    return at((x%width_+width_)%width_,(y%height_+height_)%height_);
}
std::vector<TileEdit> TileBrush::stamp(const MapGrid& map,int x,int y,int layer) const {
    if (!map.containsChannel(x,y,checkedLayer(layer))) throw std::out_of_range("Invalid stamp origin");
    std::vector<TileEdit> edits;
    edits.reserve(tiles_.size());
    for (int dy=0;dy<height_;++dy) for (int dx=0;dx<width_;++dx)
        if (map.containsChannel(x+dx,y+dy,checkedLayer(layer))) edits.push_back({x+dx,y+dy,layer,at(dx,dy)});
    return edits;
}

MapEdit::MapEdit(MapGrid grid, std::size_t historyLimit)
    : grid_(std::move(grid)), limit_(historyLimit) {
    if (limit_ == 0 || limit_ > 1024)
        throw std::invalid_argument("Invalid history limit");
    undo_.reserve(limit_);
    redo_.reserve(limit_);
}

bool MapEdit::apply(const std::vector<TileEdit>& edits) {
    // Validate all coordinates first; apply one automatic placement per cell.
    std::map<std::pair<int,int>,TileId> automatic;
    std::map<std::tuple<int,int,int>,TileId> unique;
    for (const auto& e : edits) {
        if (!grid_.containsChannel(e.x,e.y,checkedLayer(e.layer)))
            throw std::out_of_range("Invalid edit coordinate");
        if (!MapGrid::validChannelValue(checkedLayer(e.layer),e.value))
            throw std::invalid_argument("Invalid metadata edit");
        if (e.layer==automaticLayer) automatic[{e.x,e.y}]=e.value;
        else unique[{e.x,e.y,e.layer}]=e.value;
    }
    if (!automatic.empty() && !unique.empty())
        throw std::invalid_argument("Cannot mix automatic and manual edits in one batch");
    for (const auto& entry:automatic) {
        const auto [x,y]=entry.first;
        const auto after=automaticPlacement(readTileStack(grid_,x,y),entry.second);
        for (int z=0;z<MapGrid::layerCount;++z) unique[{x,y,z}]=after[z];
    }
    Batch batch;
    batch.reserve(unique.size());
    for (const auto& entry : unique) {
        const auto [x,y,z] = entry.first;
        const auto before = grid_.channel(x,y,z);
        if (before != entry.second)
            batch.push_back({{x,y,z,entry.second},before});
    }
    if (batch.empty()) return false;
    if (undo_.size() == limit_) undo_.erase(undo_.begin());
    undo_.push_back(std::move(batch));
    redo_.clear();
    replay(undo_.back(),true);
    return true;
}

void MapEdit::replay(const Batch& batch, bool forward) {
    for (const auto& c : batch)
        grid_.setChannel(c.edit.x,c.edit.y,c.edit.layer,forward ? c.edit.value : c.before);
}

bool MapEdit::undo() {
    if (!canUndo()) return false;
    replay(undo_.back(),false);
    redo_.push_back(std::move(undo_.back()));
    undo_.pop_back();
    return true;
}

bool MapEdit::redo() {
    if (!canRedo()) return false;
    replay(redo_.back(),true);
    undo_.push_back(std::move(redo_.back()));
    redo_.pop_back();
    return true;
}

bool MapEdit::rectangle(int x1,int y1,int x2,int y2,int layer,TileId value) {
    return rectangle(x1,y1,x2,y2,layer,TileBrush(value));
}
bool MapEdit::rectangle(int x1,int y1,int x2,int y2,int layer,const TileBrush& brush) {
    if (!grid_.containsChannel(x1,y1,checkedLayer(layer)) || !grid_.containsChannel(x2,y2,checkedLayer(layer)))
        throw std::out_of_range("Invalid rectangle");
    if (x1 > x2) std::swap(x1,x2);
    if (y1 > y2) std::swap(y1,y2);
    std::vector<TileEdit> edits;
    edits.reserve(static_cast<std::size_t>(x2-x1+1)*(y2-y1+1));
    for (int y=y1;y<=y2;++y)
        for (int x=x1;x<=x2;++x) edits.push_back({x,y,layer,brush.repeated(x-x1,y-y1)});
    return apply(edits);
}

bool MapEdit::ellipse(int x1,int y1,int x2,int y2,int layer,TileId value) {
    return ellipse(x1,y1,x2,y2,layer,TileBrush(value));
}
bool MapEdit::ellipse(int x1,int y1,int x2,int y2,int layer,const TileBrush& brush) {
    if (!grid_.containsChannel(x1,y1,checkedLayer(layer)) || !grid_.containsChannel(x2,y2,checkedLayer(layer)))
        throw std::out_of_range("Invalid ellipse");
    if (x1>x2) std::swap(x1,x2);
    if (y1>y2) std::swap(y1,y2);
    std::vector<TileEdit> edits;
    edits.reserve(static_cast<std::size_t>(x2-x1+1)*(y2-y1+1));
    for (int y=y1;y<=y2;++y)
        for (int x=x1;x<=x2;++x)
            if (ellipseContains(x,y,x1,y1,x2,y2)) edits.push_back({x,y,layer,brush.repeated(x-x1,y-y1)});
    return apply(edits);
}

bool MapEdit::flood(int x,int y,int layer,TileId value) {
    return flood(x,y,layer,TileBrush(value));
}
bool MapEdit::flood(int x,int y,int layer,const TileBrush& brush) {
    const auto target = floodTarget(grid_,x,y,layer,brush.at(0,0));
    if (layer!=automaticLayer && brush.width()==1 && brush.height()==1 && target==brush.at(0,0)) return false;
    const auto w = grid_.width(), h = grid_.height();
    std::vector<bool> visited(static_cast<std::size_t>(w)*h,false);
    std::vector<TileEdit> queue;
    queue.reserve(visited.size());
    auto add = [&](int nx,int ny) {
        if (!grid_.containsChannel(nx,ny,checkedLayer(layer))) return;
        const auto i = static_cast<std::size_t>(ny)*w+nx;
        if (visited[i] || floodTarget(grid_,nx,ny,layer,brush.at(0,0)) != target) return;
        visited[i] = true;
        queue.push_back({nx,ny,layer,brush.repeated(nx-x,ny-y)});
    };
    add(x,y);
    for (std::size_t i=0;i<queue.size();++i) {
        const auto e = queue[i];
        add(e.x-1,e.y); add(e.x+1,e.y);
        add(e.x,e.y-1); add(e.x,e.y+1);
    }
    return apply(queue);
}
}

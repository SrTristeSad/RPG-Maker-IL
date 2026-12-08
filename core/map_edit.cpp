#include "map_edit.hpp"
#include <algorithm>
#include <cstdint>
#include <map>
#include <stdexcept>
#include <tuple>
#include <utility>

namespace il {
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
MapEdit::MapEdit(MapGrid grid, std::size_t historyLimit)
    : grid_(std::move(grid)), limit_(historyLimit) {
    if (limit_ == 0 || limit_ > 1024)
        throw std::invalid_argument("Invalid history limit");
    undo_.reserve(limit_);
    redo_.reserve(limit_);
}

bool MapEdit::apply(const std::vector<TileEdit>& edits) {
    // Validate the entire batch before changing a single cell. Last edit wins.
    std::map<std::tuple<int,int,int>, TileId> unique;
    for (const auto& e : edits) {
        if (!grid_.contains(e.x,e.y,e.layer))
            throw std::out_of_range("Invalid edit coordinate");
        unique[{e.x,e.y,e.layer}] = e.value;
    }
    Batch batch;
    batch.reserve(unique.size());
    for (const auto& entry : unique) {
        const auto [x,y,z] = entry.first;
        const auto before = grid_.tile(x,y,z);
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
        grid_.setTile(c.edit.x,c.edit.y,c.edit.layer,forward ? c.edit.value : c.before);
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
    if (!grid_.contains(x1,y1,layer) || !grid_.contains(x2,y2,layer))
        throw std::out_of_range("Invalid rectangle");
    if (x1 > x2) std::swap(x1,x2);
    if (y1 > y2) std::swap(y1,y2);
    std::vector<TileEdit> edits;
    edits.reserve(static_cast<std::size_t>(x2-x1+1)*(y2-y1+1));
    for (int y=y1;y<=y2;++y)
        for (int x=x1;x<=x2;++x) edits.push_back({x,y,layer,value});
    return apply(edits);
}

bool MapEdit::ellipse(int x1,int y1,int x2,int y2,int layer,TileId value) {
    if (!grid_.contains(x1,y1,layer) || !grid_.contains(x2,y2,layer))
        throw std::out_of_range("Invalid ellipse");
    if (x1>x2) std::swap(x1,x2);
    if (y1>y2) std::swap(y1,y2);
    std::vector<TileEdit> edits;
    edits.reserve(static_cast<std::size_t>(x2-x1+1)*(y2-y1+1));
    for (int y=y1;y<=y2;++y)
        for (int x=x1;x<=x2;++x)
            if (ellipseContains(x,y,x1,y1,x2,y2)) edits.push_back({x,y,layer,value});
    return apply(edits);
}

bool MapEdit::flood(int x,int y,int layer,TileId value) {
    const auto target = grid_.tile(x,y,layer);
    if (target == value) return false;
    const auto w = grid_.width(), h = grid_.height();
    std::vector<bool> visited(static_cast<std::size_t>(w)*h,false);
    std::vector<TileEdit> queue;
    queue.reserve(visited.size());
    auto add = [&](int nx,int ny) {
        if (!grid_.contains(nx,ny,layer)) return;
        const auto i = static_cast<std::size_t>(ny)*w+nx;
        if (visited[i] || grid_.tile(nx,ny,layer) != target) return;
        visited[i] = true;
        queue.push_back({nx,ny,layer,value});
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

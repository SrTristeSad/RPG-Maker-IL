#pragma once
#include "map_grid.hpp"
#include <cstddef>
#include <vector>

namespace il {
// Inclusive tile bounds; tests cell centers against the ellipse.
bool ellipseContains(int x,int y,int x1,int y1,int x2,int y2) noexcept;

struct TileEdit {
    int x, y, layer;
    TileId value;
};

// Owns the map so all mutations participate in undo/redo.
class MapEdit {
public:
    explicit MapEdit(MapGrid grid, std::size_t historyLimit = 128);
    const MapGrid& grid() const noexcept { return grid_; }
    bool apply(const std::vector<TileEdit>& edits);
    bool rectangle(int x1, int y1, int x2, int y2, int layer, TileId value);
    bool ellipse(int x1, int y1, int x2, int y2, int layer, TileId value);
    bool flood(int x, int y, int layer, TileId value);
    bool undo();
    bool redo();
    bool canUndo() const noexcept { return !undo_.empty(); }
    bool canRedo() const noexcept { return !redo_.empty(); }
private:
    struct Change { TileEdit edit; TileId before; };
    using Batch = std::vector<Change>;
    void replay(const Batch& batch, bool forward);
    MapGrid grid_;
    std::size_t limit_;
    std::vector<Batch> undo_, redo_;
};
}

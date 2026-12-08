#pragma once
#include "map_grid.hpp"
#include <cstddef>
#include <array>
#include <vector>

namespace il {
// Inclusive tile bounds; tests cell centers against the ellipse.
bool ellipseContains(int x,int y,int x1,int y1,int x2,int y2) noexcept;

constexpr int automaticLayer = -1;
using TileStack = std::array<TileId,MapGrid::layerCount>;
// Foundation rules for ordinary ground and upper tiles. A2 decorations pending.
bool isGroundTile(TileId tile) noexcept;
TileStack automaticPlacement(TileStack before,TileId tile) noexcept;
TileStack readTileStack(const MapGrid& map,int x,int y);
// Automatic shadow heuristic for A3/A4 to the right of a vertical pair.
TileId automaticShadow(TileId ground,TileId west,TileId northwest) noexcept;
TileId effectiveShadow(const MapGrid& map,int x,int y);

struct TileEdit {
    int x, y, layer;
    TileId value;
};

// Rectangular source selection, row-major; zero is an explicit erase tile.
class TileBrush {
public:
    explicit TileBrush(TileId tile=1);
    TileBrush(int width,int height,std::vector<TileId> tiles);
    int width() const noexcept { return width_; }
    int height() const noexcept { return height_; }
    TileId at(int x,int y) const;
    TileId repeated(int x,int y) const;
    std::vector<TileEdit> stamp(const MapGrid& map,int x,int y,int layer) const;
private:
    int width_=1,height_=1;
    std::vector<TileId> tiles_;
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
    bool rectangle(int x1,int y1,int x2,int y2,int layer,const TileBrush& brush);
    bool ellipse(int x1,int y1,int x2,int y2,int layer,const TileBrush& brush);
    bool flood(int x,int y,int layer,const TileBrush& brush);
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

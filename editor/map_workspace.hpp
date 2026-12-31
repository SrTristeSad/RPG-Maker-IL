#pragma once
#include "map_edit.hpp"
#include "tileset.hpp"
#include "tile_properties.hpp"
#include "map_catalog.hpp"
#include "events.hpp"
#include <QImage>
#include <array>
#include <QWidget>
#include <functional>
class QMenu;
class QToolBar;
class QTreeWidget;
class QTableWidget;
class QTabWidget;
class QScrollArea;
class QLabel;
class MapCanvas;

class MapWorkspace final : public QWidget {
public:
    explicit MapWorkspace(QWidget* parent=nullptr);
    void setEditor(il::MapEdit* editor);
    void setProjectOpen(bool open);
    void selectMapItem(il::MapId selected);
    void setMapTree(const std::vector<il::MapInfo>& maps,il::MapId selected);
    std::function<void(il::MapId)> mapSelected;
    void installActions(QMenu* draw,QMenu* layer,QMenu* scale,QMenu* view,QToolBar* toolbar);
    void setCollisionProperties(const il::TileProperties&);
    void notifyChange();
    void setEvents(const std::vector<il::MapEvent>& events,il::MapId map);
    bool editProperties(il::TileProperties& properties,QWidget* parent=nullptr);
    using SheetImages = std::array<QImage,9>;
    static SheetImages decodeSheets(const il::TilesetSheets& sheets);
    void setSheets(SheetImages images);
    std::function<void()> changed;
private:
    MapCanvas* canvas_=nullptr;
    QTreeWidget* maps_;
    QString mapName_;
    QTabWidget* tabs_;
    QScrollArea* scroll_;
    QLabel* coordinates_;
    il::MapEdit* editor_=nullptr;
    int layer_=il::automaticLayer;
    il::TileBrush brush_{1};
    void selectBrush(il::TileId id);
    void selectPattern(il::TileBrush brush);
    void paletteSelection(int tab);
    void pickBrush(il::TileId id);
    SheetImages sheets_{};
    void rebuildPalette(int tab);
};


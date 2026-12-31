#pragma once
#include "project_io.hpp"
#include <functional>
class QWidget;
using TilePropertiesEditor=std::function<bool(QWidget*,il::TileProperties&)>;
bool editDatabase(QWidget* parent,il::ProjectDocument& document,const TilePropertiesEditor& editTiles,il::TilesetId profile=il::defaultTilesetId);


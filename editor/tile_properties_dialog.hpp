#pragma once
#include "tile_properties.hpp"
#include <QIcon>
#include <QString>
#include <vector>
class QWidget;
struct TileChoice { il::TileId id; QIcon icon; QString label; };
bool editTileProperties(QWidget* parent,const std::vector<TileChoice>& choices,il::TileId initial,il::TileProperties& properties);

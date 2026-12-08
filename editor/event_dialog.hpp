#pragma once
#include "events.hpp"
class QWidget;
bool editMapEvents(QWidget* parent,std::vector<il::MapEvent>& events,const std::vector<il::MapInfo>& maps,il::MapId selectedMap);

#pragma once
#include "events.hpp"
class QWidget;
bool editMapEvents(QWidget* parent,std::vector<il::MapEvent>& events,const std::vector<il::MapInfo>& maps,il::MapId selectedMap,const il::CommonEvents& common);
bool editCommonEvents(QWidget* parent,il::CommonEvents& common,const std::vector<il::MapEvent>& events,const std::vector<il::MapInfo>& maps);

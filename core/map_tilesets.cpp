#include "map_tilesets.hpp"
#include "project_io.hpp"
#include <algorithm>
#include <set>
#include <stdexcept>
#include <utility>

namespace il {
namespace {
template<class Doc> auto& profile(Doc& d,TilesetId id) {
    auto it=std::find_if(d.tilesetProfiles.begin(),d.tilesetProfiles.end(),[&](const auto& p){return p.id==id;});
    if(it==d.tilesetProfiles.end())throw std::invalid_argument("Unknown tileset profile");
    return *it;
}
bool knownMap(const ProjectDocument& d,MapId id){
    return id==initialMapId||std::any_of(d.maps.begin(),d.maps.end(),[&](const auto& m){return m.id==id;});
}
void validateName(const std::string& name) {
    if(name.empty()||name.size()>128||name.find_first_of("\r\n\t")!=std::string::npos||name.find('\0')!=std::string::npos)
        throw std::invalid_argument("Invalid tileset profile name");
}
}
TilesetId mapTilesetId(const ProjectDocument& d,MapId map) {
    if(!knownMap(d,map))throw std::invalid_argument("Unknown map");
    auto it=d.mapTilesets.find(map);return it==d.mapTilesets.end()?defaultTilesetId:it->second;
}
std::string tilesetName(const ProjectDocument& d,TilesetId id){return id==defaultTilesetId?"Default":profile(d,id).name;}
const TilesetSheets& tilesetSheets(const ProjectDocument& d,TilesetId id){return id==defaultTilesetId?d.sheets:profile(d,id).sheets;}
TilesetSheets& tilesetSheets(ProjectDocument& d,TilesetId id){return id==defaultTilesetId?d.sheets:profile(d,id).sheets;}
const TileProperties& tilesetProperties(const ProjectDocument& d,TilesetId id){return id==defaultTilesetId?d.properties:profile(d,id).properties;}
TileProperties& tilesetProperties(ProjectDocument& d,TilesetId id){return id==defaultTilesetId?d.properties:profile(d,id).properties;}
const TilesetSheets& mapSheets(const ProjectDocument& d,MapId id){return tilesetSheets(d,mapTilesetId(d,id));}
const TileProperties& mapProperties(const ProjectDocument& d,MapId id){return tilesetProperties(d,mapTilesetId(d,id));}
TileProperties& mapProperties(ProjectDocument& d,MapId id){return tilesetProperties(d,mapTilesetId(d,id));}
void validateMapTilesets(const ProjectDocument& d){
    if(d.tilesetProfiles.size()>maxTilesetProfiles||d.mapTilesets.size()>maxMapCount)throw std::invalid_argument("Too many tileset profiles or map assignments");
    std::size_t total=0;
    auto check=[&](const TilesetSheets& sheets){
        validateSheets(sheets);
        for(const auto& png:sheets){if(png.size()>maxProjectTilesetBytes-total)throw std::invalid_argument("Project tileset byte budget exceeded");total+=png.size();}
    };
    check(d.sheets);
    std::set<TilesetId> ids{defaultTilesetId};
    for(const auto& p:d.tilesetProfiles){
        validateName(p.name);
        if(!p.id||p.id>maxTilesetId||!ids.insert(p.id).second)throw std::invalid_argument("Invalid or duplicate tileset profile ID");
        check(p.sheets);
    }
    for(const auto& [map,id]:d.mapTilesets)
        if(!knownMap(d,map)||id==defaultTilesetId||!ids.count(id))throw std::invalid_argument("Invalid map tileset assignment");
}
TilesetId createTilesetProfile(ProjectDocument& d,std::string name,bool copy,TilesetId source){
    validateName(name);
    if(d.tilesetProfiles.size()>=maxTilesetProfiles)throw std::invalid_argument("Tileset profile limit reached");
    TilesetId id=1;
    while(std::any_of(d.tilesetProfiles.begin(),d.tilesetProfiles.end(),[&](const auto& p){return p.id==id;}))++id;
    TilesetProfile p{id,std::move(name),{},{}};
    if(copy){p.sheets=tilesetSheets(d,source);p.properties=tilesetProperties(d,source);}
    d.tilesetProfiles.push_back(std::move(p));
    try{validateMapTilesets(d);}catch(...){d.tilesetProfiles.pop_back();throw;}
    return id;
}
void renameTilesetProfile(ProjectDocument& d,TilesetId id,std::string name){
    if(!id)throw std::invalid_argument("Default tileset cannot be renamed");
    validateName(name);profile(d,id).name=std::move(name);
}
void assignMapTileset(ProjectDocument& d,MapId map,TilesetId id){
    if(!knownMap(d,map))throw std::invalid_argument("Unknown map");
    if(id) {profile(d,id);d.mapTilesets[map]=id;}else d.mapTilesets.erase(map);
}
void removeTilesetProfile(ProjectDocument& d,TilesetId id){
    if(!id)throw std::invalid_argument("Default tileset cannot be removed");
    if(std::any_of(d.mapTilesets.begin(),d.mapTilesets.end(),[&](const auto& a){return a.second==id;}))
        throw std::invalid_argument("Reassign maps using this tileset before deleting it");
    profile(d,id);
    d.tilesetProfiles.erase(std::remove_if(d.tilesetProfiles.begin(),d.tilesetProfiles.end(),[&](const auto& p){return p.id==id;}),d.tilesetProfiles.end());
}
}

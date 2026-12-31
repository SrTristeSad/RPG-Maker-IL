#include "tile_properties.hpp"
#include "map_edit.hpp"
#include <stdexcept>
#include <optional>

namespace il {
TileFlags directionBit(Direction d) noexcept {
    switch(d) {
        case Direction::Down:return blockDown;
        case Direction::Left:return blockLeft;
        case Direction::Right:return blockRight;
        case Direction::Up:return blockUp;
    }
    return 0;
}
bool validProperties(TileId id,TileFlags flags) noexcept {
    return id!=0 && (flags&~validTileFlags)==0 &&
           navigationType(flags)<=Navigation::NoLanding &&
           (!(flags&aboveCharacter) || !isGroundTile(id));
}
TileFlags TileProperties::flags(TileId id) const noexcept {
    if (!id) return aboveCharacter;
    const auto it=entries_.find(id);
    return it==entries_.end()?0:it->second;
}
void TileProperties::set(TileId id,TileFlags value) {
    if (!validProperties(id,value)) throw std::invalid_argument("Invalid tile properties");
    if (!value) {entries_.erase(id);return;}
    if (entries_.size()>=maxTileProperties && entries_.find(id)==entries_.end())
        throw std::invalid_argument("Too many tile property overrides");
    entries_[id]=value;
}
namespace {
std::optional<TileFlags> surfaceFlags(const MapGrid& map,const TileProperties& properties,int x,int y) {
    if(!map.contains(x,y,0))return {};
    for(int z=MapGrid::layerCount-1;z>=0;--z) {
        const auto id=map.tile(x,y,z);
        if(!id)continue;
        const auto f=properties.flags(id);
        if(!(f&aboveCharacter))return f;
    }
    return {};
}
}
bool waterSurface(Navigation n) noexcept {
    return n==Navigation::Shallow||n==Navigation::Deep||n==Navigation::Waterfall;
}
Navigation navigationSurface(const MapGrid& map,const TileProperties& properties,int x,int y) {
    const auto flags=surfaceFlags(map,properties,x,y);
    if(!flags)return Navigation::Legacy; // empty or only star tiles: no ground/water
    const auto navigation=navigationType(*flags);
    if(navigation!=Navigation::Legacy)return navigation;
    const auto tag=(*flags&terrainMask)>>12;
    return tag==1?Navigation::Shallow:tag==2?Navigation::Deep:Navigation::Dry;
}
bool tilePassable(const MapGrid& map,const TileProperties& properties,int x,int y,Direction d) {
    const auto bit=directionBit(d);
    if(!bit)return false;
    const auto flags=surfaceFlags(map,properties,x,y);
    // Explicit water is always impassable on foot. Legacy directional flags
    // retain their original meaning for compatibility with old projects.
    return flags&&!waterSurface(navigationType(*flags))&&(*flags&bit)==0;
}
bool canStep(const MapGrid& map,const TileProperties& properties,int x,int y,Direction d) {
    if (!tilePassable(map,properties,x,y,d)) return false;
    int nx=x,ny=y;
    Direction opposite=Direction::Up;
    switch(d) {
        case Direction::Down:++ny;opposite=Direction::Up;break;
        case Direction::Left:--nx;opposite=Direction::Right;break;
        case Direction::Right:++nx;opposite=Direction::Left;break;
        case Direction::Up:--ny;opposite=Direction::Down;break;
        default:return false;
    }
    return tilePassable(map,properties,nx,ny,opposite);
}
bool hasTileAttribute(const MapGrid& map,const TileProperties& properties,int x,int y,TileFlags attribute) {
    if (attribute!=ladderFlag && attribute!=bushFlag && attribute!=counterFlag && attribute!=damageFlag)
        return false;
    if (!map.contains(x,y,0)) return false;
    for(int z=MapGrid::layerCount-1;z>=0;--z) {
        const auto id=map.tile(x,y,z);
        if (id && (properties.flags(id)&attribute)) return true;
    }
    return false;
}
int terrainTag(const MapGrid& map,const TileProperties& properties,int x,int y) {
    if (!map.contains(x,y,0)) return 0;
    for(int z=MapGrid::layerCount-1;z>=0;--z) {
        const auto tag=(properties.flags(map.tile(x,y,z))&terrainMask)>>12;
        if (tag) return tag;
    }
    return 0;
}
}


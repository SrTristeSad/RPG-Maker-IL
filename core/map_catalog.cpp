#include "map_catalog.hpp"
#include <algorithm>
#include <map>
#include <stdexcept>

namespace il {
void validateMapCatalog(const std::vector<MapInfo>& maps,MapId nextId) {
    if(maps.empty() || maps.size()>maxMapCount || nextId<2 || nextId>maxMapId+1)
        throw std::invalid_argument("Invalid map catalog size or next ID");
    std::map<MapId,MapId> parents;
    std::size_t cells=0;
    for(const auto& map:maps) {
        if(!map.id || map.id>=nextId || map.id>maxMapId || map.name.empty() ||
           map.name.size()>256 || map.width<1 || map.height<1 ||
           map.width>MapGrid::maxDimension || map.height>MapGrid::maxDimension)
            throw std::invalid_argument("Invalid map metadata");
        if(!parents.emplace(map.id,map.parent).second)
            throw std::invalid_argument("Duplicate map ID");
        cells+=static_cast<std::size_t>(map.width)*map.height;
        if(cells>maxProjectCells) throw std::invalid_argument("Project map cell limit exceeded");
    }
    if(parents.count(initialMapId)!=1 || parents.at(initialMapId)!=0)
        throw std::invalid_argument("Initial map must remain at the root");
    for(const auto& item:parents) {
        auto id=item.second;
        std::size_t steps=0;
        while(id) {
            const auto found=parents.find(id);
            if(found==parents.end()) throw std::invalid_argument("Missing parent map");
            if(++steps>=parents.size()) throw std::invalid_argument("Map hierarchy cycle");
            id=found->second;
        }
    }
}
MapGrid resizeMap(const MapGrid& source,int width,int height) {
    MapGrid result(width,height);
    for(int y=0;y<std::min(height,source.height());++y)
        for(int x=0;x<std::min(width,source.width());++x)
            for(int z=0;z<=MapGrid::shadowChannel;++z)
                result.setChannel(x,y,z,source.channel(x,y,z));
    return result;
}
}

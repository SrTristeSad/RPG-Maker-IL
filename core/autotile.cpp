#include "autotile.hpp"
#include <stdexcept>

namespace il {
std::uint8_t normalizeFloorMask(std::uint8_t mask) noexcept {
    if ((mask&(North|East))!=(North|East)) mask &= ~NorthEast;
    if ((mask&(South|East))!=(South|East)) mask &= ~SouthEast;
    if ((mask&(South|West))!=(South|West)) mask &= ~SouthWest;
    if ((mask&(North|West))!=(North|West)) mask &= ~NorthWest;
    return mask;
}
std::uint8_t floorMaskFrom(TileId center,const std::array<TileId,8>& neighbors) noexcept {
    if (!center) return 0;
    std::uint8_t mask=0;
    for (std::size_t i=0;i<neighbors.size();++i)
        if (neighbors[i]==center) mask|=static_cast<std::uint8_t>(1u<<i);
    return normalizeFloorMask(mask);
}
std::uint8_t floorMask(const MapGrid& map,int x,int y,int layer) {
    const auto id=map.tile(x,y,layer);
    std::array<TileId,8> neighbors{};
    for (std::size_t i=0;i<neighbors.size();++i) {
        const int nx=x+neighborDx[i],ny=y+neighborDy[i];
        if (map.contains(nx,ny,layer)) neighbors[i]=map.tile(nx,ny,layer);
    }
    return floorMaskFrom(id,neighbors);
}
std::array<FloorQuarter,4> floorQuarters(std::uint8_t mask) noexcept {
    mask=normalizeFloorMask(mask);
    auto quarter=[mask](int horizontal,int vertical,int diagonal,bool right,bool bottom) {
        const bool h=(mask&horizontal)!=0, v=(mask&vertical)!=0, d=(mask&diagonal)!=0;
        // Interior and edge parts come from the 2x2 group pattern below
        // the representative/corner row of the standard six-tile block.
        const int innerX=right?1:2, outerX=right?3:0;
        const int innerY=bottom?3:4, outerY=bottom?5:2;
        if (h && v && d) return FloorQuarter{CornerShape::Interior,innerX,innerY};
        if (h && v) return FloorQuarter{CornerShape::Concave,right?3:2,bottom?1:0};
        if (h) return FloorQuarter{CornerShape::HorizontalEdge,innerX,outerY};
        if (v) return FloorQuarter{CornerShape::VerticalEdge,outerX,innerY};
        return FloorQuarter{CornerShape::Convex,outerX,outerY};
    };
    return {quarter(West,North,NorthWest,false,false),
            quarter(East,North,NorthEast,true,false),
            quarter(West,South,SouthWest,false,true),
            quarter(East,South,SouthEast,true,true)};
}
bool isA2Tile(TileId id) noexcept {return id>=a2TileBase && id<a2TileBase+a2TileCount;}
std::array<PixelRect,4> a2SourceRects(TileId id,std::uint8_t mask) {
    if (!isA2Tile(id)) throw std::invalid_argument("Not an A2 tile ID");
    const auto index=static_cast<int>(id-a2TileBase);
    const int x=(index%8)*96,y=(index/8)*144;
    const auto quarters=floorQuarters(mask);
    std::array<PixelRect,4> rects{};
    for (std::size_t i=0;i<rects.size();++i)
        rects[i]={x+quarters[i].sourceX*24,y+quarters[i].sourceY*24,24,24};
    return rects;
}
}

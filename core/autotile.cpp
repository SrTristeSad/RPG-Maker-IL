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
    const auto block=autotileBlockBounds(id);
    const int x=block.x,y=block.y;
    const auto quarters=floorQuarters(mask);
    std::array<PixelRect,4> rects{};
    for (std::size_t i=0;i<rects.size();++i)
        rects[i]={x+quarters[i].sourceX*24,y+quarters[i].sourceY*24,24,24};
    return rects;
}
bool isA1Tile(TileId id) noexcept { return id>=a1TileBase && id<a1TileBase+a1TileCount; }
bool isWaterfall(TileId id) noexcept {
    return isA1Tile(id) && id-a1TileBase>=5 && (id-a1TileBase)%2==1;
}
std::array<PixelRect,4> a1SourceRects(TileId id,std::uint8_t mask,std::uint32_t tick) {
    if (!isA1Tile(id)) throw std::invalid_argument("Not an A1 tile ID");
    const int k=static_cast<int>(id-a1TileBase);
    constexpr std::array<int,4> waterFrames{0,1,2,1};
    const auto block=autotileBlockBounds(id);
    int x=block.x,y=block.y;
    std::array<PixelRect,4> result{};
    if (isWaterfall(id)) {
        y+=static_cast<int>(tick%3)*48;
        for (int i=0;i<4;++i) {
            const bool right=i%2!=0;
            const int qx=right ? ((mask&East)?1:3) : ((mask&West)?2:0);
            result[i]={x+qx*24,y+(i/2)*24,24,24};
        }
    } else {
        if (k!=2 && k!=3) x+=waterFrames[tick%4]*96;
        const auto q=floorQuarters(mask);
        for(std::size_t i=0;i<q.size();++i)
            result[i]={x+q[i].sourceX*24,y+q[i].sourceY*24,24,24};
    }
    return result;
}
bool isA3Tile(TileId id) noexcept {return id>=a3TileBase && id<a3TileBase+a3TileCount;}
bool isA4Tile(TileId id) noexcept {return id>=a4TileBase && id<a4TileBase+a4TileCount;}
bool isAutotile(TileId id) noexcept {return isA1Tile(id)||isA2Tile(id)||isA3Tile(id)||isA4Tile(id);}
PixelRect autotileBlockBounds(TileId id) {
    if(isA1Tile(id)) {
        const int k=static_cast<int>(id-a1TileBase);
        constexpr std::array<int,16> bx{0,0,288,288,384,672,384,672,0,288,0,288,384,672,384,672};
        constexpr std::array<int,16> by{0,144,0,144,0,0,144,144,288,288,432,432,288,288,432,432};
        return {bx[k],by[k],(k==2||k==3||isWaterfall(id))?96:288,144};
    }
    if(isA2Tile(id)) {
        const int k=static_cast<int>(id-a2TileBase);
        return {(k%8)*96,(k/8)*144,96,144};
    }
    if(isA3Tile(id)) {
        const int k=static_cast<int>(id-a3TileBase);
        return {(k%8)*96,(k/8)*96,96,96};
    }
    if(isA4Tile(id)) {
        const int k=static_cast<int>(id-a4TileBase),row=k/8;
        return {(k%8)*96,(row/2)*240+(row%2?144:0),96,row%2?96:144};
    }
    throw std::invalid_argument("Not an autotile ID");
}
namespace {
std::array<PixelRect,4> wallRects(int x,int y,std::uint8_t mask) {
    std::array<PixelRect,4> result{};
    for(int i=0;i<4;++i) {
        const bool right=i%2!=0,bottom=i/2!=0;
        const int qx=right?((mask&East)?1:3):((mask&West)?2:0);
        const int qy=bottom?((mask&South)?1:3):((mask&North)?2:0);
        result[i]={x+qx*24,y+qy*24,24,24};
    }
    return result;
}
}
std::array<PixelRect,4> a3SourceRects(TileId id,std::uint8_t mask) {
    if (!isA3Tile(id)) throw std::invalid_argument("Not an A3 tile ID");
    const auto block=autotileBlockBounds(id);
    return wallRects(block.x,block.y,mask);
}
std::array<PixelRect,4> a4SourceRects(TileId id,std::uint8_t mask) {
    if (!isA4Tile(id)) throw std::invalid_argument("Not an A4 tile ID");
    const int k=static_cast<int>(id-a4TileBase),row=k/8;
    const auto block=autotileBlockBounds(id);
    const int x=block.x,y=block.y;
    if (row%2) return wallRects(x,y,mask);
    std::array<PixelRect,4> result{};
    const auto q=floorQuarters(mask);
    for(std::size_t i=0;i<q.size();++i) result[i]={x+q[i].sourceX*24,y+q[i].sourceY*24,24,24};
    return result;
}
}


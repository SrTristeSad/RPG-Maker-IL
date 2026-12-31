#include "autotile.hpp"
#include <iostream>
#include <set>
#include <stdexcept>
#include <utility>
#define CHECK(e) do {if(!(e)){std::cerr<<"Failed at line "<<__LINE__<<'\n';return 1;}}while(false)
int main(){
    using namespace il;
    std::set<unsigned> unique;
    for(int mask=0;mask<256;++mask){
        const auto n=normalizeFloorMask(static_cast<std::uint8_t>(mask));
        unique.insert(n);
        CHECK(normalizeFloorMask(n)==n);
        const auto q=floorQuarters(n);
        for(const auto& part:q) CHECK(part.sourceX>=0 && part.sourceX<4 && part.sourceY>=0 && part.sourceY<6);
        for(TileId id=a2TileBase;id<a2TileBase+a2TileCount;++id)
            for(const auto& r:a2SourceRects(id,n))
                CHECK(r.x>=0 && r.y>=0 && r.x+r.width<=768 && r.y+r.height<=576);
    }
    CHECK(unique.size()==47);
    CHECK(normalizeFloorMask(NorthEast)==0);
    CHECK(normalizeFloorMask(North|East|NorthEast)==(North|East|NorthEast));
    for(auto q:floorQuarters(0)) CHECK(q.shape==CornerShape::Convex);
    for(auto q:floorQuarters(255)) CHECK(q.shape==CornerShape::Interior);
    auto q=floorQuarters(North|West);
    CHECK(q[0].shape==CornerShape::Concave && q[0].sourceX==2 && q[0].sourceY==0);
    CHECK(floorQuarters(West)[0].shape==CornerShape::HorizontalEdge);
    CHECK(floorQuarters(North)[0].shape==CornerShape::VerticalEdge);
    MapGrid grid(3,3);
    const auto id=a2TileBase;
    for(int y=0;y<3;++y) for(int x=0;x<3;++x) grid.setTile(x,y,0,id);
    CHECK(floorMask(grid,1,1,0)==255);
    grid.setTile(0,0,0,id+1);
    CHECK(floorMask(grid,1,1,0)==(255-NorthWest));
    CHECK(floorQuarters(floorMask(grid,1,1,0))[0].shape==CornerShape::Concave);
    grid.setTile(1,0,0,0);
    CHECK((floorMask(grid,1,1,0)&(North|NorthWest|NorthEast))==0);
    CHECK(floorMask(grid,1,1,1)==0);
    CHECK(floorMask(grid,2,2,0)==(North|West|NorthWest));
    bool rejected=false;
    try{a2SourceRects(0,0);}catch(const std::invalid_argument&){rejected=true;}
    CHECK(rejected);
    for (TileId tile=a1TileBase;tile<a1TileBase+a1TileCount;++tile)
        for (unsigned tick=0;tick<12;++tick)
            for (unsigned mask=0;mask<256;++mask)
                for (const auto& r:a1SourceRects(tile,static_cast<std::uint8_t>(mask),tick))
                    CHECK(r.x>=0 && r.y>=0 && r.x+24<=768 && r.y+24<=576);
    CHECK(!isWaterfall(a1TileBase+3) && isWaterfall(a1TileBase+5));
    CHECK(a1SourceRects(a1TileBase,255,1)[0].x-a1SourceRects(a1TileBase,255,0)[0].x==96);
    CHECK(a1SourceRects(a1TileBase,255,3)[0].x==a1SourceRects(a1TileBase,255,1)[0].x);
    CHECK(a1SourceRects(a1TileBase+2,255,2)[0].x==a1SourceRects(a1TileBase+2,255,0)[0].x);
    CHECK(a1SourceRects(a1TileBase+5,255,2)[0].y-a1SourceRects(a1TileBase+5,255,0)[0].y==96);
    CHECK(a1SourceRects(a1TileBase+5,West,0)[0].x!=a1SourceRects(a1TileBase+5,0,0)[0].x);
    for (TileId id=a3TileBase;id<a3TileBase+a3TileCount;++id)
        for(unsigned mask=0;mask<256;++mask)
            for(const auto& r:a3SourceRects(id,static_cast<std::uint8_t>(mask)))
                CHECK(r.x>=0 && r.y>=0 && r.x+24<=768 && r.y+24<=384);
    for (TileId id=a4TileBase;id<a4TileBase+a4TileCount;++id)
        for(unsigned mask=0;mask<256;++mask)
            for(const auto& r:a4SourceRects(id,static_cast<std::uint8_t>(mask)))
                CHECK(r.x>=0 && r.y>=0 && r.x+24<=768 && r.y+24<=720);
    CHECK(a3SourceRects(a3TileBase,0)[0].x==0);
    CHECK(a3SourceRects(a3TileBase,West)[0].x==48);
    CHECK(a3SourceRects(a3TileBase,North)[0].y==48);
    CHECK(a3SourceRects(a3TileBase,255)[0].x==a3SourceRects(a3TileBase,15)[0].x);
    CHECK(a4SourceRects(a4TileBase+8,0)[0].y==144);
    CHECK(a4SourceRects(a4TileBase+40,0)[0].y==624);
    // Every source quarter, across every animation tick, lies inside the
    // block scanned by the editor's sparse palette. Blocks do not overlap.
    for(const auto& group:std::array<std::pair<TileId,int>,4>{{
        {a1TileBase,a1TileCount},{a2TileBase,a2TileCount},
        {a3TileBase,a3TileCount},{a4TileBase,a4TileCount}}}) {
        for(TileId id=group.first;id<group.first+group.second;++id) {
            const auto b=autotileBlockBounds(id);
            const int height=isA3Tile(id)?384:isA4Tile(id)?720:576;
            CHECK(b.x>=0&&b.y>=0&&b.x+b.width<=768&&b.y+b.height<=height);
            for(TileId other=group.first;other<id;++other) {
                const auto c=autotileBlockBounds(other);
                CHECK(b.x+b.width<=c.x||c.x+c.width<=b.x||b.y+b.height<=c.y||c.y+c.height<=b.y);
            }
            for(unsigned tick=0;tick<12;++tick)for(unsigned mask=0;mask<256;++mask) {
                const auto q=isA1Tile(id)?a1SourceRects(id,mask,tick):isA2Tile(id)?a2SourceRects(id,mask):isA3Tile(id)?a3SourceRects(id,mask):a4SourceRects(id,mask);
                for(const auto& r:q) CHECK(r.x>=b.x&&r.y>=b.y&&r.x+r.width<=b.x+b.width&&r.y+r.height<=b.y+b.height);
            }
        }
    }

    std::cout<<"Autotile masks and source rectangles passed\n";
}


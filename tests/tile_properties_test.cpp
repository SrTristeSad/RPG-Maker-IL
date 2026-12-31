#include "tile_properties.hpp"
#include "autotile.hpp"
#include <iostream>
#include <stdexcept>
#define CHECK(e) do {if(!(e)){std::cerr<<"Failed at line "<<__LINE__<<'\n';return 1;}}while(false)
int main() {
    using namespace il;
    TileProperties p;
    MapGrid map(3,2);
    const TileId ground=a2TileBase,wall=a3TileBase,object=1024,roof=1025;
    CHECK(!tilePassable(map,p,0,0,Direction::Right));
    for(int y=0;y<2;++y) for(int x=0;x<3;++x) map.setTile(x,y,0,ground);
    CHECK(canStep(map,p,0,0,Direction::Right));
    CHECK(!canStep(map,p,0,0,Direction::Up));
    p.set(wall,blockAll);
    map.setTile(1,0,0,wall);
    CHECK(!canStep(map,p,0,0,Direction::Right));
    p.set(object,blockLeft|ladderFlag|bushFlag|static_cast<TileFlags>(3<<12));
    map.setTile(1,0,2,object);
    CHECK(!canStep(map,p,0,0,Direction::Right));
    CHECK(canStep(map,p,1,0,Direction::Right));
    CHECK(hasTileAttribute(map,p,1,0,ladderFlag));
    CHECK(hasTileAttribute(map,p,1,0,bushFlag));
    CHECK(terrainTag(map,p,1,0)==3);
    p.set(roof,aboveCharacter|counterFlag|damageFlag|static_cast<TileFlags>(7<<12));
    map.setTile(1,0,3,roof);
    CHECK(!canStep(map,p,0,0,Direction::Right));
    CHECK(canStep(map,p,1,0,Direction::Right));
    CHECK(hasTileAttribute(map,p,1,0,counterFlag));
    CHECK(hasTileAttribute(map,p,1,0,damageFlag));
    CHECK(terrainTag(map,p,1,0)==7);
    p.set(roof,aboveCharacter);
    CHECK(terrainTag(map,p,1,0)==3);
    map.setTile(1,0,2,0);
    CHECK(!tilePassable(map,p,1,0,Direction::Right));
    p.set(ground,blockRight);
    CHECK(!canStep(map,p,0,1,Direction::Right));
    p.set(ground,0);
    CHECK(canStep(map,p,0,1,Direction::Right));
    CHECK(p.entries().count(ground)==0);
    CHECK(!validProperties(ground,aboveCharacter));
    CHECK(!validProperties(0,0));
    CHECK(!validProperties(object,0x8000));
    bool rejected=false;
    try {p.set(ground,aboveCharacter);}catch(const std::invalid_argument&){rejected=true;}
    CHECK(rejected && p.flags(ground)==0);
    CHECK(!canStep(map,p,-1,0,Direction::Right));
    CHECK(!canStep(map,p,0,0,static_cast<Direction>(99)));
    // Explicit navigation overrides tags and resolves the same surface as walking.
    p.set(ground,navigationFlags(Navigation::Dry)|0x1000);
    CHECK(navigationSurface(map,p,0,0)==Navigation::Dry&&tilePassable(map,p,0,0,Direction::Right));
    p.set(ground,navigationFlags(Navigation::Shallow)|0x7000);
    CHECK(navigationSurface(map,p,0,0)==Navigation::Shallow&&!tilePassable(map,p,0,0,Direction::Right));
    p.set(object,navigationFlags(Navigation::Dry)|blockLeft);
    map.setTile(0,0,2,object);
    CHECK(navigationSurface(map,p,0,0)==Navigation::Dry&&!tilePassable(map,p,0,0,Direction::Left));
    CHECK(tilePassable(map,p,0,0,Direction::Right));
    p.set(object,aboveCharacter|navigationFlags(Navigation::Deep)|0x2000);
    CHECK(navigationSurface(map,p,0,0)==Navigation::Shallow);
    CHECK(terrainTag(map,p,0,0)==2); // metadata is unchanged, not the navigation decision
    CHECK(!canStep(map,p,0,0,Direction::Right));
    CHECK(navigationSurface(map,p,-1,0)==Navigation::Legacy);
    CHECK(!validProperties(ground,navigationFlags(static_cast<Navigation>(6))));
    CHECK(!validProperties(object,navigationFlags(static_cast<Navigation>(7))));
    p.set(ground,0x1000); // old permissive foot flags stay permissive
    CHECK(navigationSurface(map,p,0,0)==Navigation::Shallow&&tilePassable(map,p,0,0,Direction::Right));
    std::cout<<"Tile property tests passed\n";
}


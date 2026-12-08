#include "player.hpp"
#include <cmath>
#include <iostream>
#define CHECK(e) do {if(!(e)){std::cerr<<"Failed at "<<__LINE__<<'\n';return 1;}}while(false)
int main(){
    using namespace il;
    MapGrid map(4,3);TileProperties p;
    CHECK(!findSpawn(map,p));
    for(int y=0;y<3;++y) for(int x=0;x<4;++x) map.setTile(x,y,0,1);
    map.setTile(2,0,2,1024);p.set(1024,blockAll);
    auto spawn=findSpawn(map,p);CHECK(spawn && spawn->x==0 && spawn->y==0);
    Player player(*spawn);
    CHECK(!player.step(map,p,Direction::Up));
    CHECK(player.step(map,p,Direction::Right));
    CHECK(player.cell().x==1 && player.visualX()==0);
    CHECK(!player.step(map,p,Direction::Down));
    player.update(0.08f);
    CHECK(std::abs(player.visualX()-0.5f)<0.001f);
    player.update(0.08f);
    CHECK(!player.moving() && player.visualX()==1);
    CHECK(!player.step(map,p,Direction::Right) && player.facing()==Direction::Right);
    CHECK(player.step(map,p,Direction::Down));
    player.update(1);
    CHECK(player.cell().y==1 && player.visualY()==1);
    auto c=followCamera(39,39,40,40,48,816,624);
    CHECK(c.x==40*48-816 && c.y==40*48-624);
    c=followCamera(0,0,4,3,48,816,624);CHECK(c.x==0 && c.y==0);
    std::cout<<"Player and camera tests passed\n";
}

#include "map_catalog.hpp"
#include <stdexcept>
#include <iostream>
#define CHECK(e) do {if(!(e)){std::cerr<<"Failed at line "<<__LINE__<<'\n';return 1;}}while(false)
template<class F> bool rejects(F fn){try{fn();}catch(const std::exception&){return true;}return false;}
int main() {
    using namespace il;
    std::vector<MapInfo> maps{{1,0,"World",17,13},{2,1,"Town",20,20},{3,2,"House",8,8}};
    validateMapCatalog(maps,4);
    auto invalid=maps;
    invalid[1].parent=3;
    CHECK(rejects([&]{validateMapCatalog(invalid,4);}));
    invalid=maps;invalid[2].id=2;
    CHECK(rejects([&]{validateMapCatalog(invalid,4);}));
    invalid=maps;invalid[2].parent=999;
    CHECK(rejects([&]{validateMapCatalog(invalid,4);}));
    CHECK(rejects([&]{validateMapCatalog(maps,3);}));
    MapGrid grid(3,3);
    grid.setTile(1,1,3,123);grid.setChannel(1,1,MapGrid::regionChannel,255);
    grid.setChannel(1,1,MapGrid::shadowChannel,9);grid.setTile(2,2,0,32);
    auto small=resizeMap(grid,2,2);
    CHECK(small.tile(1,1,3)==123 && small.region(1,1)==255 && small.shadowOverride(1,1)==9);
    auto large=resizeMap(small,5,5);
    CHECK(large.tile(1,1,3)==123 && large.tile(2,2,0)==0);
    CHECK(large.region(4,4)==0 && large.shadowOverride(4,4)==MapGrid::autoShadow);
    std::cout<<"Map catalog tests passed\n";
}

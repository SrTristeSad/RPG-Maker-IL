#include "map_grid.hpp"
#include <iostream>
#include <stdexcept>
template<typename Exception, typename F> bool throws(F fn) {
    try { fn(); } catch (const Exception&) { return true; } catch (...) { return false; }
    return false;
}
int main() {
    il::MapGrid map(17, 13);
    for (int z = 0; z < il::MapGrid::layerCount; ++z)
        for (int y = 0; y < map.height(); ++y)
            for (int x = 0; x < map.width(); ++x)
                if (map.tile(x,y,z) != il::MapGrid::emptyTile) return 1;
    for (int z = 0; z < 4; ++z) map.setTile(16,12,z,static_cast<il::TileId>(z+1));
    for (int z = 0; z < 4; ++z) if (map.tile(16,12,z) != static_cast<il::TileId>(z+1)) return 2;
    if (map.tile(15,12,0) != 0 || map.tile(16,11,0) != 0) return 3;
    map.setTile(16,12,1,0);
    if (map.tile(16,12,1) != 0 || map.tile(16,12,2) != 3) return 4;
    if (!throws<std::out_of_range>([&]{ map.tile(-1,0,0); }) ||
        !throws<std::out_of_range>([&]{ map.setTile(17,0,0,4); }) ||
        !throws<std::out_of_range>([&]{ map.tile(0,13,0); }) ||
        !throws<std::out_of_range>([&]{ map.tile(0,0,4); }) ||
        !throws<std::out_of_range>([&]{ map.tile(0,0,-1); })) return 5;
    if (!throws<std::invalid_argument>([]{ il::MapGrid bad(0,13); }) ||
        !throws<std::invalid_argument>([]{ il::MapGrid bad(17,257); })) return 6;
    il::MapGrid max(256,256);
    max.setTile(255,255,3,8191);
    if (max.tile(255,255,3) != 8191 || max.tile(255,255,2) != 0) return 7;
    std::cout << "Map grid validation passed\n";
    return 0;
}

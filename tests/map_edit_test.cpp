#include "map_edit.hpp"
#include <stdexcept>
#include <iostream>

#define CHECK(expr) do { if (!(expr)) { std::cerr << "Failed at line " << __LINE__ << '\n'; return 1; } } while(false)

int main() {
    il::MapEdit map(il::MapGrid(5,5), 3);
    CHECK(!map.canUndo() && !map.canRedo());
    CHECK(map.apply({{1,1,0,2},{1,1,0,3},{1,1,1,7}}));
    CHECK(map.grid().tile(1,1,0)==3 && map.grid().tile(1,1,1)==7);
    CHECK(map.undo() && map.grid().tile(1,1,0)==0 && map.grid().tile(1,1,1)==0);
    CHECK(!map.apply({{0,0,0,0}}) && map.canRedo());
    CHECK(map.redo() && map.grid().tile(1,1,0)==3);
    bool caught=false;
    try { map.apply({{0,0,0,8},{5,0,0,9}}); }
    catch (const std::out_of_range&) { caught=true; }
    CHECK(caught && map.grid().tile(0,0,0)==0);
    CHECK(map.rectangle(2,4,2,0,0,9));
    CHECK(map.flood(0,0,0,5));
    CHECK(map.grid().tile(0,4,0)==5 && map.grid().tile(4,0,0)==0);
    CHECK(map.grid().tile(1,1,0)==3 && map.grid().tile(1,1,1)==7);
    CHECK(!map.flood(0,0,0,5));
    CHECK(map.undo() && map.grid().tile(0,4,0)==0);
    CHECK(map.apply({{1,1,0,0}}) && !map.canRedo());
    CHECK(map.undo() && map.grid().tile(1,1,0)==3);
    CHECK(map.redo() && map.grid().tile(1,1,0)==0);
    il::MapEdit bounded(il::MapGrid(1,1),2);
    CHECK(bounded.apply({{0,0,0,1}}));
    CHECK(bounded.apply({{0,0,0,2}}));
    CHECK(bounded.apply({{0,0,0,3}}));
    CHECK(bounded.undo() && bounded.undo() && !bounded.undo());
    CHECK(bounded.grid().tile(0,0,0)==1);
    CHECK(bounded.redo() && bounded.redo() && !bounded.redo());
    CHECK(bounded.grid().tile(0,0,0)==3);
    il::MapEdit large(il::MapGrid(256,256));
    CHECK(large.flood(0,0,3,42));
    CHECK(large.grid().tile(255,255,3)==42);
    CHECK(large.grid().tile(255,255,2)==0);
    CHECK(large.undo() && large.grid().tile(255,255,3)==0);
    std::cout << "Map edit tests passed\n";
}

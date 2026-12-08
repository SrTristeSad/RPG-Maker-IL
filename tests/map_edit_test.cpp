#include "map_edit.hpp"
#include "autotile.hpp"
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
    il::MapEdit shapes(il::MapGrid(7,7));
    CHECK(shapes.ellipse(5,5,1,1,2,11));
    CHECK(shapes.grid().tile(3,1,2)==11 && shapes.grid().tile(3,5,2)==11);
    CHECK(shapes.grid().tile(1,1,2)==0 && shapes.grid().tile(5,5,2)==0);
    CHECK(shapes.grid().tile(3,3,2)==11 && shapes.grid().tile(3,3,1)==0);
    CHECK(!shapes.ellipse(1,1,5,5,2,11));
    CHECK(shapes.undo() && shapes.grid().tile(3,3,2)==0);
    CHECK(shapes.redo() && shapes.grid().tile(3,3,2)==11);
    CHECK(shapes.ellipse(0,0,0,6,0,8));
    for (int y=0;y<7;++y) CHECK(shapes.grid().tile(0,y,0)==8);
    CHECK(shapes.ellipse(6,6,6,6,0,9) && shapes.grid().tile(6,6,0)==9);
    caught=false;
    try { shapes.ellipse(-1,0,3,3,0,15); }
    catch (const std::out_of_range&) { caught=true; }
    CHECK(caught && shapes.grid().tile(1,1,0)==0);
    CHECK(il::ellipseContains(0,0,0,0,0,0));
    CHECK(il::ellipseContains(127,127,0,0,255,255));
    CHECK(!il::ellipseContains(0,0,0,0,255,255));
    il::TileBrush brush(2,2,{10,11,12,13});
    CHECK(brush.at(1,1)==13 && brush.repeated(-1,-1)==13);
    il::MapEdit stamps(il::MapGrid(5,5));
    CHECK(stamps.apply(brush.stamp(stamps.grid(),1,1,2)));
    CHECK(stamps.grid().tile(1,1,2)==10 && stamps.grid().tile(2,2,2)==13);
    CHECK(stamps.grid().tile(2,2,1)==0);
    CHECK(stamps.undo() && stamps.grid().tile(2,2,2)==0);
    CHECK(stamps.redo() && stamps.grid().tile(2,2,2)==13);
    CHECK(stamps.apply(brush.stamp(stamps.grid(),4,4,2)));
    CHECK(stamps.grid().tile(4,4,2)==10);
    CHECK(stamps.rectangle(3,3,0,0,0,brush));
    CHECK(stamps.grid().tile(3,3,0)==13 && stamps.grid().tile(2,1,0)==12);
    CHECK(stamps.ellipse(0,0,4,4,1,brush));
    CHECK(stamps.grid().tile(0,0,1)==0 && stamps.grid().tile(2,2,1)==10);
    CHECK(stamps.flood(1,1,3,brush));
    CHECK(stamps.grid().tile(0,0,3)==13 && stamps.grid().tile(1,1,3)==10);
    CHECK(stamps.undo() && stamps.grid().tile(0,0,3)==0);
    caught=false;
    try { il::TileBrush bad(2,2,{1}); } catch(const std::invalid_argument&) {caught=true;}
    CHECK(caught);
    caught=false;
    try { brush.stamp(stamps.grid(),-1,0,0); } catch(const std::out_of_range&) {caught=true;}
    CHECK(caught);
    il::MapEdit automatic(il::MapGrid(4,4));
    const int a=il::automaticLayer;
    CHECK(automatic.apply({{1,1,a,1}}));
    CHECK(automatic.apply({{1,1,a,1024}}));
    CHECK(automatic.grid().tile(1,1,0)==1 && automatic.grid().tile(1,1,2)==1024);
    CHECK(automatic.apply({{1,1,a,1025}}));
    CHECK(!automatic.apply({{1,1,a,1025}}));
    CHECK(automatic.apply({{1,1,a,1026}}));
    CHECK(automatic.grid().tile(1,1,2)==1025 && automatic.grid().tile(1,1,3)==1026);
    CHECK(automatic.undo() && automatic.grid().tile(1,1,2)==1024);
    CHECK(automatic.redo() && automatic.grid().tile(1,1,3)==1026);
    CHECK(automatic.apply({{1,1,a,2}}));
    CHECK(automatic.grid().tile(1,1,0)==2 && automatic.grid().tile(1,1,3)==1026);
    CHECK(automatic.apply({{1,1,a,0}}));
    CHECK(automatic.grid().tile(1,1,0)==2 && automatic.grid().tile(1,1,2)==0 && automatic.grid().tile(1,1,3)==0);
    CHECK(automatic.undo() && automatic.grid().tile(1,1,3)==1026);
    CHECK(automatic.apply({{1,1,3,2000}}));
    CHECK(automatic.grid().tile(1,1,2)==1025 && automatic.grid().tile(1,1,3)==2000);
    CHECK(automatic.rectangle(0,0,3,3,a,5));
    CHECK(automatic.grid().tile(3,3,0)==5 && automatic.grid().tile(1,1,3)==2000);
    CHECK(automatic.flood(0,0,a,6));
    CHECK(automatic.grid().tile(3,3,0)==6);
    CHECK(automatic.ellipse(0,0,3,3,a,1028));
    CHECK(automatic.grid().tile(1,1,3)==1028);
    CHECK(automatic.undo() && automatic.grid().tile(1,1,3)==2000);
    caught=false;
    try { automatic.apply({{0,0,a,7},{-1,0,a,8}}); }
    catch(const std::out_of_range&) {caught=true;}
    CHECK(caught && automatic.grid().tile(0,0,0)==6);
    il::MapEdit metadata(il::MapGrid(4,4));
    const int reg=il::MapGrid::regionChannel, sh=il::MapGrid::shadowChannel;
    CHECK(metadata.grid().shadowOverride(0,0)==il::MapGrid::autoShadow);
    CHECK(!metadata.grid().contains(0,0,reg));
    CHECK(metadata.rectangle(0,0,2,2,reg,255));
    CHECK(metadata.grid().region(2,2)==255 && metadata.grid().tile(2,2,0)==0);
    CHECK(metadata.flood(0,0,reg,9));
    CHECK(metadata.grid().region(2,2)==9 && metadata.grid().region(3,3)==0);
    CHECK(metadata.undo() && metadata.grid().region(2,2)==255);
    CHECK(metadata.apply({{0,0,0,il::a3TileBase},{0,1,0,il::a3TileBase},{1,1,0,il::a2TileBase}}));
    CHECK(il::effectiveShadow(metadata.grid(),1,1)==5);
    CHECK(metadata.apply({{1,1,sh,0}}));
    CHECK(il::effectiveShadow(metadata.grid(),1,1)==0);
    CHECK(metadata.undo() && il::effectiveShadow(metadata.grid(),1,1)==5);
    CHECK(metadata.redo() && il::effectiveShadow(metadata.grid(),1,1)==0);
    CHECK(metadata.apply({{1,1,sh,il::MapGrid::autoShadow}}));
    CHECK(il::effectiveShadow(metadata.grid(),1,1)==5);
    caught=false;
    try {metadata.apply({{3,3,reg,1},{0,0,reg,256}});} catch(const std::invalid_argument&){caught=true;}
    CHECK(caught && metadata.grid().region(3,3)==0);
    caught=false;
    try {metadata.apply({{0,0,sh,17}});} catch(const std::invalid_argument&){caught=true;}
    CHECK(caught && metadata.grid().shadowOverride(0,0)==il::MapGrid::autoShadow);
    std::cout << "Map edit tests passed\n";
}

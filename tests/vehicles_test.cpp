#include "vehicles.hpp"
#include "save_game.hpp"
#include <iostream>
#define CHECK(e) do{if(!(e)){std::cerr<<"Failed at "<<__LINE__<<'\n';return 1;}}while(false)
int main(){
    using namespace il;
    ProjectDocument doc{Project{"Vehicles",5,4},MapGrid(5,4)};
    for(int y=0;y<4;++y)for(int x=0;x<5;++x)doc.map.setTile(x,y,0,1);
    doc.properties.set(2,static_cast<TileFlags>(blockAll|0x1000));doc.properties.set(3,static_cast<TileFlags>(blockAll|0x2000));
    doc.map.setTile(1,1,0,2);doc.map.setTile(2,1,0,2);doc.map.setTile(3,1,0,3);
    doc.vehicles={{VehicleKind::Boat,{1,{1,1}},"",160},{VehicleKind::Ship,{1,{3,1}},"",120},{VehicleKind::Airship,{1,{4,3}},"",80}};
    validateVehicles(doc.vehicles,mapInfos(doc));
    const auto decoded=decodeProject(encodeProject(doc));CHECK(decoded.vehicles.size()==3&&decoded.vehicles[2].motionMs==80);
    Vehicles fleet(doc.vehicles);GameState state;Player hero({0,1});hero.face(Direction::Right);
    CHECK(fleet.toggle(hero,1,doc.map,doc.properties,{},state)==Boarding::Changed && fleet.aboard()==VehicleKind::Boat);
    CHECK(fleet.step(hero,1,doc.map,doc.properties,Direction::Right,{},state));hero.update(1.f);
    CHECK(hero.cell().x==2&&!fleet.step(hero,1,doc.map,doc.properties,Direction::Right,{},state));
    CHECK(fleet.toggle(hero,1,doc.map,doc.properties,{},state)==Boarding::Blocked);
    auto saved=captureGame(doc,hero,1,Party{},state,&fleet.state());auto loaded=decodeSave(doc,encodeSave(doc,saved));
    CHECK(loaded.vehicles.aboard==VehicleKind::Boat&&loaded.vehicles.positions[0].position.cell.x==2);
    hero.face(Direction::Down);CHECK(fleet.toggle(hero,1,doc.map,doc.properties,{},state)==Boarding::Changed&&!fleet.aboard()&&hero.cell().y==2);
    Player pilot({4,3});CHECK(fleet.toggle(pilot,1,doc.map,doc.properties,{},state)==Boarding::Changed);
    CHECK(fleet.step(pilot,1,doc.map,doc.properties,Direction::Up,{},state));pilot.update(1.f);
    CHECK(fleet.toggle(pilot,1,doc.map,doc.properties,{},state)==Boarding::Changed&&!fleet.aboard());
    CHECK(vehicleTerrain(VehicleKind::Ship,doc.map,doc.properties,{3,1})&&!vehicleTerrain(VehicleKind::Boat,doc.map,doc.properties,{3,1}));
    // New explicit surfaces, terrain metadata independent of navigation.
    const TileId shallow=10,deep=11,falls=12,bridge=1024,roof=1025,dry=13;
    doc.properties.set(shallow,navigationFlags(Navigation::Shallow)|0x7000);
    doc.properties.set(deep,navigationFlags(Navigation::Deep));
    doc.properties.set(falls,navigationFlags(Navigation::Waterfall));
    doc.properties.set(bridge,navigationFlags(Navigation::Dry)|0x1000);
    doc.properties.set(roof,aboveCharacter|0x1000);
    doc.properties.set(dry,navigationFlags(Navigation::NoLanding));
    doc.map.setTile(1,1,0,shallow);doc.map.setTile(2,1,0,deep);doc.map.setTile(3,1,0,falls);
    CHECK(!tilePassable(doc.map,doc.properties,1,1,Direction::Right));
    CHECK(vehicleTerrain(VehicleKind::Boat,doc.map,doc.properties,{1,1}));
    CHECK(vehicleTerrain(VehicleKind::Ship,doc.map,doc.properties,{2,1}));
    CHECK(!vehicleTerrain(VehicleKind::Boat,doc.map,doc.properties,{2,1}));
    CHECK(!vehicleTerrain(VehicleKind::Ship,doc.map,doc.properties,{3,1}));
    doc.map.setTile(1,1,2,bridge);
    CHECK(!vehicleTerrain(VehicleKind::Ship,doc.map,doc.properties,{1,1})&&landTerrain(doc.map,doc.properties,{1,1}));
    doc.map.setTile(1,1,2,roof);
    CHECK(vehicleTerrain(VehicleKind::Boat,doc.map,doc.properties,{1,1}));
    doc.map.setTile(1,1,2,0);
    // Shore direction must allow boarding and disembarking.
    doc.properties.set(1,blockRight);
    fleet.reset();Player shore({0,1});shore.face(Direction::Right);
    CHECK(fleet.toggle(shore,1,doc.map,doc.properties,{},state)==Boarding::Blocked&&!fleet.aboard());
    doc.properties.set(1,0);
    CHECK(fleet.toggle(shore,1,doc.map,doc.properties,{},state)==Boarding::Changed);
    shore.face(Direction::Down);
    doc.properties.set(1,blockUp);
    CHECK(fleet.toggle(shore,1,doc.map,doc.properties,{},state)==Boarding::Blocked&&fleet.aboard());
    CHECK(!fleet.step(shore,2,doc.map,doc.properties,Direction::Right,{},state));
    doc.properties.set(1,0);
    CHECK(fleet.toggle(shore,1,doc.map,doc.properties,{},state)==Boarding::Changed);
    doc.map.setTile(4,2,0,dry);Player air({4,3});
    CHECK(fleet.toggle(air,1,doc.map,doc.properties,{},state)==Boarding::Changed);
    CHECK(fleet.step(air,1,doc.map,doc.properties,Direction::Up,{},state));air.update(1);
    CHECK(fleet.toggle(air,1,doc.map,doc.properties,{},state)==Boarding::Blocked);
    CHECK(fleet.step(air,1,doc.map,doc.properties,Direction::Up,{},state));air.update(1);
    CHECK(fleet.toggle(air,1,doc.map,doc.properties,{},state)==Boarding::Changed);
    std::cout<<"Vehicle tests passed\n";
}


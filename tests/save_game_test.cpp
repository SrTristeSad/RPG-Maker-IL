#include "save_game.hpp"
#include <iostream>
#include <random>
#include <filesystem>
#define CHECK(e) do{if(!(e)){std::cerr<<"Failed at "<<__LINE__<<'\n';return 1;}}while(false)
template<class F> bool rejects(F fn){try{fn();}catch(const std::exception&){return true;}return false;}
int main(){
    using namespace il;
    ProjectDocument doc{Project{"Save test",3,3},MapGrid(3,3)};
    for(int y=0;y<3;++y)for(int x=0;x<3;++x)doc.map.setTile(x,y,0,1);
    doc.database.classes.push_back({1,"Class"});
    doc.database.actors.push_back({1,"Hero","","",1,1,99});
    doc.database.items.push_back({1,"Potion","",0,10,true,ItemScope::OneAlly,10,0});
    WeaponRecord sword;sword.id=1;sword.name="Sword";sword.bonus[2]=20;doc.database.weapons.push_back(sword);
    doc.events.push_back({1,1,{2,1},"NPC"});
    auto party=createParty(doc.database,{1});party.changeGold(73);
    CHECK(party.changeItem(DropKind::Weapon,1,1)&&party.equip(doc.database,0,0,1));
    CHECK(party.changeItem(DropKind::Item,1,3));party.gainExperience(doc.database,100);
    party.actors[0].battler.hp=43;party.actors[0].battler.name="Alexandre";
    GameState state;state.switches[2]=true;state.variables[3]=-42;state.selfSwitches[1][0]=true;
    Player player({1,1});player.face(Direction::Left);
    auto saved=captureGame(doc,player,1,party,state);auto text=encodeSave(doc,saved);auto loaded=decodeSave(doc,text);
    CHECK(loaded.position.cell.x==1 && loaded.facing==Direction::Left && loaded.party.gold==73);
    CHECK(loaded.party.actors[0].battler.name=="Alexandre");
    CHECK(loaded.party.actors[0].weaponId==1 && loaded.party.actors[0].battler.parameters[2]==32 && loaded.party.actors[0].battler.hp==43);
    CHECK(loaded.party.count(DropKind::Item,1)==3 && loaded.party.actors[0].level==2);
    CHECK(loaded.state.switches[2]&&loaded.state.variables[3]==-42&&loaded.state.selfSwitch(1,1)&&loaded.eventPositions.at(1).x==2);
    auto invalid=saved;invalid.party.actors[0].weaponId=999;CHECK(rejects([&]{encodeSave(doc,invalid);}));
    invalid=saved;invalid.position.cell.x=99;CHECK(rejects([&]{encodeSave(doc,invalid);}));
    invalid=saved;invalid.eventPositions.clear();CHECK(rejects([&]{encodeSave(doc,invalid);}));
    CHECK(rejects([&]{decodeSave(doc,text.substr(0,text.size()/2));}));
    CHECK(rejects([&]{decodeSave(doc,std::string(2*1024*1024+1,' '));}));
    auto other=doc;other.project.title="Other";CHECK(rejects([&]{decodeSave(other,text);}));
    auto dir=std::filesystem::temp_directory_path()/("il-save-test-"+std::to_string(std::random_device{}()));
    CHECK(std::filesystem::create_directory(dir));
    struct Cleanup{std::filesystem::path path;~Cleanup(){std::error_code ec;std::filesystem::remove_all(path,ec);}} cleanup{dir};
    const auto path=dir/"slot.json";writeSave(path,doc,saved);CHECK(readSave(path,doc).party.gold==73);
    saved.party.gold=74;writeSave(path,doc,saved);CHECK(readSave(path,doc).party.gold==74);
    CHECK(rejects([&]{writeSave(path,doc,invalid);})&&readSave(path,doc).party.gold==74);
    CHECK(saved.party.changeMember(doc.database,1,false));
    auto reserveSave=decodeSave(doc,encodeSave(doc,saved));
    CHECK(reserveSave.party.actors.empty() && reserveSave.party.reserves.at(1).weaponId==1);
    CHECK(reserveSave.party.changeMember(doc.database,1,true)&&reserveSave.party.actors[0].battler.hp==43);
    doc.maps.push_back({2,1,"Second map",MapGrid(3,3)});doc.nextMapId=3;
    for(int y=0;y<3;++y)for(int x=0;x<3;++x)doc.maps[0].grid.setTile(x,y,0,1);
    doc.properties.set(1,blockAll);
    const auto profile=createTilesetProfile(doc,"Passable");
    assignMapTileset(doc,2,profile);
    auto second=captureGame(doc,player,2,saved.party,state);
    CHECK(decodeSave(doc,encodeSave(doc,second)).position.map==2);
    assignMapTileset(doc,2,0);
    CHECK(rejects([&]{encodeSave(doc,second);}));
    std::cout<<"Save tests passed\n";
}


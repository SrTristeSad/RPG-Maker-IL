#include "project_io.hpp"
#include "save_game.hpp"
#include "battle.hpp"
#include "shop.hpp"
#include <array>
#include <chrono>
#include <filesystem>
#include <iostream>
#include <queue>
#include <set>
#include <stdexcept>

#define CHECK(e) do { if (!(e)) throw std::runtime_error("Alpha demo check failed at line " + std::to_string(__LINE__)); } while (false)
namespace {
using namespace il;
constexpr std::array<Direction,4> directions{Direction::Down,Direction::Left,Direction::Right,Direction::Up};
bool same(Cell a,Cell b){return a.x==b.x&&a.y==b.y;}
const MapGrid& map(const ProjectDocument& d,MapId id){
    if(id==initialMapId)return d.map;
    for(const auto& m:d.maps)if(m.id==id)return m.grid;
    throw std::runtime_error("Missing map");
}
// Find a legal walking route, not through NPCs or unintended touch portals.
void walk(const ProjectDocument& d,MapId id,Player& player,Cell goal,const GameState& state,const Vehicles& vehicles){
    const auto& grid=map(d,id);const auto& flags=mapProperties(d,id);
    struct Node {Cell cell;std::vector<Direction> steps;};
    std::queue<Node> queue;queue.push({player.cell(),{}});
    std::set<std::pair<int,int>> visited{{player.cell().x,player.cell().y}};
    while(!queue.empty()){
        auto node=std::move(queue.front());queue.pop();
        if(same(node.cell,goal)){
            for(auto dir:node.steps){CHECK(player.step(grid,flags,dir));player.update(1.f);}
            CHECK(same(player.cell(),goal));return;
        }
        for(auto dir:directions){
            const auto p=adjacentCell(node.cell,dir);
            if(!canStep(grid,flags,node.cell.x,node.cell.y,dir)||eventBlocks(d.events,id,p,state)||vehicles.occupied(id,p,false))continue;
            const auto* event=eventAt(d.events,id,p);
            if(event&&eventTriggered(*event,state,EventTrigger::Touch)&&!same(p,goal))continue;
            if(!visited.emplace(p.x,p.y).second)continue;
            auto steps=node.steps;steps.push_back(dir);queue.push({p,std::move(steps)});
        }
    }
    throw std::runtime_error("Unreachable demo destination");
}
void messages(EventSequence& seq){
    for(int i=0;i<16&&!seq.message.empty();++i)seq.dismissMessage();
    CHECK(seq.message.empty());
}
const MapEvent& action(const ProjectDocument& d,MapId id,Player& player,Direction dir,const GameState& state,EventId expected){
    player.face(dir);
    const auto* e=actionEvent(d.events,id,player.cell(),dir,state);
    CHECK(e&&e->id==expected);return *e;
}
const MapEvent& touch(const ProjectDocument& d,MapId id,Cell c,const GameState& state){
    const auto* e=eventAt(d.events,id,c);CHECK(e&&eventTriggered(*e,state,EventTrigger::Touch));return *e;
}
void transfer(const ProjectDocument& d,MapId& id,Player& player,EventSequence& seq,const Vehicles& vehicles,MapId expected,Cell cell){
    const auto target=seq.takeTransfer();CHECK(target&&target->map==expected&&same(target->cell,cell)&&!vehicles.aboard());
    CHECK(landTerrain(map(d,expected),mapProperties(d,expected),cell));
    CHECK(!eventBlocks(d.events,expected,cell,seq.state)&&!vehicles.occupied(expected,cell,false));
    id=expected;player=Player(cell);
}
}
int main(int argc,char** argv){
    try{
        CHECK(argc==2);
        auto d=loadProject(std::filesystem::u8path(argv[1]));
        CHECK(d.maps.size()==2&&d.events.size()==10&&d.artCredits.size()==4&&d.playerStart);
        CHECK(mapTilesetId(d,1)==0&&mapTilesetId(d,2)==0&&mapTilesetId(d,3)==1);
        for(const auto& credit:d.artCredits)CHECK(credit.license=="CC0-1.0"&&!credit.documents.empty());
        const auto again=decodeProject(encodeProject(d));CHECK(again.artCredits==d.artCredits&&again.sheets==d.sheets&&again.maps.size()==2);
        CHECK(again.tilesetProfiles.front().sheets==d.tilesetProfiles.front().sheets);
        auto party=createParty(d.database,initialParty(d));party.changeGold(d.database.system.startingGold);
        EventSequence seq;seq.dataReader=[&](const GameDataQuery& q){return readPartyData(d.database,party,q);};
        seq.rewardHandler=[&](const EventCommand& c){
            switch(c.kind){
                case CommandKind::ChangeGold:party.changeGold(c.value);return true;
                case CommandKind::ChangeItem:return party.changeItem(DropKind::Item,c.index,c.value);
                case CommandKind::ChangeArmor:return party.changeItem(DropKind::Armor,c.index,c.value);
                case CommandKind::RecoverAll:return party.recoverAll(c.index);
                default:return false;
            }
        };
        Vehicles vehicles(d.vehicles);
        MapId id=d.playerStart->map;Player player(d.playerStart->cell);
        CHECK(landTerrain(map(d,id),mapProperties(d,id),player.cell()));
        seq.begin(action(d,id,player,Direction::Up,seq.state,1));messages(seq);
        CHECK(!seq.active()&&seq.state.switches[1]&&party.count(DropKind::Item,1)==2);
        seq.begin(action(d,id,player,Direction::Up,seq.state,1));messages(seq);
        CHECK(!seq.active()&&!seq.state.switches[3]&&party.count(DropKind::Item,1)==2);
        // Buy supplies at the actual merchant; verify healing and starting gear.
        walk(d,id,player,{11,8},seq.state,vehicles);
        seq.begin(action(d,id,player,Direction::Up,seq.state,2));messages(seq);
        CHECK(seq.shopRequest&&seq.shopRequest->goods.size()==3);
        CHECK(buyGoods(d.database,party,seq.shopRequest->goods[0],1)&&party.gold==25);
        CHECK(seq.finishShop()&&!seq.active());
        CHECK(party.changeHp(1,-30,false)&&party.useItem(d.database,1,0)&&party.actors.front().battler.hp==110);
        walk(d,id,player,{23,8},seq.state,vehicles);
        seq.begin(touch(d,id,player.cell(),seq.state));transfer(d,id,player,seq,vehicles,2,{1,8});
        walk(d,id,player,{10,8},seq.state,vehicles);
        const auto& river=map(d,id);const auto& flags=mapProperties(d,id);
        CHECK(!canStep(river,flags,10,8,Direction::Right));
        CHECK(vehicleTerrain(VehicleKind::Boat,river,flags,{11,8}));
        CHECK(!vehicleTerrain(VehicleKind::Boat,river,flags,{12,1}));
        player.face(Direction::Right);
        CHECK(vehicles.toggle(player,id,river,flags,d.events,seq.state)==Boarding::Changed&&vehicles.aboard());
        for(int x=12;x<=14;++x){CHECK(vehicles.step(player,id,river,flags,Direction::Right,d.events,seq.state));player.update(1.f);CHECK(player.cell().x==x);}
        CHECK(vehicles.toggle(player,id,river,flags,d.events,seq.state)==Boarding::Changed&&!vehicles.aboard()&&same(player.cell(),{15,8}));
        walk(d,id,player,{24,7},seq.state,vehicles);
        seq.begin(touch(d,id,player.cell(),seq.state));transfer(d,id,player,seq,vehicles,3,{8,10});
        walk(d,id,player,{2,7},seq.state,vehicles);
        seq.begin(action(d,id,player,Direction::Up,seq.state,10));messages(seq);
        CHECK(seq.state.selfSwitch(10,1)&&party.count(DropKind::Armor,1)==1);
        CHECK(party.equip(d.database,0,3,1)&&party.actors.front().armorIds[2]==1);
        seq.begin(action(d,id,player,Direction::Up,seq.state,10));messages(seq);
        CHECK(party.count(DropKind::Armor,1)==0); // cannot farm chest
        walk(d,id,player,{8,5},seq.state,vehicles);
        seq.begin(action(d,id,player,Direction::Up,seq.state,9));messages(seq);
        CHECK(seq.battleRequest&&seq.battleRequest->troopId==1);
        Battle battle(d.database,party,seq.battleRequest->troopId,17,true);
        for(int i=0;i<30&&battle.result()==BattleResult::Ongoing;++i)CHECK(battle.act(BattleAction::Attack,0));
        CHECK(battle.result()==BattleResult::Victory&&seq.finishBattle(1));messages(seq);
        CHECK(seq.state.switches[2]&&party.count(DropKind::Item,2)==1&&party.gold==50);
        // Persist a mid-quest save, including a moved boat and equipment.
        const auto state=captureGame(d,player,id,party,seq.state,&vehicles.state());
        const auto restored=decodeSave(d,encodeSave(d,state));
        CHECK(restored.position.map==3&&restored.state.switches[2]&&restored.state.selfSwitch(10,1));
        CHECK(restored.party.actors.front().armorIds[2]==1&&restored.party.count(DropKind::Item,2)==1);
        CHECK(restored.vehicles.positions.size()==1&&same(restored.vehicles.positions.front().position.cell,{14,8}));
        party=restored.party;seq.state=restored.state;vehicles.restore(restored.vehicles);player=Player(restored.position.cell);player.face(restored.facing);
        walk(d,id,player,{8,11},seq.state,vehicles);
        seq.begin(touch(d,id,player.cell(),seq.state));transfer(d,id,player,seq,vehicles,2,{24,8});
        // Return on foot across the bridge, not by moving the boat back.
        walk(d,id,player,{15,14},seq.state,vehicles);
        for(int x=15;x>=11;--x){CHECK(player.step(river,flags,Direction::Left));player.update(1.f);CHECK(player.cell().x==x-1);}
        CHECK(same(player.cell(),{10,14}));
        walk(d,id,player,{0,8},seq.state,vehicles);
        seq.begin(touch(d,id,player.cell(),seq.state));transfer(d,id,player,seq,vehicles,1,{22,8});
        walk(d,id,player,{5,8},seq.state,vehicles);
        seq.begin(action(d,id,player,Direction::Up,seq.state,1));messages(seq);
        CHECK(seq.state.switches[3]&&party.count(DropKind::Item,2)==0&&party.gold==150);
        seq.begin(action(d,id,player,Direction::Up,seq.state,1));messages(seq);CHECK(party.gold==150);
        std::cout<<"Alpha example: quest, shop, battle, boat, bridge, equipment, save and replay protection passed\n";
        return 0;
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}

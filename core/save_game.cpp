#include "save_game.hpp"
#include <nlohmann/json.hpp>
#include <algorithm>
#include <fstream>
#include <set>
#include <tuple>
#include <random>
#include <stdexcept>
#include <limits>
namespace il {
namespace {
using Json=nlohmann::json;
constexpr std::size_t maxSaveBytes=2*1024*1024;
constexpr long long maxStoredMoney=999999999,maxStoredExp=999999999;
long long integer(const Json& v,long long low,long long high){
    if(!v.is_number_integer() || (v.is_number_unsigned() && v.get<std::uint64_t>()>static_cast<std::uint64_t>(high)))
        throw std::invalid_argument("Invalid save integer");
    const auto n=v.get<long long>();if(n<low || n>high)throw std::invalid_argument("Save integer out of range");
    return n;
}
const MapGrid& grid(const ProjectDocument& doc,MapId map){
    if(map==initialMapId)return doc.map;
    for(const auto& entry:doc.maps)if(entry.id==map)return entry.grid;
    throw std::invalid_argument("Save refers to unknown map");
}
bool inBounds(const MapGrid& map,Cell c){return c.x>=0 && c.y>=0 && c.x<map.width() && c.y<map.height();}
bool knownItem(const Database& db,DropKind kind,RecordId id){
    switch(kind){case DropKind::Item:return findItem(db,id)!=nullptr;case DropKind::Weapon:return findWeapon(db,id)!=nullptr;case DropKind::Armor:return findArmor(db,id)!=nullptr;}
    return false;
}
void validate(const ProjectDocument& doc,const SaveGame& save){
    const auto& map=grid(doc,save.position.map);
    if(!inBounds(map,save.position.cell)||!directionBit(save.facing))throw std::invalid_argument("Invalid saved player position");
    bool passable=false;for(auto dir:{Direction::Down,Direction::Left,Direction::Right,Direction::Up})
        if(tilePassable(map,mapProperties(doc,save.position.map),save.position.cell.x,save.position.cell.y,dir))passable=true;
    validateVehicleState(doc.vehicles,mapInfos(doc),save.vehicles,save.position);
    if(save.vehicles.aboard){
        if(!vehicleTerrain(*save.vehicles.aboard,map,mapProperties(doc,save.position.map),save.position.cell))throw std::invalid_argument("Saved vehicle terrain invalid");
    }else if(!passable)throw std::invalid_argument("Saved player tile blocked");
    if(save.party.actors.size()>maxPartySize || save.party.gold<0 || save.party.gold>maxStoredMoney)throw std::invalid_argument("Invalid saved party");
    std::set<RecordId> seen;
    const auto validateActor=[&](const PartyActor& a){
        const auto* def=findActor(doc.database,a.battler.id);
        if(!def || !seen.insert(def->id).second || a.level<1 || a.level>def->maxLevel || a.exp<0 || a.exp>maxStoredExp)
            throw std::invalid_argument("Invalid saved actor");
        if(a.battler.name!=def->name && !validInputName(a.battler.name,32))throw std::invalid_argument("Invalid saved actor name");
        auto equipped=*def;equipped.weaponId=a.weaponId;equipped.armorIds=a.armorIds;
        const auto p=actorParameters(doc.database,equipped,a.level);
        if(a.battler.hp<0 || a.battler.hp>p[0] || a.battler.mp<0 || a.battler.mp>p[1] || a.battler.tp<0 || a.battler.tp>100)
            throw std::invalid_argument("Invalid saved actor resources");
        for(const auto& [id,turns]:a.battler.states)if(!findState(doc.database,id) || turns<1 || turns>999)
            throw std::invalid_argument("Invalid saved state");
    };
    for(const auto& a:save.party.actors)validateActor(a);
    if(save.party.reserves.size()>maxRecordId)throw std::invalid_argument("Too many saved reserves");
    for(const auto& [id,a]:save.party.reserves){
        if(id!=a.battler.id)throw std::invalid_argument("Invalid reserve ID");validateActor(a);
    }
    for(const auto& [key,count]:save.party.inventory)
        if(!knownItem(doc.database,key.first,key.second) || count<1 || count>maxInventoryCount)
            throw std::invalid_argument("Invalid saved inventory");
    for(int i=1;i<=maxGameValues;++i)if(save.state.variables[i]<-maxGameNumber||save.state.variables[i]>maxGameNumber)
        throw std::invalid_argument("Invalid saved variable");
    std::set<EventId> eventIds;std::set<std::tuple<MapId,int,int>> occupied;
    if(save.eventPositions.size()!=doc.events.size())throw std::invalid_argument("Save event layout differs from project");
    for(const auto& e:doc.events){
        eventIds.insert(e.id);const auto it=save.eventPositions.find(e.id);
        if(it==save.eventPositions.end() || !inBounds(grid(doc,e.map),it->second) ||
            !occupied.emplace(e.map,it->second.x,it->second.y).second)throw std::invalid_argument("Invalid saved event position");
    }
    for(const auto& [id,flags]:save.state.selfSwitches)if(!eventIds.count(id))throw std::invalid_argument("Unknown saved self switch event");
}
struct TemporaryDirectory{
    std::filesystem::path path;
    explicit TemporaryDirectory(const std::filesystem::path& parent){
        std::random_device random;
        for(int i=0;i<16;++i){auto candidate=parent/(".il-save-"+std::to_string(random())+"-"+std::to_string(random()));
            if(std::filesystem::create_directory(candidate)){path=std::move(candidate);return;}}
        throw std::runtime_error("Cannot create save temporary directory");
    }
    ~TemporaryDirectory(){if(!path.empty()){std::error_code error;std::filesystem::remove_all(path,error);}}
};
}
SaveGame captureGame(const ProjectDocument& doc,const Player& player,MapId map,const Party& party,const GameState& state,const VehicleState* vehicles){
    if(player.moving())throw std::invalid_argument("Cannot save while moving");
    SaveGame save{{map,player.cell()},player.facing(),party,state,{}};
    for(const auto& e:doc.events)save.eventPositions.emplace(e.id,e.cell);
    save.vehicles=vehicles?*vehicles:initialVehicles(doc.vehicles);
    validate(doc,save);return save;
}
std::string encodeSave(const ProjectDocument& doc,const SaveGame& save){
    validate(doc,save);
    Json actors=Json::array(),inventory=Json::array(),switches=Json::array(),variables=Json::array(),local=Json::array(),positions=Json::array();
    Json reserves=Json::array();
    const auto encodeActor=[](const PartyActor& a){
        Json states=Json::array();for(const auto& [id,turns]:a.battler.states)states.push_back(Json::array({id,turns}));
        return Json{{"id",a.battler.id},{"name",a.battler.name},{"level",a.level},{"exp",a.exp},{"hp",a.battler.hp},{"mp",a.battler.mp},{"tp",a.battler.tp},
            {"weapon",a.weaponId},{"armors",a.armorIds},{"states",std::move(states)}};
    };
    for(const auto& a:save.party.actors)actors.push_back(encodeActor(a));
    for(const auto& [id,a]:save.party.reserves)reserves.push_back(encodeActor(a));
    for(const auto& [key,count]:save.party.inventory)inventory.push_back(Json::array({static_cast<int>(key.first),key.second,count}));
    for(int i=1;i<=maxGameValues;++i){
        if(save.state.switches[i])switches.push_back(i);
        if(save.state.variables[i])variables.push_back(Json::array({i,save.state.variables[i]}));
    }
    for(const auto& [id,flags]:save.state.selfSwitches)local.push_back(Json::array({id,flags}));
    for(const auto& [id,cell]:save.eventPositions)positions.push_back(Json::array({id,cell.x,cell.y}));
    Json root={{"format","rpg-maker-il-save"},{"version",1},{"projectTitle",doc.project.title},
        {"position",Json::array({save.position.map,save.position.cell.x,save.position.cell.y,static_cast<int>(save.facing)})},
        {"gold",save.party.gold},{"actors",std::move(actors)},{"reserves",std::move(reserves)},{"inventory",std::move(inventory)},{"switches",std::move(switches)},
        {"variables",std::move(variables)},{"selfSwitches",std::move(local)},{"eventPositions",std::move(positions)}};
    Json vehicles=Json::array();
    for(const auto& v:save.vehicles.positions)vehicles.push_back(Json::array({static_cast<int>(v.kind),v.position.map,v.position.cell.x,v.position.cell.y,static_cast<int>(v.facing)}));
    root["vehicles"]=std::move(vehicles);
    root["aboard"]=save.vehicles.aboard?static_cast<int>(*save.vehicles.aboard):-1;
    auto text=root.dump();if(text.size()>maxSaveBytes)throw std::invalid_argument("Save too large");return text;
}
SaveGame decodeSave(const ProjectDocument& doc,std::string_view text){
    if(text.size()>maxSaveBytes)throw std::invalid_argument("Save too large");
    const auto root=Json::parse(text.begin(),text.end(),[](int depth,Json::parse_event_t,Json&){if(depth>24)throw std::invalid_argument("Save nesting too deep");return true;});
    if(root.at("format")!="rpg-maker-il-save" || integer(root.at("version"),1,1)!=1 || root.at("projectTitle")!=doc.project.title)
        throw std::invalid_argument("Incompatible save");
    auto list=[&](const char* name,std::size_t max)->const Json&{
        const auto& rows=root.at(name);if(!rows.is_array()||rows.size()>max)throw std::invalid_argument("Invalid save array");return rows;};
    auto tuple=[](const Json& row,std::size_t size){if(!row.is_array()||row.size()!=size)throw std::invalid_argument("Invalid save record");};
    auto record=[](const Json& v){return static_cast<RecordId>(integer(v,1,maxRecordId));};
    auto event=[](const Json& v){return static_cast<EventId>(integer(v,1,std::numeric_limits<EventId>::max()));};
    SaveGame save;const auto& p=list("position",4);tuple(p,4);
    save.position={static_cast<MapId>(integer(p.at(0),1,maxMapId)),{static_cast<int>(integer(p.at(1),0,255)),static_cast<int>(integer(p.at(2),0,255))}};
    save.facing=static_cast<Direction>(integer(p.at(3),0,3));save.party.gold=integer(root.at("gold"),0,maxStoredMoney);
    const auto decodeActor=[&](const Json& row){
        const auto id=record(row.at("id"));const auto* def=findActor(doc.database,id);if(!def)throw std::invalid_argument("Unknown actor");
        PartyActor a;a.battler.id=id;a.battler.name=row.contains("name")?row.at("name").get<std::string>():def->name;a.level=static_cast<int>(integer(row.at("level"),1,def->maxLevel));a.exp=integer(row.at("exp"),0,maxStoredExp);
        a.weaponId=static_cast<RecordId>(integer(row.at("weapon"),0,maxRecordId));const auto& armor=row.at("armors");tuple(armor,4);
        for(int i=0;i<4;++i)a.armorIds[i]=static_cast<RecordId>(integer(armor.at(i),0,maxRecordId));
        auto equipped=*def;equipped.weaponId=a.weaponId;equipped.armorIds=a.armorIds;
        a.battler.parameters=actorParameters(doc.database,equipped,a.level);
        a.battler.combat=findClass(doc.database,def->classId)->combat;
        a.battler.hp=static_cast<int>(integer(row.at("hp"),0,a.battler.parameters[0]));a.battler.mp=static_cast<int>(integer(row.at("mp"),0,a.battler.parameters[1]));a.battler.tp=static_cast<int>(integer(row.at("tp"),0,100));
        const auto& states=row.at("states");if(!states.is_array()||states.size()>maxRecordId)throw std::invalid_argument("Invalid states");
        for(const auto& entry:states){tuple(entry,2);if(!a.battler.states.emplace(record(entry.at(0)),static_cast<int>(integer(entry.at(1),1,999))).second)throw std::invalid_argument("Duplicate state");}
        return a;
    };
    for(const auto& row:list("actors",maxPartySize))save.party.actors.push_back(decodeActor(row));
    if(root.contains("reserves"))for(const auto& row:list("reserves",maxRecordId)){
        auto a=decodeActor(row);const auto id=a.battler.id;
        if(!save.party.reserves.emplace(id,std::move(a)).second)throw std::invalid_argument("Duplicate reserve");
    }
    for(const auto& row:list("inventory",maxRecordId*3)){
        tuple(row,3);const auto key=std::make_pair(static_cast<DropKind>(integer(row.at(0),0,2)),record(row.at(1)));
        if(!save.party.inventory.emplace(key,static_cast<int>(integer(row.at(2),1,maxInventoryCount))).second)throw std::invalid_argument("Duplicate inventory record");
    }
    for(const auto& row:list("switches",maxGameValues)){const auto i=integer(row,1,maxGameValues);if(save.state.switches[i])throw std::invalid_argument("Duplicate switch");save.state.switches[i]=true;}
    std::set<int> seenVariables;
    for(const auto& row:list("variables",maxGameValues)){tuple(row,2);const auto i=static_cast<int>(integer(row.at(0),1,maxGameValues));
        if(!seenVariables.insert(i).second)throw std::invalid_argument("Duplicate variable");save.state.variables[i]=static_cast<int>(integer(row.at(1),-maxGameNumber,maxGameNumber));}
    for(const auto& row:list("selfSwitches",maxEvents)){tuple(row,2);tuple(row.at(1),4);std::array<bool,4> flags{};
        for(int i=0;i<4;++i)flags[i]=row.at(1).at(i).get<bool>();if(!save.state.selfSwitches.emplace(event(row.at(0)),flags).second)throw std::invalid_argument("Duplicate self switch");}
    for(const auto& row:list("eventPositions",maxEvents)){tuple(row,3);Cell cell{static_cast<int>(integer(row.at(1),0,255)),static_cast<int>(integer(row.at(2),0,255))};
        if(!save.eventPositions.emplace(event(row.at(0)),cell).second)throw std::invalid_argument("Duplicate event position");}
    if(root.contains("vehicles")){
        for(const auto& row:list("vehicles",3)){
            tuple(row,5);save.vehicles.positions.push_back({static_cast<VehicleKind>(integer(row.at(0),0,2)),
                {static_cast<MapId>(integer(row.at(1),1,maxMapId)),{static_cast<int>(integer(row.at(2),0,255)),static_cast<int>(integer(row.at(3),0,255))}},
                static_cast<Direction>(integer(row.at(4),0,3))});
        }
        const auto aboard=integer(root.at("aboard"),-1,2);if(aboard>=0)save.vehicles.aboard=static_cast<VehicleKind>(aboard);
    }else save.vehicles=initialVehicles(doc.vehicles);
    validate(doc,save);return save;
}
void writeSave(const std::filesystem::path& path,const ProjectDocument& doc,const SaveGame& save){
    const auto text=encodeSave(doc,save);const auto absolute=std::filesystem::absolute(path);
    if(path.filename().empty())throw std::invalid_argument("Missing save file name");
    TemporaryDirectory temp(absolute.parent_path());const auto file=temp.path/"save.tmp";
    std::ofstream out(file,std::ios::binary|std::ios::trunc);if(!out)throw std::runtime_error("Cannot open temporary save");
    out.write(text.data(),static_cast<std::streamsize>(text.size()));out.close();if(!out)throw std::runtime_error("Cannot write save");
    std::filesystem::rename(file,absolute);
}
SaveGame readSave(const std::filesystem::path& path,const ProjectDocument& doc){
    std::ifstream in(path,std::ios::binary|std::ios::ate);if(!in)throw std::runtime_error("Cannot open save slot");
    const auto size=in.tellg();if(size<0 || size>static_cast<std::streamoff>(maxSaveBytes))throw std::invalid_argument("Save too large");
    std::string text(static_cast<std::size_t>(size),'\0');in.seekg(0);in.read(text.data(),static_cast<std::streamsize>(text.size()));
    if(!in)throw std::runtime_error("Cannot read save");return decodeSave(doc,text);
}
}


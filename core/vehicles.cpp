#include "vehicles.hpp"
#include <algorithm>
#include <set>
#include <tuple>
#include <stdexcept>
namespace il {
namespace {
bool same(Cell a,Cell b){return a.x==b.x&&a.y==b.y;}
bool validKind(VehicleKind k){return static_cast<int>(k)>=0&&static_cast<int>(k)<=2;}
bool bounds(const std::vector<MapInfo>& maps,PlayerStart p){
    for(const auto& m:maps)if(m.id==p.map)return p.cell.x>=0&&p.cell.y>=0&&p.cell.x<m.width&&p.cell.y<m.height;
    return false;
}
bool samePosition(PlayerStart a,PlayerStart b){return a.map==b.map&&same(a.cell,b.cell);}
Direction opposite(Direction d){
    switch(d){case Direction::Down:return Direction::Up;case Direction::Up:return Direction::Down;
        case Direction::Left:return Direction::Right;case Direction::Right:return Direction::Left;}
    return d;
}
}
void validateVehicles(const std::vector<VehicleDefinition>& defs,const std::vector<MapInfo>& maps){
    if(defs.size()>3)throw std::invalid_argument("Too many vehicles");
    std::set<VehicleKind> kinds;std::set<std::tuple<MapId,int,int>> positions;std::size_t bytes=0;
    for(const auto& v:defs){
        if(!validKind(v.kind)||!kinds.insert(v.kind).second||!bounds(maps,v.start)||
           !positions.emplace(v.start.map,v.start.cell.x,v.start.cell.y).second||
           v.motionMs<80||v.motionMs>2000||v.png.size()>maxTilesetBytes-bytes)
            throw std::invalid_argument("Invalid vehicle configuration");
        if(!v.png.empty())characterSheetSize(v.png);
        bytes+=v.png.size();
    }
}
VehicleState initialVehicles(const std::vector<VehicleDefinition>& defs){
    VehicleState state;for(const auto& v:defs)state.positions.push_back({v.kind,v.start,Direction::Down});return state;
}
void validateVehicleState(const std::vector<VehicleDefinition>& defs,const std::vector<MapInfo>& maps,const VehicleState& state,PlayerStart player){
    if(state.positions.size()!=defs.size())throw std::invalid_argument("Saved vehicle layout differs from project");
    std::set<VehicleKind> kinds;std::set<std::tuple<MapId,int,int>> positions;bool mounted=!state.aboard;
    for(const auto& v:state.positions){
        if(!validKind(v.kind)||!kinds.insert(v.kind).second||!bounds(maps,v.position)||!directionBit(v.facing)||
           !positions.emplace(v.position.map,v.position.cell.x,v.position.cell.y).second||
           std::none_of(defs.begin(),defs.end(),[&](const auto& d){return d.kind==v.kind;}))
            throw std::invalid_argument("Invalid saved vehicle");
        if(state.aboard==v.kind){if(!samePosition(player,v.position))throw std::invalid_argument("Player is not aboard saved vehicle");mounted=true;}
    }
    if(!mounted)throw std::invalid_argument("Unknown mounted vehicle");
}
bool vehicleTerrain(VehicleKind kind,const MapGrid& grid,const TileProperties& properties,Cell cell){
    if(!validKind(kind)||!grid.contains(cell.x,cell.y,0))return false;
    if(kind==VehicleKind::Airship)return true;
    const auto surface=navigationSurface(grid,properties,cell.x,cell.y);
    return surface==Navigation::Shallow||(kind==VehicleKind::Ship&&surface==Navigation::Deep);
}
bool landTerrain(const MapGrid& grid,const TileProperties& properties,Cell cell){
    const auto surface=navigationSurface(grid,properties,cell.x,cell.y);
    if(waterSurface(surface))return false;
    for(auto dir:{Direction::Down,Direction::Left,Direction::Right,Direction::Up})
        if(tilePassable(grid,properties,cell.x,cell.y,dir))return true;
    return false;
}
VehiclePosition* Vehicles::mounted() noexcept{
    if(!state_.aboard)return nullptr;
    for(auto& v:state_.positions)if(v.kind==*state_.aboard)return &v;return nullptr;
}
bool Vehicles::occupied(MapId map,Cell cell,bool includeAirship)const noexcept{
    for(const auto& v:state_.positions)if(v.position.map==map&&same(cell,v.position.cell)&&(includeAirship||v.kind!=VehicleKind::Airship))return true;
    return false;
}
Boarding Vehicles::toggle(Player& player,MapId map,const MapGrid& grid,const TileProperties& properties,const std::vector<MapEvent>& events,const GameState& state){
    if(player.moving())return Boarding::Blocked;
    if(auto* v=mounted()){
        const bool air=v->kind==VehicleKind::Airship;
        const auto next=air?player.cell():adjacentCell(player.cell(),player.facing());
        if(v->position.map!=map||!same(v->position.cell,player.cell()))return Boarding::Blocked;
        if(!landTerrain(grid,properties,next)||eventBlocks(events,map,next,state))return Boarding::Blocked;
        if(air&&navigationSurface(grid,properties,next.x,next.y)==Navigation::NoLanding)return Boarding::Blocked;
        if(!air&&(!tilePassable(grid,properties,next.x,next.y,opposite(player.facing()))||occupied(map,next)))return Boarding::Blocked;
        const auto face=player.facing();player=Player(next);player.face(face);
        state_.aboard.reset();return Boarding::Changed;
    }
    for(auto& v:state_.positions){
        if(v.position.map!=map)continue;
        const bool air=v.kind==VehicleKind::Airship;
        const auto target=air?player.cell():adjacentCell(player.cell(),player.facing());
        if(!same(target,v.position.cell))continue;
        if(!vehicleTerrain(v.kind,grid,properties,target)||eventBlocks(events,map,target,state))return Boarding::Blocked;
        if(air) {
            if(!landTerrain(grid,properties,target)||navigationSurface(grid,properties,target.x,target.y)==Navigation::NoLanding)
                return Boarding::Blocked;
        } else if(!landTerrain(grid,properties,player.cell())||
                  !tilePassable(grid,properties,player.cell().x,player.cell().y,player.facing()))return Boarding::Blocked;
        const auto face=player.facing();player=Player(target);player.face(face);v.facing=face;
        state_.aboard=v.kind;return Boarding::Changed;
    }
    return Boarding::None;
}
bool Vehicles::step(Player& player,MapId map,const MapGrid& grid,const TileProperties& properties,Direction direction,const std::vector<MapEvent>& events,const GameState& state){
    auto* v=mounted();if(!v||player.moving()||v->position.map!=map||!same(v->position.cell,player.cell())||!directionBit(direction))return false;
    player.face(direction);v->facing=direction;
    const auto next=adjacentCell(player.cell(),direction);
    if(!vehicleTerrain(v->kind,grid,properties,next)||occupied(map,next))return false;
    if(v->kind!=VehicleKind::Airship&&eventBlocks(events,map,next,state))return false;
    const auto def=std::find_if(definitions_.begin(),definitions_.end(),[&](const auto& d){return d.kind==v->kind;});
    if(def==definitions_.end()||!player.vehicleStep(grid,direction,def->motionMs))return false;
    v->position.cell=player.cell();return true;
}
}


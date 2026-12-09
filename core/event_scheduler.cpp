#include "event_scheduler.hpp"
#include <algorithm>
#include <set>
#include <array>
#include <cstdlib>
namespace il {
void ParallelEvents::tick(const std::vector<MapEvent>& events,MapId map,int elapsedMs){
    if(map_!=map){running_.clear();map_=map;}
    std::set<EventId> active;
    for(const auto& e:events){
        if(e.map!=map || !eventTriggered(e,state_,EventTrigger::Parallel))continue;
        const auto* page=activePage(e,state_);
        active.insert(e.id);
        auto it=running_.find(e.id);
        if(it!=running_.end() && it->second.page!=page){running_.erase(it);it=running_.end();}
        if(it==running_.end())it=running_.try_emplace(e.id,page,state_,common_).first;
        auto& seq=it->second.sequence;
        seq.dataReader=dataReader;
        if(seq.active())seq.tick(std::clamp(elapsedMs,0,1000));
        else seq.begin(e);
    }
    for(auto it=running_.begin();it!=running_.end();){
        if(!active.count(it->first))it=running_.erase(it);else ++it;
    }
}
namespace {
bool same(Cell a,Cell b){return a.x==b.x && a.y==b.y;}
Direction routeDirection(char c){
    switch(c){case 'L':return Direction::Left;case 'R':return Direction::Right;
        case 'U':return Direction::Up;default:return Direction::Down;}
}
}
void NpcRoutes::tick(std::vector<MapEvent>& events,MapId map,const MapGrid& grid,
                    const TileProperties& properties,const GameState& state,
                    std::optional<Cell> player,int elapsedMs,bool paused){
    const int delta=std::clamp(elapsedMs,0,1000);
    for(auto& e:events){
        if(e.map!=map)continue;
        const auto* page=activePage(e,state);
        if(!eventVisible(e,state)){progress_.erase(e.id);continue;}
        const bool autonomous=page && (page->movement!=NpcMovement::Custom || !page->route.empty());
        if(!autonomous && !progress_.count(e.id))continue;
        auto& p=progress_[e.id];
        if(p.page!=page)p=Progress{page};
        p.motionMs=std::min(p.duration,p.motionMs+delta);
        if(paused || !autonomous)continue;
        if(page->movement==NpcMovement::Custom && p.index>=page->route.size())continue;
        p.elapsed+=delta;
        if(p.elapsed<page->routeInterval || p.motionMs<p.duration)continue;
        p.elapsed=0;
        auto available=[&](Direction dir){
            const auto next=adjacentCell(e.cell,dir);
            if((player && same(*player,next)) || !canStep(grid,properties,e.cell.x,e.cell.y,dir))return false;
            for(const auto& other:events){
                if(other.id==e.id || other.map!=map)continue;
                if(same(other.cell,next))return false;
                const auto it=progress_.find(other.id);
                if(it!=progress_.end() && it->second.motionMs<it->second.duration && same(it->second.from,next))return false;
            }
            return true;
        };
        std::optional<Direction> dir;
        if(page->movement==NpcMovement::Custom)dir=routeDirection(page->route[p.index]);
        else{
            std::array<Direction,4> options{Direction::Down,Direction::Left,Direction::Right,Direction::Up};
            std::shuffle(options.begin(),options.end(),random_);
            if(page->movement==NpcMovement::Approach){
                if(!player)continue;
                const auto distance=[&](Cell c){return std::abs(c.x-player->x)+std::abs(c.y-player->y);};
                const int current=distance(e.cell);
                int best=current;
                for(auto candidate:options){
                    const int cost=distance(adjacentCell(e.cell,candidate));
                    if(cost<best && available(candidate)){best=cost;dir=candidate;}
                }
            }else for(auto candidate:options)if(available(candidate)){dir=candidate;break;}
        }
        if(!dir)continue;
        p.direction=*dir;
        const bool moved=available(*dir);
        if(moved){p.from=e.cell;e.cell=adjacentCell(e.cell,*dir);p.motionMs=0;p.duration=motionDuration;p.jumping=false;}
        if(page->movement==NpcMovement::Custom && (moved || page->skipBlocked)){
            ++p.index;
            if(p.index==page->route.size() && page->repeatRoute)p.index=0;
        }
    }
}
bool NpcRoutes::moving(EventId id) const noexcept{
    const auto it=progress_.find(id);return it!=progress_.end() && it->second.motionMs<it->second.duration;
}
bool NpcRoutes::force(std::vector<MapEvent>& events,MapId map,const MapGrid& grid,const TileProperties& properties,
                      const GameState& state,std::optional<Cell> player,EventId id,Direction direction,bool turnOnly,int motionMs,bool jump){
    auto it=std::find_if(events.begin(),events.end(),[&](const auto& e){return e.id==id && e.map==map;});
    if(it==events.end() || !eventVisible(*it,state) || moving(id))return false;
    auto& p=progress_[id];const auto* page=activePage(*it,state);if(p.page!=page)p=Progress{page};
    p.direction=direction;
    if(turnOnly)return true;
    auto next=adjacentCell(it->cell,direction);
    if(jump)next=adjacentCell(next,direction);
    if(player && same(*player,next))return false;
    if(jump){
        if(next.x<0 || next.y<0 || next.x>=grid.width() || next.y>=grid.height())return false;
        bool passable=false;for(auto d:{Direction::Down,Direction::Left,Direction::Right,Direction::Up})if(tilePassable(grid,properties,next.x,next.y,d))passable=true;
        if(!passable)return false;
    }else if(!canStep(grid,properties,it->cell.x,it->cell.y,direction))return false;
    for(const auto& other:events){
        if(other.id==id || other.map!=map)continue;
        if(same(other.cell,next))return false;
        const auto progress=progress_.find(other.id);
        if(progress!=progress_.end() && progress->second.motionMs<progress->second.duration && same(progress->second.from,next))return false;
    }
    p.from=it->cell;it->cell=next;p.motionMs=0;p.duration=std::clamp(motionMs,80,2000);p.jumping=jump;return true;
}
RouteResult advanceForcedRoute(ForcedRoute& route,Player& player,NpcRoutes& npcs,
    std::vector<MapEvent>& events,MapId map,const MapGrid& grid,const TileProperties& properties,
    const GameState& state,int elapsedMs){
    if(route.event && std::none_of(events.begin(),events.end(),[&](const auto& e){return e.id==route.event && e.map==map && eventVisible(e,state);}))
        return RouteResult::Blocked;
    route.remaining=std::max(0,route.remaining-std::clamp(elapsedMs,0,1000));
    if(route.remaining>0 || player.moving() || (route.event && npcs.moving(route.event)))return RouteResult::Running;
    if(route.cursor>=route.steps.size())return RouteResult::Complete;
    const char step=route.steps[route.cursor++];
    route.remaining=route.interval;
    if(step=='W')return RouteResult::Running;
    const bool turnOnly=step=='d'||step=='l'||step=='r'||step=='u';
    const bool jump=step>='1' && step<='4';
    const auto direction=routeDirection(jump?"DLRU"[step-'1']:turnOnly?static_cast<char>(step-'a'+'A'):step);
    bool ok=false;
    if(route.event)ok=npcs.force(events,map,grid,properties,state,player.cell(),route.event,direction,turnOnly,route.motionMs,jump);
    else{
        player.face(direction);
        auto next=adjacentCell(player.cell(),direction);if(jump)next=adjacentCell(next,direction);
        ok=turnOnly || (!eventBlocks(events,map,next,state) && !npcs.occupiesPrevious(events,map,next,state) &&
            (jump?player.jump(grid,properties,direction,route.motionMs):player.step(grid,properties,direction,route.motionMs)));
    }
    return ok || route.skipBlocked?RouteResult::Running:RouteResult::Blocked;
}
Direction NpcRoutes::facing(EventId event) const noexcept{
    const auto it=progress_.find(event);return it==progress_.end()?Direction::Down:it->second.direction;
}
float NpcRoutes::visualX(const MapEvent& e) const noexcept{
    const auto it=progress_.find(e.id);
    if(it==progress_.end() || it->second.motionMs>=it->second.duration)return static_cast<float>(e.cell.x);
    return it->second.from.x+(e.cell.x-it->second.from.x)*it->second.motionMs/static_cast<float>(it->second.duration);
}
float NpcRoutes::visualY(const MapEvent& e) const noexcept{
    const auto it=progress_.find(e.id);
    if(it==progress_.end() || it->second.motionMs>=it->second.duration)return static_cast<float>(e.cell.y);
    return it->second.from.y+(e.cell.y-it->second.from.y)*it->second.motionMs/static_cast<float>(it->second.duration);
}
int NpcRoutes::animationColumn(EventId event) const noexcept{
    const auto it=progress_.find(event);
    return it==progress_.end() || it->second.motionMs>=it->second.duration?1:(it->second.motionMs<it->second.duration/2?0:2);
}
float NpcRoutes::jumpHeight(EventId id) const noexcept{
    const auto it=progress_.find(id);if(it==progress_.end() || !it->second.jumping || !moving(id))return 0;
    const float t=static_cast<float>(it->second.motionMs)/it->second.duration;return 4.f*t*(1.f-t)*24.f;
}
bool NpcRoutes::occupiesPrevious(const std::vector<MapEvent>& events,MapId map,Cell cell,const GameState& state) const noexcept{
    for(const auto& e:events){
        if(e.map!=map || !eventSolid(e,state))continue;
        const auto it=progress_.find(e.id);
        if(it!=progress_.end() && it->second.motionMs<it->second.duration && same(it->second.from,cell))return true;
    }
    return false;
}
}

#include "event_scheduler.hpp"
#include <algorithm>
#include <set>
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
    std::set<EventId> active;
    for(auto& e:events){
        if(e.map!=map)continue;
        const auto* page=activePage(e,state);
        if(!page || page->route.empty()){progress_.erase(e.id);continue;}
        auto& p=progress_[e.id];
        if(p.page!=page)p=Progress{page};
        if(paused || p.index>=page->route.size())continue;
        p.elapsed+=std::clamp(elapsedMs,0,1000);
        if(p.elapsed<page->routeInterval)continue;
        p.elapsed=0; // at most one step per event per tick
        const auto dir=routeDirection(page->route[p.index]);p.direction=dir;
        const auto next=adjacentCell(e.cell,dir);
        bool blocked=(player && same(*player,next)) || !canStep(grid,properties,e.cell.x,e.cell.y,dir);
        for(const auto& other:events){
            if(other.id!=e.id && other.map==map && same(other.cell,next)){blocked=true;break;}
        }
        if(!blocked)e.cell=next;
        if(!blocked || page->skipBlocked){
            ++p.index;
            if(p.index==page->route.size() && page->repeatRoute)p.index=0;
        }
    }
}
Direction NpcRoutes::facing(EventId event) const noexcept{
    const auto it=progress_.find(event);return it==progress_.end()?Direction::Down:it->second.direction;
}
}

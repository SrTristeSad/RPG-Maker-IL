#include "events.hpp"
#include <map>
#include <set>
#include <tuple>
#include <stdexcept>
namespace il {
void validateEvents(const std::vector<MapEvent>& events,const std::vector<MapInfo>& maps) {
    if(events.size()>maxEvents) throw std::invalid_argument("Too many events");
    std::map<MapId,MapInfo> index;
    for(const auto& map:maps) index.emplace(map.id,map);
    const auto validCell=[&](MapId id,Cell c){
        const auto it=index.find(id);
        return it!=index.end() && c.x>=0 && c.y>=0 && c.x<it->second.width && c.y<it->second.height;
    };
    std::set<EventId> ids;
    std::set<std::tuple<MapId,int,int>> locations;
    for(const auto& e:events){
        if(!e.id || !ids.insert(e.id).second || !validCell(e.map,e.cell) ||
           !locations.emplace(e.map,e.cell.x,e.cell.y).second || e.name.empty() || e.name.size()>256 ||
           e.message.size()>1024 || (e.trigger!=EventTrigger::Action && e.trigger!=EventTrigger::Touch))
            throw std::invalid_argument("Invalid event ID, location or content");
        if(e.transfer && !validCell(e.transfer->map,e.transfer->cell))
            throw std::invalid_argument("Invalid transfer destination");
    }
}
Cell adjacentCell(Cell c,Direction d) noexcept {
    switch(d){
        case Direction::Down:++c.y;break;case Direction::Left:--c.x;break;
        case Direction::Right:++c.x;break;case Direction::Up:--c.y;break;
    }
    return c;
}
const MapEvent* eventAt(const std::vector<MapEvent>& events,MapId map,Cell c) noexcept {
    for(const auto& e:events) if(e.map==map && e.cell.x==c.x && e.cell.y==c.y)return &e;
    return nullptr;
}
const MapEvent* actionEvent(const std::vector<MapEvent>& events,MapId map,Cell c,Direction d) noexcept {
    auto* e=eventAt(events,map,adjacentCell(c,d));
    if(e && e->trigger==EventTrigger::Action)return e;
    e=eventAt(events,map,c);
    return e && !e->solid && e->trigger==EventTrigger::Action?e:nullptr;
}
bool eventBlocks(const std::vector<MapEvent>& events,MapId map,Cell c) noexcept {
    const auto* e=eventAt(events,map,c);return e && e->solid;
}
void EventSequence::begin(const MapEvent& event) {
    if(active())return;
    message=event.message;transfer=event.transfer;
}
std::optional<PlayerStart> EventSequence::takeTransfer() {
    if(!message.empty())return {};
    auto result=transfer;transfer.reset();return result;
}
}

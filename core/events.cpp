#include "events.hpp"
#include <algorithm>
#include <map>
#include <set>
#include <tuple>
#include <stdexcept>
namespace il {
namespace {
bool validIndex(int index){return index>=1 && index<=maxGameValues;}
bool validNumber(int value){return value>=-maxGameNumber && value<=maxGameNumber;}
bool validTrigger(EventTrigger trigger){return trigger==EventTrigger::Action || trigger==EventTrigger::Touch;}
}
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
    std::size_t totalCommands=0;
    for(const auto& e:events){
        if(!e.id || !ids.insert(e.id).second || !validCell(e.map,e.cell) ||
           !locations.emplace(e.map,e.cell.x,e.cell.y).second || e.name.empty() || e.name.size()>256 ||
           e.message.size()>1024 || !validTrigger(e.trigger) || e.pages.size()>maxEventPages)
            throw std::invalid_argument("Invalid event ID, location or content");
        if(e.transfer && !validCell(e.transfer->map,e.transfer->cell))
            throw std::invalid_argument("Invalid transfer destination");
        for(const auto& page:e.pages){
            if(!validTrigger(page.trigger) || page.switchId<0 || page.switchId>maxGameValues ||
               page.variableId<0 || page.variableId>maxGameValues || !validNumber(page.variableMin) ||
               page.commands.size()>maxEventCommands)
                throw std::invalid_argument("Invalid event page");
            totalCommands+=page.commands.size();
            if(totalCommands>65536)throw std::invalid_argument("Project event command limit exceeded");
            for(const auto& command:page.commands){
                if(command.text.size()>1024)throw std::invalid_argument("Event text too long");
                if(command.target && !validCell(command.target->map,command.target->cell))
                    throw std::invalid_argument("Invalid command transfer");
                switch(command.kind){
                    case CommandKind::Text:break;
                    case CommandKind::Transfer:if(!command.target)throw std::invalid_argument("Missing transfer");break;
                    case CommandKind::Switch:if(!validIndex(command.index) || (command.value!=0 && command.value!=1))throw std::invalid_argument("Invalid switch");break;
                    case CommandKind::SetVariable:case CommandKind::AddVariable:
                        if(!validIndex(command.index) || !validNumber(command.value))throw std::invalid_argument("Invalid variable");break;
                    default:throw std::invalid_argument("Invalid event command");
                }
            }
        }
    }
}
EventPage legacyPage(const MapEvent& e){
    EventPage page;page.trigger=e.trigger;page.solid=e.solid;
    if(!e.message.empty())page.commands.push_back({CommandKind::Text,e.message});
    if(e.transfer)page.commands.push_back({CommandKind::Transfer,"",e.transfer});
    return page;
}
const EventPage* activePage(const MapEvent& e,const GameState& state) noexcept {
    for(auto it=e.pages.rbegin();it!=e.pages.rend();++it){
        const auto& p=*it;
        if(p.switchId!=0 && (!validIndex(p.switchId)||!state.switches[p.switchId]))continue;
        if(p.variableId!=0 && (!validIndex(p.variableId)||state.variables[p.variableId]<p.variableMin))continue;
        return &p;
    }
    return nullptr;
}
bool eventVisible(const MapEvent& e,const GameState& s) noexcept {return e.pages.empty() || activePage(e,s);}
bool eventSolid(const MapEvent& e,const GameState& s) noexcept {
    if(e.pages.empty())return e.solid;
    const auto* p=activePage(e,s);return p && p->solid;
}
bool eventTriggered(const MapEvent& e,const GameState& s,EventTrigger trigger) noexcept {
    if(e.pages.empty())return e.trigger==trigger;
    const auto* p=activePage(e,s);return p && p->trigger==trigger;
}
bool eventReferencesMap(const MapEvent& e,MapId map) noexcept {
    if(e.map==map || (e.transfer && e.transfer->map==map))return true;
    for(const auto& p:e.pages)for(const auto& c:p.commands)if(c.target && c.target->map==map)return true;
    return false;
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
const MapEvent* actionEvent(const std::vector<MapEvent>& events,MapId map,Cell c,Direction d,const GameState& s) noexcept {
    auto* e=eventAt(events,map,adjacentCell(c,d));
    if(e && eventTriggered(*e,s,EventTrigger::Action))return e;
    e=eventAt(events,map,c);
    return e && !eventSolid(*e,s) && eventTriggered(*e,s,EventTrigger::Action)?e:nullptr;
}
bool eventBlocks(const std::vector<MapEvent>& events,MapId map,Cell c,const GameState& s) noexcept {
    const auto* e=eventAt(events,map,c);return e && eventSolid(*e,s);
}
void EventSequence::begin(const MapEvent& event) {
    if(active())return;
    if(event.pages.empty())commands_=legacyPage(event).commands;
    else if(const auto* page=activePage(event,state))commands_=page->commands;
    else return;
    cursor_=0;advance();
}
void EventSequence::advance(){
    while(message.empty() && !transfer && cursor_<commands_.size()){
        const auto& c=commands_[cursor_++];
        switch(c.kind){
            case CommandKind::Text:message=c.text;break;
            case CommandKind::Transfer:transfer=c.target;break;
            case CommandKind::Switch:if(validIndex(c.index))state.switches[c.index]=c.value!=0;break;
            case CommandKind::SetVariable:if(validIndex(c.index))state.variables[c.index]=std::clamp(c.value,-maxGameNumber,maxGameNumber);break;
            case CommandKind::AddVariable:if(validIndex(c.index)){
                const auto sum=static_cast<long long>(state.variables[c.index])+c.value;
                state.variables[c.index]=static_cast<int>(std::clamp(sum,-static_cast<long long>(maxGameNumber),static_cast<long long>(maxGameNumber)));
            }break;
        }
    }
}
std::optional<PlayerStart> EventSequence::takeTransfer() {
    if(!message.empty())return {};
    auto result=transfer;transfer.reset();return result;
}
}

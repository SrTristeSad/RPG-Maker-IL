#pragma once
#include "player.hpp"
#include <string>
#include <vector>
#include <optional>
namespace il {
using EventId=std::uint32_t;
enum class EventTrigger { Action, Touch };
struct MapEvent {
    EventId id;
    MapId map;
    Cell cell;
    std::string name;
    EventTrigger trigger=EventTrigger::Action;
    bool solid=true;
    std::string message;
    std::optional<PlayerStart> transfer;
};
constexpr std::size_t maxEvents=4096;
void validateEvents(const std::vector<MapEvent>& events,const std::vector<MapInfo>& maps);
Cell adjacentCell(Cell cell,Direction direction) noexcept;
const MapEvent* eventAt(const std::vector<MapEvent>& events,MapId map,Cell cell) noexcept;
const MapEvent* actionEvent(const std::vector<MapEvent>& events,MapId map,Cell cell,Direction direction) noexcept;
bool eventBlocks(const std::vector<MapEvent>& events,MapId map,Cell cell) noexcept;
struct EventSequence {
    std::string message;
    std::optional<PlayerStart> transfer;
    bool active() const noexcept {return !message.empty() || transfer.has_value();}
    void begin(const MapEvent& event);
    void dismissMessage() {message.clear();}
    std::optional<PlayerStart> takeTransfer();
};
}

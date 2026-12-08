#pragma once
#include "events.hpp"
#include <map>
namespace il {
// Cooperative scheduler: one bounded command list per active page per tick.
// The foreground state must outlive this scheduler.
class ParallelEvents {
public:
    explicit ParallelEvents(GameState& state,const CommonEvents* common=nullptr):state_(state),common_(common){}
    void tick(const std::vector<MapEvent>& events,MapId map,int elapsedMs);
    std::size_t count() const noexcept {return running_.size();}
private:
    struct Running {
        const EventPage* page;
        EventSequence sequence;
        Running(const EventPage* p,GameState& state,const CommonEvents* common):page(p),sequence(&state,common){}
    };
    GameState& state_;
    const CommonEvents* common_;
    MapId map_=0;
    std::map<EventId,Running> running_;
};
class NpcRoutes {
public:
    void tick(std::vector<MapEvent>& events,MapId map,const MapGrid& grid,
              const TileProperties& properties,const GameState& state,
              std::optional<Cell> player,int elapsedMs,bool paused);
    Direction facing(EventId event) const noexcept;
private:
    struct Progress {
        const EventPage* page=nullptr;
        std::size_t index=0;
        int elapsed=0;
        Direction direction=Direction::Down;
    };
    std::map<EventId,Progress> progress_;
};
}

#pragma once
#include "events.hpp"
#include <map>
#include <random>
namespace il {
// Cooperative scheduler: one bounded command list per active page per tick.
// The foreground state must outlive this scheduler.
class ParallelEvents {
public:
    explicit ParallelEvents(GameState& state,const CommonEvents* common=nullptr):state_(state),common_(common){}
    GameDataReader dataReader;
    void tick(const std::vector<MapEvent>& events,MapId map,int elapsedMs);
    std::size_t count() const noexcept {return running_.size();}
    void reset() noexcept {running_.clear();map_=0;}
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
    void reset() noexcept {progress_.clear();}
    bool moving(EventId event) const noexcept;
    bool force(std::vector<MapEvent>& events,MapId map,const MapGrid& grid,const TileProperties& properties,
               const GameState& state,std::optional<Cell> player,EventId id,Direction direction,bool turnOnly,int motionMs=160,bool jump=false);
    Direction facing(EventId event) const noexcept;
    float visualX(const MapEvent& event) const noexcept;
    float visualY(const MapEvent& event) const noexcept;
    int animationColumn(EventId event) const noexcept;
    float jumpHeight(EventId event) const noexcept;
    bool occupiesPrevious(const std::vector<MapEvent>& events,MapId map,Cell cell,const GameState& state) const noexcept;
private:
    struct Progress {
        const EventPage* page=nullptr;
        std::size_t index=0;
        int elapsed=0;
        Direction direction=Direction::Down;
        Cell from{};
        int motionMs=160,duration=160;
        bool jumping=false;
    };
    std::map<EventId,Progress> progress_;
    std::mt19937 random_{0x494c};
    static constexpr int motionDuration=160;
};
enum class RouteResult { Running, Complete, Blocked };
// Call after updating player and NPC interpolation. Never triggers touch events.
RouteResult advanceForcedRoute(ForcedRoute& route,Player& player,NpcRoutes& npcs,
    std::vector<MapEvent>& events,MapId map,const MapGrid& grid,const TileProperties& properties,
    const GameState& state,int elapsedMs);
}

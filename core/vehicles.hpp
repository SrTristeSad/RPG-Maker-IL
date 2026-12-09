#pragma once
#include "events.hpp"
#include <vector>
#include <optional>
namespace il {
enum class VehicleKind { Boat, Ship, Airship };
struct VehicleDefinition {
    VehicleKind kind=VehicleKind::Boat;
    PlayerStart start{};
    std::string png;
    int motionMs=160;
};
struct VehiclePosition {
    VehicleKind kind=VehicleKind::Boat;
    PlayerStart position{};
    Direction facing=Direction::Down;
};
struct VehicleState {
    std::vector<VehiclePosition> positions;
    std::optional<VehicleKind> aboard;
};
void validateVehicles(const std::vector<VehicleDefinition>&,const std::vector<MapInfo>&);
VehicleState initialVehicles(const std::vector<VehicleDefinition>&);
void validateVehicleState(const std::vector<VehicleDefinition>&,const std::vector<MapInfo>&,const VehicleState&,PlayerStart);
bool vehicleTerrain(VehicleKind,const MapGrid&,const TileProperties&,Cell);
bool landTerrain(const MapGrid&,const TileProperties&,Cell);
enum class Boarding { None, Blocked, Changed };
class Vehicles {
public:
    explicit Vehicles(const std::vector<VehicleDefinition>& definitions):definitions_(definitions),state_(initialVehicles(definitions)){}
    const VehicleState& state() const noexcept{return state_;}
    std::optional<VehicleKind> aboard() const noexcept{return state_.aboard;}
    void restore(VehicleState state){state_=std::move(state);}
    void reset(){state_=initialVehicles(definitions_);}
    bool occupied(MapId,Cell,bool includeAirship=true) const noexcept;
    Boarding toggle(Player&,MapId,const MapGrid&,const TileProperties&,const std::vector<MapEvent>&,const GameState&);
    bool step(Player&,MapId,const MapGrid&,const TileProperties&,Direction,const std::vector<MapEvent>&,const GameState&);
private:
    const std::vector<VehicleDefinition>& definitions_;
    VehicleState state_;
    VehiclePosition* mounted() noexcept;
};
}

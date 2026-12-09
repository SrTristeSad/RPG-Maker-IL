#pragma once
#include "project_io.hpp"
#include "battle.hpp"
namespace il {
struct SaveGame {
    PlayerStart position{};
    Direction facing=Direction::Down;
    Party party;
    GameState state;
    std::map<EventId,Cell> eventPositions;
    VehicleState vehicles;
};
SaveGame captureGame(const ProjectDocument&,const Player&,MapId,const Party&,const GameState&,const VehicleState* vehicles=nullptr);
std::string encodeSave(const ProjectDocument&,const SaveGame&);
SaveGame decodeSave(const ProjectDocument&,std::string_view);
void writeSave(const std::filesystem::path&,const ProjectDocument&,const SaveGame&);
SaveGame readSave(const std::filesystem::path&,const ProjectDocument&);
}

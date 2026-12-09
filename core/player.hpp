#pragma once
#include "tile_properties.hpp"
#include "tileset.hpp"
#include "map_catalog.hpp"
#include <optional>
namespace il {
struct Cell {int x,y;};
struct PlayerStart {MapId map;Cell cell;};
struct SpriteFrame {int x,y,width,height;};
SheetSize characterSheetSize(std::string_view png);
SpriteFrame characterFrame(SheetSize size,Direction direction,int column);
int walkingColumn(bool moving,float elapsed) noexcept;
std::optional<Cell> findSpawn(const MapGrid& map,const TileProperties& properties);
class Player {
public:
    explicit Player(Cell start):cell_(start),previous_(start){}
    Cell cell() const noexcept {return cell_;}
    Direction facing() const noexcept {return facing_;}
    void face(Direction direction) noexcept {if(!moving() && directionBit(direction))facing_=direction;}
    bool moving() const noexcept {return elapsed_<duration_;}
    int animationColumn() const noexcept {return moving()?walkingColumn(true,elapsed_*stepTime/duration_):1;}
    float motionProgress() const noexcept {return elapsed_/duration_;}
    float visualX() const noexcept;
    float visualY() const noexcept;
    bool step(const MapGrid& map,const TileProperties& properties,Direction d,int motionMs=160);
    bool vehicleStep(const MapGrid& map,Direction d,int motionMs);
    bool jump(const MapGrid& map,const TileProperties& properties,Direction d,int motionMs=160);
    float jumpHeight() const noexcept;
    void update(float seconds) noexcept;
private:
    static constexpr float stepTime=0.16f;
    Cell cell_,previous_;
    Direction facing_=Direction::Down;
    float elapsed_=stepTime,duration_=stepTime;
    bool jumping_=false;
};
struct Camera {float x,y;};
Camera followCamera(float x,float y,int width,int height,int tileSize,int viewWidth,int viewHeight) noexcept;
}

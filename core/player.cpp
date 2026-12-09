#include "player.hpp"
#include <algorithm>
#include <cmath>
#include <stdexcept>
namespace il {
SheetSize characterSheetSize(std::string_view png) {
    const auto size=pngImageSize(png);
    if(size.width%3 || size.height%4) throw std::invalid_argument("Character PNG must have 3 columns and 4 rows");
    return size;
}
SpriteFrame characterFrame(SheetSize size,Direction direction,int column) {
    if(size.width<3 || size.height<4 || size.width%3 || size.height%4 || column<0 || column>2)
        throw std::invalid_argument("Invalid character frame");
    int row=0;
    switch(direction) {
        case Direction::Down:row=0;break;
        case Direction::Left:row=1;break;
        case Direction::Right:row=2;break;
        case Direction::Up:row=3;break;
        default:throw std::invalid_argument("Invalid direction");
    }
    const int w=size.width/3,h=size.height/4;
    return {column*w,row*h,w,h};
}
int walkingColumn(bool moving,float elapsed) noexcept {
    if(!moving || !std::isfinite(elapsed))return 1;
    return elapsed<0.08f?0:2;
}

std::optional<Cell> findSpawn(const MapGrid& map,const TileProperties& p) {
    for(int y=0;y<map.height();++y) for(int x=0;x<map.width();++x)
        for(auto d:{Direction::Down,Direction::Left,Direction::Right,Direction::Up})
            if(tilePassable(map,p,x,y,d)) return Cell{x,y};
    return {};
}
float Player::visualX() const noexcept {
    return previous_.x+(cell_.x-previous_.x)*std::min(1.0f,elapsed_/duration_);
}
float Player::visualY() const noexcept {
    return previous_.y+(cell_.y-previous_.y)*std::min(1.0f,elapsed_/duration_);
}
bool Player::step(const MapGrid& map,const TileProperties& properties,Direction d,int motionMs) {
    if(moving()) return false;
    if(!directionBit(d)) return false;
    facing_=d;
    if(!canStep(map,properties,cell_.x,cell_.y,d)) return false;
    previous_=cell_;
    switch(d) {
        case Direction::Down:++cell_.y;break;
        case Direction::Left:--cell_.x;break;
        case Direction::Right:++cell_.x;break;
        case Direction::Up:--cell_.y;break;
    }
    elapsed_=0;duration_=std::clamp(motionMs,80,2000)/1000.f;jumping_=false;
    return true;
}
bool Player::vehicleStep(const MapGrid& map,Direction d,int motionMs){
    if(moving()||!directionBit(d))return false;
    Cell next=cell_;
    switch(d){case Direction::Down:++next.y;break;case Direction::Left:--next.x;break;
        case Direction::Right:++next.x;break;case Direction::Up:--next.y;break;default:return false;}
    if(!map.contains(next.x,next.y,0))return false;
    facing_=d;previous_=cell_;cell_=next;elapsed_=0;duration_=std::clamp(motionMs,80,2000)/1000.f;jumping_=false;return true;
}
bool Player::jump(const MapGrid& map,const TileProperties& properties,Direction d,int motionMs){
    if(moving() || !directionBit(d))return false;
    Cell next=cell_;
    switch(d){case Direction::Down:next.y+=2;break;case Direction::Up:next.y-=2;break;
        case Direction::Left:next.x-=2;break;case Direction::Right:next.x+=2;break;default:return false;}
    if(next.x<0 || next.y<0 || next.x>=map.width() || next.y>=map.height())return false;
    bool passable=false;
    for(auto dir:{Direction::Down,Direction::Left,Direction::Right,Direction::Up})if(tilePassable(map,properties,next.x,next.y,dir))passable=true;
    if(!passable)return false;
    previous_=cell_;cell_=next;facing_=d;elapsed_=0;duration_=std::clamp(motionMs,80,2000)/1000.f;jumping_=true;return true;
}
float Player::jumpHeight() const noexcept{
    if(!jumping_ || !moving())return 0;
    const float t=elapsed_/duration_;return 4.f*t*(1.f-t)*24.f;
}
void Player::update(float seconds) noexcept {
    if(std::isfinite(seconds) && seconds>0) elapsed_=std::min(duration_,elapsed_+seconds);
}
Camera followCamera(float x,float y,int width,int height,int tile,int vw,int vh) noexcept {
    return {std::clamp((x+0.5f)*tile-vw/2.0f,0.0f,std::max(0.0f,static_cast<float>(width*tile-vw))),
            std::clamp((y+0.5f)*tile-vh/2.0f,0.0f,std::max(0.0f,static_cast<float>(height*tile-vh)))};
}
}

#include "player.hpp"
#include <algorithm>
#include <cmath>
namespace il {
std::optional<Cell> findSpawn(const MapGrid& map,const TileProperties& p) {
    for(int y=0;y<map.height();++y) for(int x=0;x<map.width();++x)
        for(auto d:{Direction::Down,Direction::Left,Direction::Right,Direction::Up})
            if(tilePassable(map,p,x,y,d)) return Cell{x,y};
    return {};
}
float Player::visualX() const noexcept {
    return previous_.x+(cell_.x-previous_.x)*std::min(1.0f,elapsed_/stepTime);
}
float Player::visualY() const noexcept {
    return previous_.y+(cell_.y-previous_.y)*std::min(1.0f,elapsed_/stepTime);
}
bool Player::step(const MapGrid& map,const TileProperties& properties,Direction d) {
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
    elapsed_=0;
    return true;
}
void Player::update(float seconds) noexcept {
    if(std::isfinite(seconds) && seconds>0) elapsed_=std::min(stepTime,elapsed_+seconds);
}
Camera followCamera(float x,float y,int width,int height,int tile,int vw,int vh) noexcept {
    return {std::clamp((x+0.5f)*tile-vw/2.0f,0.0f,std::max(0.0f,static_cast<float>(width*tile-vw))),
            std::clamp((y+0.5f)*tile-vh/2.0f,0.0f,std::max(0.0f,static_cast<float>(height*tile-vh)))};
}
}

#include "map_visuals.hpp"
#include <algorithm>
#include <stdexcept>
namespace il {
namespace {
Camera bounded(Camera c,float x,float y){return {std::clamp(c.x,0.f,std::max(0.f,x)),std::clamp(c.y,0.f,std::max(0.f,y))};}
Camera lerp(Camera a,Camera b,float t){return {a.x+(b.x-a.x)*t,a.y+(b.y-a.y)*t};}
}
Camera MapVisuals::camera(Camera follow,float maxX,float maxY)const noexcept{
    if(!fixed_)return bounded(follow,maxX,maxY);
    const float t=duration_==0?1.f:static_cast<float>(elapsed_)/duration_;
    return bounded(lerp(from_,returning_?follow:to_,t),maxX,maxY);
}
void MapVisuals::scroll(Camera follow,float maxX,float maxY,float dx,float dy,int duration){
    from_=camera(follow,maxX,maxY);to_=bounded({from_.x+dx,from_.y+dy},maxX,maxY);
    elapsed_=0;duration_=std::clamp(duration,0,60000);fixed_=true;returning_=false;
}
void MapVisuals::returnToPlayer(Camera follow,float maxX,float maxY,int duration){
    from_=camera(follow,maxX,maxY);elapsed_=0;duration_=std::clamp(duration,0,60000);fixed_=duration_>0;returning_=fixed_;
}
void MapVisuals::showBalloon(std::uint32_t target,int id,int duration){
    if(id<1||id>8||duration<1||duration>60000)throw std::invalid_argument("Invalid balloon");
    if(balloons_.size()>=64&&!balloons_.count(target))balloons_.erase(balloons_.begin());
    balloons_[target]={id,0,duration};
}
void MapVisuals::showAnimation(std::uint32_t target,int id,int duration){
    if(id<1||id>999||duration<1||duration>60000)throw std::invalid_argument("Invalid map animation");
    if(animations_.size()>=16&&!animations_.count(target))animations_.erase(animations_.begin());
    animations_[target]={id,0,duration};
}
void MapVisuals::tick(int elapsedMs){
    const int ms=std::clamp(elapsedMs,0,1000);
    elapsed_=std::min(duration_,elapsed_+ms);
    if(returning_&&elapsed_>=duration_){fixed_=false;returning_=false;}
    auto update=[&](auto& effects){
        for(auto it=effects.begin();it!=effects.end();){
            it->second.elapsed=std::min(it->second.duration,it->second.elapsed+ms);
            if(!it->second.active())it=effects.erase(it);else ++it;
        }
    };
    update(balloons_);update(animations_);
}
}

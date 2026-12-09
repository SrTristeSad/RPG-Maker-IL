#include "screen_effects.hpp"
#include <algorithm>
#include <cmath>
#include <stdexcept>
namespace il {
namespace {
constexpr std::array<ScreenColor,4> flashes{{{1,1,1,1},{1,0.2f,0.2f,1},{0.3f,0.6f,1,1},{1,0.9f,0.2f,1}}};
constexpr std::array<ScreenColor,5> tints{{{0,0,0,0},{0.1f,0.16f,0.4f,0.52f},{0.75f,0.36f,0.1f,0.3f},{0.14f,0.14f,0.14f,0.45f},{0.05f,0.25f,0.1f,0.35f}}};
}
bool validScreenEffect(ScreenEffect effect,int option,int value) noexcept{
    if(effect==ScreenEffect::Weather)return option>=0 && option<=3 && value>=0 && value<=100;
    if(value<0 || value>60000)return false;
    switch(effect){
        case ScreenEffect::FadeOut:case ScreenEffect::FadeIn:return option==0;
        case ScreenEffect::Flash:return option>=0 && option<4;
        case ScreenEffect::Shake:return option>=0 && option<=32;
        case ScreenEffect::Tint:return option>=0 && option<5;
        default:return false;
    }
}
float ScreenEffects::Tween::current() const noexcept{
    return duration==0?to:from+(to-from)*static_cast<float>(elapsed)/duration;
}
void ScreenEffects::Tween::start(float value,int ms){from=current();to=value;elapsed=0;duration=ms;}
void ScreenEffects::Tween::tick(int ms) noexcept{elapsed=std::min(duration,elapsed+ms);}
void ScreenEffects::start(ScreenEffect effect,int option,int value){
    if(!validScreenEffect(effect,option,value))throw std::invalid_argument("Invalid screen effect");
    switch(effect){
        case ScreenEffect::FadeOut:fade_.start(1,value);break;
        case ScreenEffect::FadeIn:fade_.start(0,value);break;
        case ScreenEffect::Flash:flashColor_=flashes[option];flash_.start(1,0);flash_.start(0,value);break;
        case ScreenEffect::Shake:shakeMs_=0;shake_.start(static_cast<float>(option),0);shake_.start(0,value);break;
        case ScreenEffect::Tint:for(std::size_t i=0;i<4;++i)tint_[i].start(tints[option][i],value);break;
        case ScreenEffect::Weather:weather_=static_cast<Weather>(option);weatherPower_=option?value:0;break;
    }
}
void ScreenEffects::tick(int elapsedMs){
    const int ms=std::clamp(elapsedMs,0,1000);
    fade_.tick(ms);flash_.tick(ms);shake_.tick(ms);
    for(auto& t:tint_)t.tick(ms);
    shakeMs_=(shakeMs_+ms)%100000;
    weatherTime_+=ms/1000.0;
    if(weatherTime_>=3600)weatherTime_-=3600;
}
ScreenColor ScreenEffects::flash() const noexcept{auto c=flashColor_;c[3]*=flash_.current();return c;}
ScreenColor ScreenEffects::tint() const noexcept{ScreenColor c{};for(std::size_t i=0;i<4;++i)c[i]=tint_[i].current();return c;}
float ScreenEffects::shake() const noexcept{return shake_.current()*std::sin(shakeMs_*0.045f);}
}

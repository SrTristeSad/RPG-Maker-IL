#pragma once
#include "player.hpp"
#include <map>
#include <cstdint>
namespace il {
enum class Balloon { Exclamation=1,Question,Music,Heart,Anger,Sweat,Ellipsis,Sleep };
struct CharacterVisual {
    int id=0,elapsed=0,duration=0;
    bool active() const noexcept {return elapsed<duration;}
};
class MapVisuals {
public:
    Camera camera(Camera follow,float maxX,float maxY)const noexcept;
    void scroll(Camera follow,float maxX,float maxY,float dx,float dy,int duration);
    void returnToPlayer(Camera follow,float maxX,float maxY,int duration);
    void showBalloon(std::uint32_t target,int id,int duration);
    void showAnimation(std::uint32_t target,int id,int duration);
    void tick(int elapsedMs);
    void reset() noexcept {*this=MapVisuals{};}
    const std::map<std::uint32_t,CharacterVisual>& balloons()const noexcept{return balloons_;}
    const std::map<std::uint32_t,CharacterVisual>& animations()const noexcept{return animations_;}
private:
    Camera from_{},to_{};
    int elapsed_=0,duration_=0;
    bool fixed_=false,returning_=false;
    std::map<std::uint32_t,CharacterVisual> balloons_,animations_;
};
}

#pragma once
#include <array>
namespace il {
enum class Weather { None, Rain, Storm, Snow };
enum class ScreenEffect { FadeOut, FadeIn, Flash, Shake, Tint, Weather };
using ScreenColor=std::array<float,4>; // normalized RGBA
class ScreenEffects {
public:
    void start(ScreenEffect effect,int option,int value);
    void tick(int elapsedMs);
    void reset() noexcept {*this=ScreenEffects{};}
    float fade() const noexcept {return fade_.current();}
    ScreenColor flash() const noexcept;
    ScreenColor tint() const noexcept;
    float shake() const noexcept;
    Weather weather() const noexcept {return weather_;}
    int weatherPower() const noexcept {return weatherPower_;}
    double weatherTime() const noexcept {return weatherTime_;}
private:
    struct Tween {
        float from=0,to=0;
        int elapsed=0,duration=0;
        float current() const noexcept;
        void start(float value,int ms);
        void tick(int ms) noexcept;
    };
    Tween fade_,flash_,shake_;
    std::array<Tween,4> tint_{};
    ScreenColor flashColor_{1,1,1,1};
    int shakeMs_=0;
    Weather weather_=Weather::None;
    int weatherPower_=0;
    double weatherTime_=0;
};
bool validScreenEffect(ScreenEffect effect,int option,int value) noexcept;
}

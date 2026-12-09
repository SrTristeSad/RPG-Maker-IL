#include "screen_effects.hpp"
#include "events.hpp"
#include <cmath>
#include <iostream>
#define CHECK(e) do{if(!(e)){std::cerr<<"Failed at "<<__LINE__<<'\n';return 1;}}while(false)
int main(){
    using namespace il;
    ScreenEffects effects;
    CHECK(effects.fade()==0);
    effects.start(ScreenEffect::FadeOut,0,200);effects.tick(100);CHECK(effects.fade()==0.5f);
    effects.start(ScreenEffect::FadeIn,0,200);effects.tick(100);CHECK(effects.fade()==0.25f);
    effects.tick(100);CHECK(effects.fade()==0);
    effects.start(ScreenEffect::Flash,1,200);effects.tick(100);CHECK(effects.flash()[3]==0.5f);
    effects.tick(100);CHECK(effects.flash()[3]==0);
    effects.start(ScreenEffect::Tint,1,100);effects.tick(100);CHECK(effects.tint()[3]>0.5f);
    effects.start(ScreenEffect::Weather,3,50);CHECK(effects.weather()==Weather::Snow && effects.weatherPower()==50);
    CHECK(!validScreenEffect(ScreenEffect::Weather,4,50));
    effects.start(ScreenEffect::Shake,8,100);effects.tick(50);CHECK(std::abs(effects.shake())<=4.01f);effects.tick(50);CHECK(effects.shake()==0);
    effects.reset();CHECK(effects.weather()==Weather::None && effects.tint()[3]==0);
    EventSequence sequence;sequence.screenHandler=[&](const EventCommand& c){effects.start(ScreenEffect::FadeOut,c.index,c.value);};
    MapEvent e{1,1,{0,0},"Fade"};EventPage page;EventCommand fade;fade.kind=CommandKind::FadeOut;fade.index=0;fade.value=200;fade.extra=1;
    page.commands={fade,{CommandKind::Text,"Done"}};e.pages={page};
    validateEvents({e},{{1,0,"Map",4,4}});
    sequence.begin(e);CHECK(sequence.waitMs==200 && sequence.message.empty());
    effects.tick(200);sequence.tick(200);CHECK(effects.fade()==1 && sequence.message=="Done");
    std::cout<<"Screen effects passed\n";
}

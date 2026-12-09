#include "map_visuals.hpp"
#include "events.hpp"
#include <iostream>
#define CHECK(e) do{if(!(e)){std::cerr<<"Failed at "<<__LINE__<<'\n';return 1;}}while(false)
int main(){
    using namespace il;MapVisuals visuals;
    CHECK(visuals.camera({12,10},200,200).x==12);
    visuals.scroll({0,0},200,100,96,0,400);visuals.tick(200);CHECK(visuals.camera({0,0},200,100).x==48);
    visuals.tick(200);CHECK(visuals.camera({20,0},200,100).x==96);
    visuals.scroll({20,0},200,100,300,-40,0);CHECK(visuals.camera({20,0},200,100).x==200 && visuals.camera({20,0},200,100).y==0);
    visuals.returnToPlayer({20,0},200,100,200);visuals.tick(100);CHECK(visuals.camera({20,0},200,100).x==110);
    visuals.tick(100);CHECK(visuals.camera({20,0},200,100).x==20);
    visuals.showBalloon(0,2,400);visuals.showAnimation(1,3,600);visuals.tick(300);
    CHECK(visuals.balloons().at(0).elapsed==300 && visuals.animations().at(1).elapsed==300);
    visuals.tick(100);CHECK(visuals.balloons().empty() && visuals.animations().size()==1);
    visuals.tick(200);CHECK(visuals.animations().empty());
    EventSequence seq;seq.mapVisualHandler=[&](const EventCommand& c,EventId id){CHECK(c.kind==CommandKind::ShowBalloon && id==5);return 800;};
    MapEvent e{5,1,{0,0},"Test"};EventPage page;EventCommand balloon;balloon.kind=CommandKind::ShowBalloon;balloon.index=0;balloon.value=2;balloon.extra=3;
    page.commands={balloon,{CommandKind::Text,"Done"}};e.pages={page};
    validateEvents({e},{{1,0,"World",20,20}});seq.begin(e);CHECK(seq.waitMs==800);seq.tick(800);CHECK(seq.message=="Done");
    std::cout<<"Map visual tests passed\n";
}

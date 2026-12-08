#include "events.hpp"
#include <iostream>
#include <stdexcept>
#define CHECK(e) do{if(!(e)){std::cerr<<"Failed at "<<__LINE__<<'\n';return 1;}}while(false)
int main(){
    using namespace il;
    std::vector<MapInfo> maps{{1,0,"World",4,4},{2,1,"Home",3,3}};
    std::vector<MapEvent> events{{1,1,{1,0},"NPC",EventTrigger::Action,true,"Hello",PlayerStart{2,{0,0}}},
        {2,1,{2,1},"Door",EventTrigger::Touch,false,"",{}}};
    validateEvents(events,maps);
    CHECK(eventBlocks(events,1,{1,0}) && !eventBlocks(events,1,{2,1}));
    CHECK(!eventBlocks(events,2,{1,0}));
    CHECK(actionEvent(events,1,{0,0},Direction::Right)==&events[0]);
    CHECK(!actionEvent(events,1,{2,0},Direction::Down));
    EventSequence seq;seq.begin(events[0]);CHECK(seq.active() && !seq.takeTransfer());
    seq.dismissMessage();auto target=seq.takeTransfer();CHECK(target && target->map==2 && !seq.active());
    seq.begin(events[0]);seq.begin(events[1]);CHECK(seq.message=="Hello");
    auto bad=events;bad[1].cell=bad[0].cell;
    bool rejected=false;try{validateEvents(bad,maps);}catch(const std::invalid_argument&){rejected=true;}CHECK(rejected);
    bad=events;bad[0].transfer=PlayerStart{2,{3,0}};
    rejected=false;try{validateEvents(bad,maps);}catch(const std::invalid_argument&){rejected=true;}CHECK(rejected);
    std::cout<<"Event tests passed\n";
}

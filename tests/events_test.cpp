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
    MapEvent paged{3,1,{3,3},"Chest"};
    EventPage first;first.commands={{CommandKind::Text,"Found gold"},{CommandKind::Switch,"",{},1,1},
        {CommandKind::SetVariable,"",{},2,5},{CommandKind::AddVariable,"",{},2,3}};
    EventPage second;second.switchId=1;second.variableId=2;second.variableMin=8;second.solid=false;
    second.commands={{CommandKind::Text,"Empty"},{CommandKind::Transfer,"",PlayerStart{2,{0,0}}},{CommandKind::AddVariable,"",{},2,-1}};
    paged.pages={first,second};events.push_back(paged);validateEvents(events,maps);
    EventSequence game;
    CHECK(activePage(paged,game.state)==&paged.pages[0]);
    game.begin(paged);CHECK(game.message=="Found gold" && !game.state.switches[1]);
    game.dismissMessage();CHECK(!game.active() && game.state.switches[1] && game.state.variables[2]==8);
    CHECK(activePage(paged,game.state)==&paged.pages[1] && !eventBlocks(events,1,{3,3},game.state));
    game.begin(paged);CHECK(game.message=="Empty" && !game.takeTransfer());
    game.dismissMessage();CHECK(game.takeTransfer()->map==2 && game.active());
    game.advance();CHECK(game.state.variables[2]==7 && !game.active());
    CHECK(activePage(paged,game.state)==&paged.pages[0]);
    CHECK(eventReferencesMap(paged,2));
    auto badPage=events;badPage.back().pages[0].commands[1].index=0;
    rejected=false;try{validateEvents(badPage,maps);}catch(const std::invalid_argument&){rejected=true;}CHECK(rejected);
    MapEvent hidden{4,1,{0,3},"Hidden"};hidden.pages={second};
    CHECK(!eventVisible(hidden,GameState{}));
    std::cout<<"Event tests passed\n";
}

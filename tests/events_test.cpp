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
    MapEvent logic{5,1,{0,2},"Logic"};
    EventPage logicPage;
    logicPage.commands={
        {CommandKind::Choice,"Yes\nNo",{},3},
        {CommandKind::IfVariableEqual,"",{},3,1},
        {CommandKind::IfSwitch,"",{},4,0},
        {CommandKind::SelfSwitch,"",{},1,1},
        {CommandKind::Else},{CommandKind::Text,"Wrong nested branch"},{CommandKind::End},
        {CommandKind::Else},{CommandKind::Text,"No"},{CommandKind::End},
        {CommandKind::Wait,"",{},1,100},
        {CommandKind::Text,"Done"}
    };
    EventPage unlocked;unlocked.selfSwitch=1;unlocked.solid=false;
    unlocked.commands={{CommandKind::Text,"Unlocked"}};
    logic.pages={logicPage,unlocked};events.push_back(logic);validateEvents(events,maps);
    EventSequence test;
    test.begin(logic);CHECK(test.choices.size()==2 && test.active());
    CHECK(!test.choose(2));CHECK(test.choose(0));
    CHECK(test.state.selfSwitch(5,1) && !test.state.selfSwitch(6,1) && test.waitMs==100);
    test.tick(99);CHECK(test.waitMs==1 && test.message.empty());
    test.tick(1);CHECK(test.message=="Done");test.dismissMessage();CHECK(!test.active());
    CHECK(activePage(logic,test.state)==&logic.pages[1]);test.begin(logic);CHECK(test.message=="Unlocked");
    EventSequence no;no.begin(logic);CHECK(no.choose(1) && no.message=="No" && !no.state.selfSwitch(5,1));
    no.dismissMessage();CHECK(no.waitMs==100);
    auto invalid=events;invalid.back().pages[0].commands.pop_back();invalid.back().pages[0].commands.push_back({CommandKind::Else});
    rejected=false;try{validateEvents(invalid,maps);}catch(const std::invalid_argument&){rejected=true;}CHECK(rejected);
    CommonEvents common{{1,"Reward",{{CommandKind::AddVariable,"",{},1,10},{CommandKind::SelfSwitch,"",{},2,1}}},
        {2,"Nested",{{CommandKind::CallCommon,"",{},1},{CommandKind::Text,"Reward received"}}}};
    MapEvent caller{7,1,{3,0},"Caller"};
    EventPage call;call.commands={{CommandKind::CallCommon,"",{},2},{CommandKind::AddVariable,"",{},1,1}};
    caller.pages={call};
    validateEvents({caller},maps,common);
    EventSequence calls(nullptr,&common);calls.begin(caller);
    CHECK(calls.message=="Reward received" && calls.state.variables[1]==10 && calls.state.selfSwitch(7,2));
    calls.dismissMessage();CHECK(calls.state.variables[1]==11 && !calls.active());
    auto cycle=common;cycle[0].commands.push_back({CommandKind::CallCommon,"",{},2});
    rejected=false;try{validateEvents({caller},maps,cycle);}catch(const std::invalid_argument&){rejected=true;}CHECK(rejected);
    caller.pages[0].trigger=EventTrigger::Parallel;
    rejected=false;try{validateEvents({caller},maps,common);}catch(const std::invalid_argument&){rejected=true;}CHECK(rejected);
    common.pop_back();
    rejected=false;try{validateEvents({caller},maps,common);}catch(const std::invalid_argument&){rejected=true;}CHECK(rejected);
    CommonEvents fanout{{1,"Empty",{}}};
    for(int id=2;id<=5;++id){
        CommonEvent event{id,"Fanout"};
        for(int i=0;i<32;++i)event.commands.push_back({CommandKind::CallCommon,"",{},id-1});
        fanout.push_back(std::move(event));
    }
    rejected=false;try{validateEvents({},maps,fanout);}catch(const std::invalid_argument&){rejected=true;}CHECK(rejected);
    MapEvent scriptEvent{8,1,{0,0},"Script"};
    EventPage scriptPage;
    scriptPage.commands={{CommandKind::Script,"game.set_variable(1,7)"},{CommandKind::AddVariable,"",{},1,1}};
    scriptEvent.pages={scriptPage};
    validateEvents({scriptEvent},maps);
    auto runner=+[](std::string_view source,GameState& state,EventId id)->std::string {
        if(source=="game.set_variable(1,7)" && id==8){state.variables[1]=7;return {};}
        return "test failure";
    };
    EventSequence scripted(nullptr,nullptr,runner);scripted.begin(scriptEvent);
    CHECK(scripted.state.variables[1]==8 && !scripted.active());
    EventSequence unavailable;unavailable.begin(scriptEvent);
    CHECK(unavailable.message.find("Lua error:")==0 && unavailable.state.variables[1]==0);
    unavailable.dismissMessage();CHECK(!unavailable.active());
    scriptEvent.pages[0].trigger=EventTrigger::Parallel;
    rejected=false;try{validateEvents({scriptEvent},maps);}catch(const std::invalid_argument&){rejected=true;}CHECK(rejected);
    MapEvent encounter{80,1,{0,0},"Encounter"};
    EventPage fight;fight.commands={{CommandKind::Battle,"",{},1,10},{CommandKind::IfVariableEqual,"",{},10,1},
        {CommandKind::Text,"Won"},{CommandKind::Else},{CommandKind::Text,"Lost"},{CommandKind::End}};
    encounter.pages={fight};EventSequence battleSeq;
    battleSeq.begin(encounter);CHECK(battleSeq.active() && battleSeq.battleRequest && battleSeq.battleRequest->troopId==1);
    battleSeq.tick(1000);CHECK(battleSeq.message.empty());CHECK(battleSeq.finishBattle(1) && battleSeq.message=="Won");
    battleSeq.dismissMessage();CHECK(!battleSeq.active());battleSeq.begin(encounter);CHECK(battleSeq.finishBattle(2) && battleSeq.message=="Lost");
    MapEvent merchant{81,1,{0,0},"Merchant"};EventPage shopPage;
    EventCommand shop;shop.kind=CommandKind::Shop;shop.goods={{DropKind::Item,1,-1}};shop.value=1;
    shopPage.commands={shop,{CommandKind::Text,"Thanks"}};merchant.pages={shopPage};
    validateEvents({merchant},maps);EventSequence trade;trade.begin(merchant);
    CHECK(trade.active() && trade.shopRequest && trade.shopRequest->purchaseOnly);
    trade.tick(1000);CHECK(trade.message.empty());CHECK(trade.finishShop() && trade.message=="Thanks");
    merchant.pages[0].trigger=EventTrigger::Parallel;rejected=false;
    try{validateEvents({merchant},maps);}catch(const std::invalid_argument&){rejected=true;}CHECK(rejected);
    EventSequence resetSeq;resetSeq.rewardHandler=[](const EventCommand&){return true;};
    resetSeq.state.switches[1]=true;resetSeq.state.variables[1]=10;
    resetSeq.message="Pending";resetSeq.waitMs=100;resetSeq.battleRequest=BattleRequest{1,1};
    resetSeq.reset();
    CHECK(!resetSeq.active() && !resetSeq.state.switches[1] && resetSeq.state.variables[1]==0 && static_cast<bool>(resetSeq.rewardHandler));
    MapEvent control{82,1,{0,0},"Party Control"};EventPage controlPage;
    EventCommand hp;hp.kind=CommandKind::ChangeHP;hp.index=0;hp.value=-10;hp.extra=1;
    controlPage.commands={hp,{CommandKind::RecoverAll,"",{},0,0}};control.pages={controlPage};
    validateEvents({control},maps);EventSequence actorSeq;int handled=0;
    actorSeq.rewardHandler=[&](const EventCommand&){++handled;return true;};
    actorSeq.begin(control);CHECK(handled==2&&!actorSeq.active());
    control.pages[0].trigger=EventTrigger::Parallel;rejected=false;
    try{validateEvents({control},maps);}catch(const std::invalid_argument&){rejected=true;}CHECK(rejected);
    battleSeq.dismissMessage();encounter.pages[0].commands[0].extra=1;battleSeq.begin(encounter);
    CHECK(battleSeq.battleRequest&&battleSeq.battleRequest->allowEscape&&battleSeq.finishBattle(3)&&battleSeq.state.variables[10]==3);
    std::cout<<"Event tests passed\n";
}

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
    MapEvent loopEvent{90,1,{0,0},"Nested loops"};EventPage loopPage;
    loopPage.commands={
        {CommandKind::Loop},{CommandKind::AddVariable,"",{},1,1},
        {CommandKind::SetVariable,"",{},2,0},{CommandKind::Loop},
        {CommandKind::AddVariable,"",{},2,1},
        {CommandKind::IfVariable,"",{},2,2},{CommandKind::BreakLoop},{CommandKind::End},
        {CommandKind::RepeatAbove},{CommandKind::AddVariable,"",{},3,1},
        {CommandKind::IfVariable,"",{},1,3},{CommandKind::BreakLoop},{CommandKind::End},
        {CommandKind::RepeatAbove},{CommandKind::Text,"Loops finished"}};
    loopEvent.pages={loopPage};validateEvents({loopEvent},maps);
    EventSequence looping;looping.begin(loopEvent);
    for(int frame=0;frame<20&&looping.message.empty();++frame)looping.tick(16);
    CHECK(looping.message=="Loops finished"&&looping.state.variables[1]==3&&looping.state.variables[2]==2&&looping.state.variables[3]==3);
    looping.dismissMessage();CHECK(!looping.active());
    // A loop can wait and then observe a changed switch without blocking the caller.
    loopEvent.pages[0].commands={{CommandKind::Loop},{CommandKind::IfSwitch,"",{},1,1},
        {CommandKind::BreakLoop},{CommandKind::End},{CommandKind::Wait,"",{},1,100},{CommandKind::RepeatAbove}};
    loopEvent.pages[0].trigger=EventTrigger::Parallel;validateEvents({loopEvent},maps);
    EventSequence waiting;waiting.begin(loopEvent);CHECK(waiting.waitMs==100);
    waiting.state.switches[1]=true;waiting.tick(100);CHECK(waiting.active());waiting.tick(16);CHECK(!waiting.active());
    // Empty infinite loops yield, and false IF branches skip entire nested loops.
    loopEvent.pages[0].commands={{CommandKind::Loop},{CommandKind::RepeatAbove}};
    validateEvents({loopEvent},maps);EventSequence empty;empty.begin(loopEvent);CHECK(empty.active());
    for(int frame=0;frame<10;++frame)empty.tick(16);
    CHECK(empty.active());empty.reset();CHECK(!empty.active());
    loopEvent.pages[0].commands={{CommandKind::IfSwitch,"",{},1,1},{CommandKind::Loop},{CommandKind::RepeatAbove},
        {CommandKind::Else},{CommandKind::AddVariable,"",{},1,9},{CommandKind::End}};
    validateEvents({loopEvent},maps);empty.begin(loopEvent);CHECK(!empty.active()&&empty.state.variables[1]==9);
    // Common calls have their own balanced loop blocks, even when expanded repeatedly.
    CommonEvents repeated{{1,"Local loop",{{CommandKind::Loop},{CommandKind::AddVariable,"",{},4,1},
        {CommandKind::BreakLoop},{CommandKind::RepeatAbove}}}};
    loopEvent.pages[0].commands={{CommandKind::CallCommon,"",{},1},{CommandKind::CallCommon,"",{},1}};
    validateEvents({loopEvent},maps,repeated);EventSequence commonLoops(nullptr,&repeated);commonLoops.begin(loopEvent);
    CHECK(!commonLoops.active()&&commonLoops.state.variables[4]==2);
    for(const auto& commands:std::vector<std::vector<EventCommand>>{
        {{CommandKind::BreakLoop}},{{CommandKind::Loop}},{{CommandKind::RepeatAbove}},
        {{CommandKind::Loop},{CommandKind::IfSwitch,"",{},1,1},{CommandKind::RepeatAbove},{CommandKind::End}},
        {{CommandKind::IfSwitch,"",{},1,1},{CommandKind::Loop},{CommandKind::End},{CommandKind::RepeatAbove}}}){
        loopEvent.pages[0].commands=commands;rejected=false;
        try{validateEvents({loopEvent},maps);}catch(const std::invalid_argument&){rejected=true;}CHECK(rejected);
    }
    // A common event cannot break a caller's loop.
    repeated[0].commands={{CommandKind::BreakLoop}};
    loopEvent.pages[0].commands={{CommandKind::Loop},{CommandKind::CallCommon,"",{},1},{CommandKind::RepeatAbove}};
    rejected=false;try{validateEvents({loopEvent},maps,repeated);}catch(const std::invalid_argument&){rejected=true;}CHECK(rejected);
    // Labels are local to the current definition and backwards jumps yield.
    MapEvent flow{91,1,{0,0},"Flow"};EventPage flowPage;
    flowPage.commands={{CommandKind::JumpLabel,"start"},{CommandKind::AddVariable,"",{},1,99},
        {CommandKind::Label,"start"},{CommandKind::AddVariable,"",{},1,1},
        {CommandKind::IfVariable,"",{},1,3},{CommandKind::ExitEvent},{CommandKind::End},
        {CommandKind::JumpLabel,"start"},{CommandKind::AddVariable,"",{},1,99}};
    flow.pages={flowPage};validateEvents({flow},maps);
    EventSequence labelSeq;labelSeq.begin(flow);CHECK(labelSeq.active()&&labelSeq.state.variables[1]==1);
    labelSeq.tick(16);CHECK(labelSeq.active()&&labelSeq.state.variables[1]==2);
    labelSeq.tick(16);CHECK(!labelSeq.active()&&labelSeq.state.variables[1]==3);
    CommonEvents scoped{{1,"Child",{{CommandKind::JumpLabel,"done"},{CommandKind::AddVariable,"",{},2,99},
        {CommandKind::Label,"done"},{CommandKind::AddVariable,"",{},2,1},{CommandKind::ExitEvent},
        {CommandKind::AddVariable,"",{},2,99}}},
        {2,"Parent",{{CommandKind::CallCommon,"",{},1},{CommandKind::AddVariable,"",{},3,1},{CommandKind::ExitEvent},
        {CommandKind::AddVariable,"",{},3,99}}}};
    flow.pages[0].commands={{CommandKind::Label,"done"},{CommandKind::CallCommon,"",{},2},
        {CommandKind::CallCommon,"",{},2},{CommandKind::AddVariable,"",{},4,1}};
    validateEvents({flow},maps,scoped);
    EventSequence scopedSeq(nullptr,&scoped);scopedSeq.begin(flow);
    CHECK(!scopedSeq.active()&&scopedSeq.state.variables[2]==2&&scopedSeq.state.variables[3]==2&&scopedSeq.state.variables[4]==1);
    // A jump over a common call skips all of its expanded commands.
    flow.pages[0].commands={{CommandKind::JumpLabel,"done"},{CommandKind::CallCommon,"",{},2},
        {CommandKind::Label,"done"},{CommandKind::AddVariable,"",{},4,1}};
    validateEvents({flow},maps,scoped);scopedSeq.reset();scopedSeq.begin(flow);
    CHECK(!scopedSeq.active()&&scopedSeq.state.variables[2]==0&&scopedSeq.state.variables[4]==1);
    flow.pages[0].trigger=EventTrigger::Parallel;
    flow.pages[0].commands={{CommandKind::Label,"again"},{CommandKind::JumpLabel,"again"}};
    validateEvents({flow},maps);labelSeq.begin(flow);CHECK(labelSeq.active());
    for(int frame=0;frame<10;++frame)labelSeq.tick(16);
    CHECK(labelSeq.active());labelSeq.reset();
    for(const auto& commands:std::vector<std::vector<EventCommand>>{
        {{CommandKind::JumpLabel,"missing"}},{{CommandKind::Label,""}},{{CommandKind::Label," "}},
        {{CommandKind::Label,"same"},{CommandKind::Label,"same"}},
        {{CommandKind::Label,"Case"},{CommandKind::JumpLabel,"case"}},
        {{CommandKind::Label,"bad\nlabel"}}}){
        flow.pages[0].commands=commands;rejected=false;
        try{validateEvents({flow},maps);}catch(const std::invalid_argument&){rejected=true;}CHECK(rejected);
    }
    scoped[0].commands={{CommandKind::JumpLabel,"outside"}};
    flow.pages[0].commands={{CommandKind::Label,"outside"},{CommandKind::CallCommon,"",{},1}};
    rejected=false;try{validateEvents({flow},maps,scoped);}catch(const std::invalid_argument&){rejected=true;}CHECK(rejected);
    auto variable=[](int id,int op,OperandSource source,int rhs,int upper=0,int last=0,CommandKind kind=CommandKind::ControlVariables){
        EventCommand c;c.kind=kind;c.index=id;c.variable={op,source,rhs,upper,last};return c;
    };
    MapEvent mathEvent{92,1,{0,0},"Variable math"};EventPage mathPage;mathPage.trigger=EventTrigger::Parallel;
    mathPage.commands={variable(1,0,OperandSource::Constant,10,0,3),
        variable(1,1,OperandSource::Variable,1,0,3), // same original operand for all three
        variable(1,2,OperandSource::Constant,7),variable(1,3,OperandSource::Constant,-3),
        variable(1,4,OperandSource::Constant,4),variable(1,5,OperandSource::Constant,3),
        variable(4,0,OperandSource::Constant,maxGameNumber),variable(4,3,OperandSource::Constant,maxGameNumber),
        variable(5,0,OperandSource::Constant,-maxGameNumber),variable(5,3,OperandSource::Constant,maxGameNumber),
        variable(2,4,OperandSource::Constant,0),variable(3,5,OperandSource::Constant,0),
        variable(6,0,OperandSource::Random,-5,5,30),
        variable(31,0,OperandSource::Random,42,42)};
    mathEvent.pages={mathPage};validateEvents({mathEvent},maps);EventSequence math;math.begin(mathEvent);
    CHECK(!math.active()&&math.state.variables[1]==0&&math.state.variables[2]==0&&math.state.variables[3]==0);
    CHECK(math.state.variables[4]==maxGameNumber&&math.state.variables[5]==-maxGameNumber&&math.state.variables[31]==42);
    for(int i=6;i<=30;++i)CHECK(math.state.variables[i]>=-5&&math.state.variables[i]<=5);
    mathEvent.pages[0].commands={variable(1,0,OperandSource::Constant,5),variable(2,0,OperandSource::Constant,7)};
    const bool expected[]={false,false,true,false,true,true};
    for(int op=0;op<6;++op){
        auto& commands=mathEvent.pages[0].commands;
        commands.push_back(variable(1,op,OperandSource::Variable,2,0,0,CommandKind::IfCompare));
        commands.push_back({CommandKind::SetVariable,"",{},40+op,1});
        commands.push_back({CommandKind::Else});
        commands.push_back({CommandKind::SetVariable,"",{},40+op,2});
        commands.push_back({CommandKind::End});
    }
    validateEvents({mathEvent},maps);math.begin(mathEvent);
    for(int op=0;op<6;++op)CHECK(math.state.variables[40+op]==(expected[op]?1:2));
    // Invalid IDs, reversed ranges, unsupported operands and operation numbers.
    for(const auto& command:std::vector<EventCommand>{
        variable(0,0,OperandSource::Constant,0),variable(5,0,OperandSource::Constant,0,0,4),
        variable(1,0,OperandSource::Variable,0),variable(1,0,OperandSource::Random,10,2),
        variable(1,6,OperandSource::Constant,0),variable(1,0,OperandSource::Random,1,2,0,CommandKind::IfCompare)}){
        mathEvent.pages[0].commands={command};
        if(command.kind==CommandKind::IfCompare)mathEvent.pages[0].commands.push_back({CommandKind::End});
        rejected=false;try{validateEvents({mathEvent},maps);}catch(const std::invalid_argument&){rejected=true;}CHECK(rejected);
    }
    Database dataDb;Party dataParty;
    PartyActor hero;hero.battler.id=1;hero.battler.hp=25;hero.battler.mp=9;hero.battler.tp=8;
    hero.battler.parameters={40,20,12,9,8,7,6,5};hero.level=4;hero.exp=123;hero.weaponId=3;hero.armorIds[0]=5;
    hero.battler.states[2]=3;dataParty.actors.push_back(hero);
    PartyActor reserve;reserve.battler.id=2;reserve.level=8;dataParty.reserves.emplace(2,reserve);
    dataParty.gold=70;CHECK(dataParty.changeItem(DropKind::Item,2,4));CHECK(dataParty.changeItem(DropKind::Weapon,3,2));
    CHECK(readPartyData(dataDb,dataParty,{GameDataKind::Gold})==70);
    CHECK(readPartyData(dataDb,dataParty,{GameDataKind::ItemCount,2})==4);
    CHECK(readPartyData(dataDb,dataParty,{GameDataKind::WeaponCount,3,0,true})==3);
    CHECK(readPartyData(dataDb,dataParty,{GameDataKind::ArmorCount,5,0,true})==1);
    CHECK(readPartyData(dataDb,dataParty,{GameDataKind::PartySize})==1);
    CHECK(readPartyData(dataDb,dataParty,{GameDataKind::PartyMember,2})==0);
    CHECK(readPartyData(dataDb,dataParty,{GameDataKind::ActorLevel,2})==8);
    CHECK(!readPartyData(dataDb,dataParty,{GameDataKind::ActorLevel,3}));
    CHECK(readPartyData(dataDb,dataParty,{GameDataKind::ActorHP,1})==25);
    CHECK(readPartyData(dataDb,dataParty,{GameDataKind::ActorMP,1})==9);
    CHECK(readPartyData(dataDb,dataParty,{GameDataKind::ActorTP,1})==8);
    CHECK(readPartyData(dataDb,dataParty,{GameDataKind::ActorExp,1})==123);
    CHECK(readPartyData(dataDb,dataParty,{GameDataKind::ActorParameter,1,2})==12);
    CHECK(readPartyData(dataDb,dataParty,{GameDataKind::ActorState,1,2})==1);
    CHECK(readPartyData(dataDb,dataParty,{GameDataKind::ActorWeapon,1,3})==1);
    CHECK(readPartyData(dataDb,dataParty,{GameDataKind::ActorArmor,1,5})==1);
    CHECK(!validGameDataQuery({GameDataKind::ActorParameter,1,8}));
    CHECK(!validGameDataQuery({GameDataKind::ItemCount,2,0,true}));
    EventCommand read;read.kind=CommandKind::ReadGameData;read.index=10;read.gameData={GameDataKind::Gold};
    EventCommand condition;condition.kind=CommandKind::IfGameData;condition.gameData={GameDataKind::ItemCount,2};
    condition.variable={1,OperandSource::Constant,4,0,0};
    MapEvent dataEvent{93,1,{0,0},"Data"};EventPage dataPage;dataPage.trigger=EventTrigger::Parallel;
    dataPage.commands={read,condition,{CommandKind::SetVariable,"",{},11,1},{CommandKind::Else},
        {CommandKind::SetVariable,"",{},11,2},{CommandKind::End}};
    dataEvent.pages={dataPage};validateEvents({dataEvent},maps);
    EventSequence dataSeq;dataSeq.dataReader=[&](const GameDataQuery& q){return readPartyData(dataDb,dataParty,q);};
    dataSeq.begin(dataEvent);CHECK(dataSeq.state.variables[10]==70&&dataSeq.state.variables[11]==1);
    CHECK(dataParty.changeItem(DropKind::Item,2,-4));dataSeq.begin(dataEvent);CHECK(dataSeq.state.variables[11]==2);
    EventSequence noData;noData.begin(dataEvent);CHECK(noData.state.variables[10]==0&&noData.state.variables[11]==2);
    std::cout<<"Event tests passed\n";
}

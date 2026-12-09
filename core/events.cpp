#include "events.hpp"
#include <algorithm>
#include <map>
#include <set>
#include <tuple>
#include <stdexcept>
#include <functional>
namespace il {
namespace {
bool validIndex(int index){return index>=1 && index<=maxGameValues;}
bool validNumber(int value){return value>=-maxGameNumber && value<=maxGameNumber;}
bool validTrigger(EventTrigger trigger){return trigger==EventTrigger::Action || trigger==EventTrigger::Touch || trigger==EventTrigger::Autorun || trigger==EventTrigger::Parallel;}
bool isIf(CommandKind k){return k==CommandKind::IfSwitch || k==CommandKind::IfVariable || k==CommandKind::IfVariableEqual || k==CommandKind::IfCompare || k==CommandKind::IfGameData;}
bool validVariableOptions(const EventCommand& c){
    const auto& v=c.variable;
    const bool compare=c.kind==CommandKind::IfCompare||c.kind==CommandKind::IfGameData;
    if(!validIndex(c.index)||v.operation<0||v.operation>5||
       (compare?v.last!=0:(v.last!=0&&(!validIndex(v.last)||v.last<c.index))))return false;
    switch(v.source){
        case OperandSource::Constant:return validNumber(v.operand);
        case OperandSource::Variable:return validIndex(v.operand);
        case OperandSource::Random:return !compare&&validNumber(v.operand)&&validNumber(v.upper)&&v.operand<=v.upper;
    }
    return false;
}
int applyVariable(int lhs,int rhs,int operation){
    long long result=lhs;
    switch(static_cast<VariableOperation>(operation)){
        case VariableOperation::Set:result=rhs;break;
        case VariableOperation::Add:result+=rhs;break;
        case VariableOperation::Subtract:result-=rhs;break;
        case VariableOperation::Multiply:result*=rhs;break;
        case VariableOperation::Divide:result=rhs?result/rhs:0;break;
        case VariableOperation::Modulo:result=rhs?result%rhs:0;break;
    }
    return static_cast<int>(std::clamp(result,-static_cast<long long>(maxGameNumber),static_cast<long long>(maxGameNumber)));
}
bool compareVariable(int lhs,int rhs,int operation){
    switch(static_cast<VariableComparison>(operation)){
        case VariableComparison::Equal:return lhs==rhs;
        case VariableComparison::GreaterEqual:return lhs>=rhs;
        case VariableComparison::LessEqual:return lhs<=rhs;
        case VariableComparison::Greater:return lhs>rhs;
        case VariableComparison::Less:return lhs<rhs;
        case VariableComparison::NotEqual:return lhs!=rhs;
    }
    return false;
}
// Precompute structured branch/loop and label targets within a single command list.
std::vector<std::size_t> flowTargets(const std::vector<EventCommand>& commands){
    const auto n=commands.size();
    std::vector<std::size_t> targets(n,n);
    struct Block{CommandKind kind;std::size_t start,otherwise;std::vector<std::size_t> breaks;};
    std::vector<Block> stack;
    std::map<std::string,std::size_t> labels;
    for(std::size_t i=0;i<n;++i){
        const auto& c=commands[i];
        if(c.kind==CommandKind::Label||c.kind==CommandKind::JumpLabel){
            if(c.text.empty()||c.text.size()>64||c.text.find_first_not_of(" \t")==std::string::npos||
                std::any_of(c.text.begin(),c.text.end(),[](unsigned char ch){return ch<32||ch==127;}))
                throw std::invalid_argument("Label must contain 1-64 bytes and no control characters");
            if(c.kind==CommandKind::Label&&!labels.emplace(c.text,i+1).second)
                throw std::invalid_argument("Duplicate event label: "+c.text);
        }
    }
    for(std::size_t i=0;i<n;++i){
        const auto kind=commands[i].kind;
        if(kind==CommandKind::JumpLabel){
            const auto found=labels.find(commands[i].text);
            if(found==labels.end())throw std::invalid_argument("Unknown event label: "+commands[i].text);
            targets[i]=found->second;
        }else if(isIf(kind)||kind==CommandKind::Loop)stack.push_back({kind,i,n,{}});
        else if(kind==CommandKind::Else){
            if(stack.empty()||!isIf(stack.back().kind)||stack.back().otherwise!=n)
                throw std::invalid_argument("Unexpected ELSE");
            targets[stack.back().start]=i+1;stack.back().otherwise=i;
        }else if(kind==CommandKind::End){
            if(stack.empty()||!isIf(stack.back().kind))throw std::invalid_argument("Unexpected END");
            const auto& block=stack.back();
            targets[block.otherwise==n?block.start:block.otherwise]=i+1;stack.pop_back();
        }else if(kind==CommandKind::BreakLoop){
            const auto loop=std::find_if(stack.rbegin(),stack.rend(),[](const auto& b){return b.kind==CommandKind::Loop;});
            if(loop==stack.rend())throw std::invalid_argument("Break Loop outside Loop");
            loop->breaks.push_back(i);
        }else if(kind==CommandKind::RepeatAbove){
            if(stack.empty()||stack.back().kind!=CommandKind::Loop)throw std::invalid_argument("Unexpected Repeat Above");
            const auto& block=stack.back();targets[i]=block.start+1;
            for(const auto at:block.breaks)targets[at]=i+1;
            stack.pop_back();
        }
    }
    if(!stack.empty())throw std::invalid_argument("Unclosed IF or Loop block");
    return targets;
}
bool foregroundOnly(CommandKind kind){
    return kind==CommandKind::Text||kind==CommandKind::Choice||kind==CommandKind::Transfer||
        kind==CommandKind::Script||kind==CommandKind::Battle||kind==CommandKind::ChangeGold||
        kind==CommandKind::ChangeItem||kind==CommandKind::ChangeExp||kind==CommandKind::Shop||
        (kind>=CommandKind::ChangePartyMember&&kind<=CommandKind::SelectItem);
}
}
bool validGameDataQuery(const GameDataQuery& q) noexcept{
    if(q.includeEquipped&&q.kind!=GameDataKind::WeaponCount&&q.kind!=GameDataKind::ArmorCount)return false;
    switch(q.kind){
        case GameDataKind::Gold:case GameDataKind::PartySize:return q.id==0&&q.detail==0;
        case GameDataKind::ActorState:case GameDataKind::ActorWeapon:case GameDataKind::ActorArmor:
            return validIndex(q.id)&&validIndex(q.detail);
        case GameDataKind::ActorParameter:return validIndex(q.id)&&q.detail>=0&&q.detail<8;
        case GameDataKind::ItemCount:case GameDataKind::WeaponCount:case GameDataKind::ArmorCount:
        case GameDataKind::PartyMember:case GameDataKind::ActorLevel:case GameDataKind::ActorHP:
        case GameDataKind::ActorMP:case GameDataKind::ActorTP:case GameDataKind::ActorExp:
            return validIndex(q.id)&&q.detail==0;
    }
    return false;
}
std::optional<int> readPartyData(const Database& db,const Party& party,const GameDataQuery& q){
    if(!validGameDataQuery(q))return {};
    const auto id=static_cast<RecordId>(q.id),detail=static_cast<RecordId>(q.detail);
    const auto bounded=[](long long n){return static_cast<int>(std::clamp(n,0LL,static_cast<long long>(maxGameNumber)));};
    switch(q.kind){
        case GameDataKind::Gold:return bounded(party.gold);
        case GameDataKind::PartySize:return static_cast<int>(party.actors.size());
        case GameDataKind::ItemCount:return party.count(DropKind::Item,id);
        case GameDataKind::WeaponCount:case GameDataKind::ArmorCount:{
            const bool weapon=q.kind==GameDataKind::WeaponCount;
            int count=party.count(weapon?DropKind::Weapon:DropKind::Armor,id);
            if(q.includeEquipped)for(const auto& actor:party.actors){
                if(weapon)count+=actor.weaponId==id;
                else count+=static_cast<int>(std::count(actor.armorIds.begin(),actor.armorIds.end(),id));
            }
            return count;
        }
        default:break;
    }
    const auto active=std::find_if(party.actors.begin(),party.actors.end(),[&](const auto& a){return a.battler.id==id;});
    if(q.kind==GameDataKind::PartyMember)return active!=party.actors.end()?1:0;
    const PartyActor* actor=active==party.actors.end()?nullptr:&*active;
    if(!actor){const auto reserve=party.reserves.find(id);if(reserve!=party.reserves.end())actor=&reserve->second;}
    if(!actor){
        if(q.kind==GameDataKind::ActorState||q.kind==GameDataKind::ActorWeapon||q.kind==GameDataKind::ActorArmor)return 0;
        return {};
    }
    switch(q.kind){
        case GameDataKind::ActorLevel:return actor->level;
        case GameDataKind::ActorHP:return actor->battler.hp;
        case GameDataKind::ActorMP:return actor->battler.mp;
        case GameDataKind::ActorTP:return actor->battler.tp;
        case GameDataKind::ActorExp:return bounded(actor->exp);
        case GameDataKind::ActorState:return actor->battler.states.count(detail)?1:0;
        case GameDataKind::ActorWeapon:return actor->weaponId==detail?1:0;
        case GameDataKind::ActorArmor:return std::find(actor->armorIds.begin(),actor->armorIds.end(),detail)!=actor->armorIds.end()?1:0;
        case GameDataKind::ActorParameter:return effectiveParameters(db,actor->battler)[q.detail];
        default:return {};
    }
}
std::vector<std::string> choiceOptions(const std::string& text){
    std::vector<std::string> result;
    std::size_t start=0;
    while(start<=text.size()){
        const auto end=text.find('\n',start);
        auto line=text.substr(start,end==std::string::npos?end:end-start);
        if(!line.empty() && line.back()=='\r')line.pop_back();
        if(line.empty() || line.size()>64 || result.size()>=4)throw std::invalid_argument("Choice requires 2-4 nonempty lines, max 64 bytes each");
        result.push_back(std::move(line));
        if(end==std::string::npos)break;
        start=end+1;
    }
    if(result.size()<2)throw std::invalid_argument("At least two choices required");
    return result;
}
bool GameState::selfSwitch(EventId event,int index) const noexcept {
    const auto it=selfSwitches.find(event);
    return index>=1 && index<=4 && it!=selfSwitches.end() && it->second[index-1];
}
bool validRoute(const EventPage& p) noexcept {
    return static_cast<int>(p.movement)>=0 && static_cast<int>(p.movement)<=2 && p.route.size()<=128 && p.routeInterval>=160 && p.routeInterval<=60000 &&
        std::all_of(p.route.begin(),p.route.end(),[](char c){return c=='D'||c=='L'||c=='R'||c=='U';});
}
namespace {
const CommonEvent* findCommon(const CommonEvents& common,int id){
    for(const auto& e:common)if(e.id==id)return &e;
    return nullptr;
}
// Each common call gets its own translated targets, even when called repeatedly.
// An Exit Event command ends only its current definition, not the caller.
struct ExpandedCommands {
    std::vector<EventCommand> commands;
    std::vector<std::size_t> targets;
};
void expandCommands(const std::vector<EventCommand>& source,const CommonEvents& common,
                    ExpandedCommands& output,std::vector<int>& stack,bool parallel,std::size_t& visits){
    const auto localTargets=flowTargets(source);
    std::vector<std::size_t> offsets(source.size()+1);
    for(std::size_t i=0;i<source.size();++i){
        offsets[i]=output.commands.size();
        const auto& command=source[i];
        if(++visits>maxExpandedCommands*2)throw std::invalid_argument("Common event expansion work limit exceeded");
        if(command.kind==CommandKind::CallCommon){
            const auto* target=findCommon(common,command.index);
            if(!target)throw std::invalid_argument("Unknown common event");
            if(stack.size()>=16 || std::find(stack.begin(),stack.end(),target->id)!=stack.end())
                throw std::invalid_argument("Recursive or excessively nested common event");
            stack.push_back(target->id);expandCommands(target->commands,common,output,stack,parallel,visits);stack.pop_back();
        }else{
            if(parallel && foregroundOnly(command.kind))
                throw std::invalid_argument("Parallel common calls cannot show text, choices or transfer");
            if(output.commands.size()>=maxExpandedCommands)throw std::invalid_argument("Expanded event command limit exceeded");
            output.commands.push_back(command);
            output.targets.push_back(0);
        }
    }
    offsets.back()=output.commands.size();
    for(std::size_t i=0;i<source.size();++i){
        if(source[i].kind!=CommandKind::CallCommon)
            output.targets[offsets[i]]=offsets[localTargets[i]];
    }
}
ExpandedCommands expanded(const std::vector<EventCommand>& source,const CommonEvents& common,bool parallel=false){
    ExpandedCommands output;std::vector<int> stack;
    std::size_t visits=0;
    expandCommands(source,common,output,stack,parallel,visits);return output;
}
}
void validateEvents(const std::vector<MapEvent>& events,const std::vector<MapInfo>& maps,const CommonEvents& common) {
    if(events.size()>maxEvents) throw std::invalid_argument("Too many events");
    std::map<MapId,MapInfo> index;
    for(const auto& map:maps) index.emplace(map.id,map);
    const auto validCell=[&](MapId id,Cell c){
        const auto it=index.find(id);
        return it!=index.end() && c.x>=0 && c.y>=0 && c.x<it->second.width && c.y<it->second.height;
    };
    if(common.size()>maxCommonEvents)throw std::invalid_argument("Too many common events");
    std::set<int> commonIds;
    for(const auto& e:common)if(e.id<1 || e.id>maxGameValues || !commonIds.insert(e.id).second ||
        e.name.empty() || e.name.size()>256 || e.commands.size()>maxEventCommands)
        throw std::invalid_argument("Invalid common event");
    // Validate each common list using the same command validator as a page.
    std::vector<MapEvent> definitions=events;
    for(const auto& e:common){
        EventPage page;page.commands=e.commands;
        MapEvent definition{};definition.pages.push_back(std::move(page));
        definitions.push_back(std::move(definition));
    }
    std::set<EventId> ids;
    std::set<std::tuple<MapId,int,int>> locations;
    std::size_t totalCommands=0,totalSprites=0;
    for(std::size_t n=0;n<definitions.size();++n){
        const auto& e=definitions[n];
        if(n<events.size() && (!e.id || !ids.insert(e.id).second || !validCell(e.map,e.cell) ||
           !locations.emplace(e.map,e.cell.x,e.cell.y).second || e.name.empty() || e.name.size()>256 ||
           e.message.size()>1024 || !validTrigger(e.trigger) || e.pages.size()>maxEventPages))
            throw std::invalid_argument("Invalid event ID, location or content");
        if(e.pages.empty() && e.trigger==EventTrigger::Parallel && (!e.message.empty() || e.transfer))
            throw std::invalid_argument("Parallel events cannot show text or transfer");
        if(e.transfer && !validCell(e.transfer->map,e.transfer->cell))
            throw std::invalid_argument("Invalid transfer destination");
        for(const auto& page:e.pages){
            if(!validTrigger(page.trigger) || page.switchId<0 || page.switchId>maxGameValues ||
               page.variableId<0 || page.variableId>maxGameValues || !validNumber(page.variableMin) ||
               page.commands.size()>maxEventCommands || page.selfSwitch<0 || page.selfSwitch>4 || !validRoute(page))
                throw std::invalid_argument("Invalid event page");
            if(!page.spritePng.empty()){
                if(page.spritePng.size()>maxNpcSpriteBytes-totalSprites)throw std::invalid_argument("NPC sprite budget exceeded");
                totalSprites+=page.spritePng.size();
                characterSheetSize(page.spritePng);
            }
            totalCommands+=page.commands.size();
            if(totalCommands>65536)throw std::invalid_argument("Project event command limit exceeded");
            flowTargets(page.commands);
            for(const auto& command:page.commands){
                if(command.text.size()>(command.kind==CommandKind::Script?maxScriptBytes:1024))throw std::invalid_argument("Event text too long");
                if(command.target && !validCell(command.target->map,command.target->cell))
                    throw std::invalid_argument("Invalid command transfer");
                if(page.trigger==EventTrigger::Parallel && foregroundOnly(command.kind))
                    throw std::invalid_argument("Parallel pages cannot show text, choices or transfer");
                switch(command.kind){
                    case CommandKind::Text:if(!validDialogue(command.dialogue))throw std::invalid_argument("Invalid dialogue options");break;
                    case CommandKind::Transfer:if(!command.target)throw std::invalid_argument("Missing transfer");break;
                    case CommandKind::IfSwitch:case CommandKind::Switch:if(!validIndex(command.index) || (command.value!=0 && command.value!=1))throw std::invalid_argument("Invalid switch");break;
                    case CommandKind::IfVariable:case CommandKind::IfVariableEqual:case CommandKind::SetVariable:case CommandKind::AddVariable:
                        if(!validIndex(command.index) || !validNumber(command.value))throw std::invalid_argument("Invalid variable");break;
                    case CommandKind::ControlVariables:case CommandKind::IfCompare:
                        if(!validVariableOptions(command))throw std::invalid_argument("Invalid variable operation");break;
                    case CommandKind::IfGameData:case CommandKind::ReadGameData:
                        if(!validGameDataQuery(command.gameData)||!validIndex(command.index)||
                           (command.kind==CommandKind::IfGameData&&!validVariableOptions(command)))
                            throw std::invalid_argument("Invalid game data query");break;
                    case CommandKind::SelfSwitch:if(command.index<1 || command.index>4 || (command.value!=0 && command.value!=1))throw std::invalid_argument("Invalid self switch");break;
                    case CommandKind::Wait:if(command.value<1 || command.value>60000)throw std::invalid_argument("Wait must be 1-60000 ms");break;
                    case CommandKind::Choice:if(!validIndex(command.index))throw std::invalid_argument("Invalid choice variable");choiceOptions(command.text);break;
                    case CommandKind::Else:case CommandKind::End:case CommandKind::Loop:
                    case CommandKind::BreakLoop:case CommandKind::RepeatAbove:
                    case CommandKind::ExitEvent:case CommandKind::Label:case CommandKind::JumpLabel:break;
                    case CommandKind::InputNumber:
                        if(!validIndex(command.index)||command.value<1||command.value>9)throw std::invalid_argument("Invalid number input");break;
                    case CommandKind::NameInput:
                        if(!validIndex(command.index)||command.value<1||command.value>32)throw std::invalid_argument("Invalid name input");break;
                    case CommandKind::SelectItem:
                        if(!validIndex(command.index))throw std::invalid_argument("Invalid item selection variable");break;
                    case CommandKind::ChangeFollowers:
                        if(command.value!=0 && command.value!=1)throw std::invalid_argument("Invalid follower visibility");break;
                    case CommandKind::GatherFollowers:break;
                    case CommandKind::ScrollMap:case CommandKind::ReturnCamera:
                        if(command.effectMs<0||command.effectMs>60000||command.extra<0||command.extra>1||
                           (command.kind==CommandKind::ScrollMap && (command.index<0||command.index>3||command.value<1||command.value>256)))
                            throw std::invalid_argument("Invalid camera command");break;
                    case CommandKind::ShowBalloon:case CommandKind::ShowAnimation:
                        if(command.index<0||command.index>maxGameValues||command.extra<0||command.extra>3||
                           command.value<1||command.value>(command.kind==CommandKind::ShowBalloon?8:999)||
                           command.effectMs<1||command.effectMs>60000)
                            throw std::invalid_argument("Invalid character effect");
                        if(!(command.extra&2)&&command.index>0&&std::none_of(events.begin(),events.end(),[&](const auto& target){
                            return target.id==static_cast<EventId>(command.index)&&(n>=events.size()||target.map==e.map);
                        }))throw std::invalid_argument("Character effect references a missing event");
                        break;
                    case CommandKind::SetMoveRoute:
                        if(command.index<0 || command.index>maxGameValues || command.value<160 || command.value>60000 ||
                           command.extra<0 || command.extra>3 || command.text.empty() || command.text.size()>128 ||
                           command.text.find_first_not_of("DLRUdlruW1234")!=std::string::npos || command.routeMotionMs<80 || command.routeMotionMs>2000)
                            throw std::invalid_argument("Invalid forced move route");
                        if(!(command.extra&2) && command.index>0 &&
                           std::none_of(events.begin(),events.end(),[&](const auto& target){
                               return target.id==static_cast<EventId>(command.index) && (n>=events.size() || target.map==e.map);
                           }))throw std::invalid_argument("Move route references a missing event on this map");
                        break;
                    case CommandKind::ShowPicture:case CommandKind::MovePicture:case CommandKind::RotatePicture:case CommandKind::TintPicture:case CommandKind::ErasePicture:
                        if(!validPictureCommand(static_cast<PictureOp>(static_cast<int>(command.kind)-static_cast<int>(CommandKind::ShowPicture)),command.index,command.picture))
                            throw std::invalid_argument("Invalid picture command");break;
                    case CommandKind::FadeOut:case CommandKind::FadeIn:case CommandKind::FlashScreen:
                    case CommandKind::ShakeScreen:case CommandKind::TintScreen:case CommandKind::WeatherEffect:
                        if(!validScreenEffect(static_cast<ScreenEffect>(static_cast<int>(command.kind)-static_cast<int>(CommandKind::FadeOut)),command.index,command.value) ||
                           command.extra<0 || command.extra>1 || (command.kind==CommandKind::WeatherEffect && command.extra))
                            throw std::invalid_argument("Invalid screen effect command");break;
                    case CommandKind::PlayBGM:case CommandKind::PlayBGS:case CommandKind::PlayME:case CommandKind::PlaySE:
                        if(command.index<0 || command.index>maxGameValues || command.value<0 || command.value>100)throw std::invalid_argument("Invalid audio command");break;
                    case CommandKind::ChangeGold:if(!validNumber(command.value))throw std::invalid_argument("Invalid gold change");break;
                    case CommandKind::ChangeItem:if(!validIndex(command.index) || command.value < -99 || command.value>99)throw std::invalid_argument("Invalid item change");break;
                    case CommandKind::ChangeExp:if(command.value<0 || !validNumber(command.value))throw std::invalid_argument("Invalid EXP reward");break;
                    case CommandKind::ChangePartyMember:
                        if(!validIndex(command.index)||(command.value!=0&&command.value!=1))throw std::invalid_argument("Invalid party member command");break;
                    case CommandKind::ChangeHP:case CommandKind::ChangeMP:
                        if(command.index<0||command.index>maxGameValues||!validNumber(command.value)||(command.kind==CommandKind::ChangeHP&&command.extra!=0&&command.extra!=1))throw std::invalid_argument("Invalid resource change");break;
                    case CommandKind::RecoverAll:
                        if(command.index<0||command.index>maxGameValues)throw std::invalid_argument("Invalid recovery target");break;
                    case CommandKind::ChangeState:
                        if(command.index<0||command.index>maxGameValues||!command.value||command.value < -maxGameValues||command.value>maxGameValues)throw std::invalid_argument("Invalid state change");break;
                    case CommandKind::ChangeEquipment:
                        if(!validIndex(command.index)||command.value<0||command.value>maxGameValues||command.extra<0||command.extra>4)throw std::invalid_argument("Invalid equipment change");break;
                    case CommandKind::ChangeWeapon:case CommandKind::ChangeArmor:
                        if(!validIndex(command.index)||command.value < -99||command.value>99)throw std::invalid_argument("Invalid equipment inventory change");break;
                    case CommandKind::Shop:{
                        if(command.goods.empty() || command.goods.size()>maxShopGoods || (command.value!=0 && command.value!=1))throw std::invalid_argument("Invalid shop command");
                        std::set<std::pair<DropKind,RecordId>> seen;
                        for(const auto& g:command.goods)if(static_cast<int>(g.kind)<0 || static_cast<int>(g.kind)>2 || !g.id || g.id>maxRecordId || g.price < -1 || g.price>maxItemPrice || !seen.emplace(g.kind,g.id).second)throw std::invalid_argument("Invalid shop good");
                        break;
                    }
                    case CommandKind::Battle:if(!validIndex(command.index) || !validIndex(command.value) || (command.extra!=0&&command.extra!=1))throw std::invalid_argument("Invalid battle troop, result variable or escape flag");break;
                    case CommandKind::Script:if(command.text.empty())throw std::invalid_argument("Empty Lua script");break;
                    case CommandKind::CallCommon:if(!findCommon(common,command.index))throw std::invalid_argument("Unknown common event");break;
                    default:throw std::invalid_argument("Invalid event command");
                }
            }
            expanded(page.commands,common,page.trigger==EventTrigger::Parallel);
        }
    }
}
EventPage legacyPage(const MapEvent& e){
    EventPage page;page.trigger=e.trigger;page.solid=e.solid;
    if(!e.message.empty())page.commands.push_back({CommandKind::Text,e.message});
    if(e.transfer)page.commands.push_back({CommandKind::Transfer,"",e.transfer});
    return page;
}
const EventPage* activePage(const MapEvent& e,const GameState& state) noexcept {
    for(auto it=e.pages.rbegin();it!=e.pages.rend();++it){
        const auto& p=*it;
        if(p.switchId!=0 && (!validIndex(p.switchId)||!state.switches[p.switchId]))continue;
        if(p.variableId!=0 && (!validIndex(p.variableId)||state.variables[p.variableId]<p.variableMin))continue;
        if(p.selfSwitch && !state.selfSwitch(e.id,p.selfSwitch))continue;
        return &p;
    }
    return nullptr;
}
bool eventVisible(const MapEvent& e,const GameState& s) noexcept {return e.pages.empty() || activePage(e,s);}
bool eventSolid(const MapEvent& e,const GameState& s) noexcept {
    if(e.pages.empty())return e.solid;
    const auto* p=activePage(e,s);return p && p->solid;
}
bool eventTriggered(const MapEvent& e,const GameState& s,EventTrigger trigger) noexcept {
    if(e.pages.empty())return e.trigger==trigger;
    const auto* p=activePage(e,s);return p && p->trigger==trigger;
}
bool eventReferencesMap(const MapEvent& e,MapId map) noexcept {
    if(e.map==map || (e.transfer && e.transfer->map==map))return true;
    for(const auto& p:e.pages)for(const auto& c:p.commands)if(c.target && c.target->map==map)return true;
    return false;
}
bool commonReferencesMap(const CommonEvents& common,MapId map) noexcept {
    for(const auto& e:common)for(const auto& c:e.commands)if(c.target && c.target->map==map)return true;
    return false;
}
Cell adjacentCell(Cell c,Direction d) noexcept {
    switch(d){
        case Direction::Down:++c.y;break;case Direction::Left:--c.x;break;
        case Direction::Right:++c.x;break;case Direction::Up:--c.y;break;
    }
    return c;
}
const MapEvent* eventAt(const std::vector<MapEvent>& events,MapId map,Cell c) noexcept {
    for(const auto& e:events) if(e.map==map && e.cell.x==c.x && e.cell.y==c.y)return &e;
    return nullptr;
}
const MapEvent* actionEvent(const std::vector<MapEvent>& events,MapId map,Cell c,Direction d,const GameState& s) noexcept {
    auto* e=eventAt(events,map,adjacentCell(c,d));
    if(e && eventTriggered(*e,s,EventTrigger::Action))return e;
    e=eventAt(events,map,c);
    return e && !eventSolid(*e,s) && eventTriggered(*e,s,EventTrigger::Action)?e:nullptr;
}
bool eventBlocks(const std::vector<MapEvent>& events,MapId map,Cell c,const GameState& s) noexcept {
    const auto* e=eventAt(events,map,c);return e && eventSolid(*e,s);
}
void EventSequence::reset(){
    gameState()=GameState{};
    message.clear();dialogue={};++messageSerial;transfer.reset();choices.clear();waitMs=0;
    battleRequest.reset();shopRequest.reset();moveRoute.reset();inputRequest.reset();++inputSerial;commands_.clear();flowTargets_.clear();cursor_=0;event_=0;choiceVariable_=0;
}
void EventSequence::begin(const MapEvent& event) {
    if(active())return;
    if(event.pages.empty())commands_=legacyPage(event).commands;
    else if(const auto* page=activePage(event,gameState()))commands_=page->commands;
    else return;
    static const CommonEvents emptyCommon;
    auto program=expanded(commands_,common_?*common_:emptyCommon);
    commands_=std::move(program.commands);
    flowTargets_=std::move(program.targets);
    event_=event.id;cursor_=0;advance();
}
bool EventSequence::choose(std::size_t index){
    if(index>=choices.size() || !validIndex(choiceVariable_))return false;
    gameState().variables[choiceVariable_]=static_cast<int>(index+1);
    choices.clear();choiceVariable_=0;advance();return true;
}
void EventSequence::tick(int elapsedMs){
    if(elapsedMs>0)waitMs=std::max(0,waitMs-elapsedMs);
    advance();
}
void EventSequence::advance(){
    // Even a large expanded command list must give the runtime a chance to render.
    std::size_t budget=256;
    while(budget>0 && message.empty() && !transfer && choices.empty() && !battleRequest && !shopRequest && !moveRoute && !inputRequest && waitMs==0 && cursor_<commands_.size()){
        --budget;
        const auto at=cursor_++;
        const auto& c=commands_[at];
        switch(c.kind){
            case CommandKind::Text:
                dialogue=c.dialogue;message=expandDialogue(c.text,[&](int id){return gameState().variables[id];},true);++messageSerial;break;
            case CommandKind::Transfer:transfer=c.target;break;
            case CommandKind::Switch:if(validIndex(c.index))gameState().switches[c.index]=c.value!=0;break;
            case CommandKind::SetVariable:if(validIndex(c.index))gameState().variables[c.index]=std::clamp(c.value,-maxGameNumber,maxGameNumber);break;
            case CommandKind::AddVariable:if(validIndex(c.index)){
                const auto sum=static_cast<long long>(gameState().variables[c.index])+c.value;
                gameState().variables[c.index]=static_cast<int>(std::clamp(sum,-static_cast<long long>(maxGameNumber),static_cast<long long>(maxGameNumber)));
            }break;
            case CommandKind::ControlVariables:case CommandKind::IfCompare:{
                if(!validVariableOptions(c)){
                    cursor_=commands_.size();break;
                }
                auto& vars=gameState().variables;
                const auto& v=c.variable;
                // Read the source once, before changing any overlapping destination.
                const int operand=v.source==OperandSource::Variable?vars[v.operand]:v.operand;
                if(c.kind==CommandKind::IfCompare){
                    if(!compareVariable(vars[c.index],operand,v.operation))cursor_=flowTargets_[at];
                }else{
                    const int last=v.last?v.last:c.index;
                    if(v.source==OperandSource::Random&&!random_)random_.emplace(std::random_device{}());
                    for(int id=c.index;id<=last;++id){
                        const int rhs=v.source==OperandSource::Random?
                            std::uniform_int_distribution<int>(v.operand,v.upper)(*random_):operand;
                        vars[id]=applyVariable(vars[id],rhs,v.operation);
                    }
                }
                break;
            }
            case CommandKind::IfGameData:case CommandKind::ReadGameData:{
                const auto data=validGameDataQuery(c.gameData)&&dataReader?dataReader(c.gameData):std::optional<int>{};
                if(c.kind==CommandKind::ReadGameData){
                    if(validIndex(c.index))gameState().variables[c.index]=std::clamp(data.value_or(0),-maxGameNumber,maxGameNumber);
                }else{
                    const auto& v=c.variable;
                    if(!data||!validVariableOptions(c))cursor_=flowTargets_[at];
                    else{
                        const int rhs=v.source==OperandSource::Variable?gameState().variables[v.operand]:v.operand;
                        if(!compareVariable(*data,rhs,v.operation))cursor_=flowTargets_[at];
                    }
                }
                break;
            }
            case CommandKind::SelfSwitch:if(c.index>=1 && c.index<=4)gameState().selfSwitches[event_][c.index-1]=c.value!=0;break;
            case CommandKind::IfSwitch:if(!validIndex(c.index) || gameState().switches[c.index]!=(c.value!=0))cursor_=flowTargets_[at];break;
            case CommandKind::IfVariable:if(!validIndex(c.index) || gameState().variables[c.index]<c.value)cursor_=flowTargets_[at];break;
            case CommandKind::IfVariableEqual:if(!validIndex(c.index) || gameState().variables[c.index]!=c.value)cursor_=flowTargets_[at];break;
            case CommandKind::Else:case CommandKind::BreakLoop:case CommandKind::ExitEvent:
                cursor_=flowTargets_[at];break;
            case CommandKind::End:case CommandKind::Loop:case CommandKind::Label:break;
            // Yield on every backward jump, including a label that jumps to itself.
            case CommandKind::RepeatAbove:cursor_=flowTargets_[at];return;
            case CommandKind::JumpLabel:
                cursor_=flowTargets_[at];if(cursor_<=at)return;break;
            case CommandKind::Wait:waitMs=std::clamp(c.value,1,60000);break;
            case CommandKind::Choice:choices=choiceOptions(c.text);choiceVariable_=c.index;break;
            case CommandKind::CallCommon:throw std::logic_error("Unexpanded common call");
            case CommandKind::InputNumber:case CommandKind::NameInput:case CommandKind::SelectItem:
                inputRequest=InputRequest{static_cast<InputKind>(static_cast<int>(c.kind)-static_cast<int>(CommandKind::InputNumber)),c.index,c.value};++inputSerial;break;
            case CommandKind::ChangeFollowers:case CommandKind::GatherFollowers:
                if(followerHandler)followerHandler(c);break;
            case CommandKind::ScrollMap:case CommandKind::ReturnCamera:case CommandKind::ShowBalloon:case CommandKind::ShowAnimation:{
                const int duration=mapVisualHandler?mapVisualHandler(c,event_):-1;
                if(duration<0){message="Map effect target unavailable.";cursor_=commands_.size();}
                else if(c.extra&1)waitMs=duration;
                break;
            }
            case CommandKind::SetMoveRoute:
                moveRoute=ForcedRoute{(c.extra&2)?event_:static_cast<EventId>(c.index),c.text,c.value,(c.extra&1)!=0,0,0,c.routeMotionMs};break;
            case CommandKind::ShowPicture:case CommandKind::MovePicture:case CommandKind::RotatePicture:case CommandKind::TintPicture:case CommandKind::ErasePicture:
                if(pictureHandler)pictureHandler(c);
                if(c.picture.wait && (c.kind==CommandKind::MovePicture || c.kind==CommandKind::TintPicture))waitMs=c.picture.duration;
                break;
            case CommandKind::FadeOut:case CommandKind::FadeIn:case CommandKind::FlashScreen:
            case CommandKind::ShakeScreen:case CommandKind::TintScreen:case CommandKind::WeatherEffect:
                if(screenHandler)screenHandler(c);
                if(c.extra && c.kind!=CommandKind::WeatherEffect)waitMs=c.value;
                break;
            case CommandKind::PlayBGM:case CommandKind::PlayBGS:case CommandKind::PlayME:case CommandKind::PlaySE:
                if(audioHandler)audioHandler(c);break;
            case CommandKind::ChangePartyMember:case CommandKind::ChangeHP:case CommandKind::ChangeMP:
            case CommandKind::RecoverAll:case CommandKind::ChangeState:case CommandKind::ChangeEquipment:
            case CommandKind::ChangeWeapon:case CommandKind::ChangeArmor:
            case CommandKind::ChangeGold:case CommandKind::ChangeItem:case CommandKind::ChangeExp:
                if(!rewardHandler || !rewardHandler(c)){message="Unable to apply party command.";cursor_=commands_.size();}
                break;
            case CommandKind::Battle:battleRequest=BattleRequest{c.index,c.value,c.extra!=0};break;
            case CommandKind::Shop:shopRequest=ShopRequest{c.goods,c.value!=0};break;
            case CommandKind::Script:{
                const auto error=script_?script_(c.text,gameState(),event_):std::string("Lua script runner unavailable");
                if(!error.empty()){
                    cursor_=commands_.size();
                    message="Lua error: "+error.substr(0,512);
                }
                break;
            }
        }
    }
}
bool EventSequence::finishInput(int value){
    if(!inputRequest||inputRequest->kind==InputKind::Name)return false;
    const auto request=*inputRequest;
    if(request.kind==InputKind::Number){
        if(value<0||value>numberInputMax(request.limit))return false;
    }else if(value<0||value>maxGameValues||(value&&(!itemSelectionHandler||!itemSelectionHandler(value))))return false;
    gameState().variables[request.index]=value;inputRequest.reset();++inputSerial;advance();return true;
}
bool EventSequence::finishName(const std::string& name){
    if(!inputRequest||inputRequest->kind!=InputKind::Name||!validInputName(name,inputRequest->limit)||!nameHandler||!nameHandler(inputRequest->index,name))return false;
    inputRequest.reset();++inputSerial;advance();return true;
}
bool EventSequence::cancelInput(){
    if(!inputRequest)return false;
    if(inputRequest->kind==InputKind::Item)gameState().variables[inputRequest->index]=0;
    inputRequest.reset();++inputSerial;advance();return true;
}
bool EventSequence::finishMoveRoute(bool success){
    if(!moveRoute)return false;
    moveRoute.reset();
    if(success)advance();
    else{cursor_=commands_.size();message="Movement route blocked or target unavailable.";}
    return true;
}
bool EventSequence::finishShop(){if(!shopRequest)return false;shopRequest.reset();advance();return true;}
bool EventSequence::finishBattle(int result){
    if(!battleRequest || result<0 || result>3)return false;
    const auto index=battleRequest->resultVariable;
    if(validIndex(index))gameState().variables[index]=result;
    battleRequest.reset();advance();return true;
}
std::optional<PlayerStart> EventSequence::takeTransfer() {
    if(!message.empty())return {};
    auto result=transfer;transfer.reset();return result;
}
}

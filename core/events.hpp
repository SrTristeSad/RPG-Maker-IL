#pragma once
#include "player.hpp"
#include "shop.hpp"
#include "screen_effects.hpp"
#include "pictures.hpp"
#include "map_visuals.hpp"
#include "dialogue.hpp"
#include "event_input.hpp"
#include <array>
#include <functional>
#include <map>
#include <string>
#include <vector>
#include <optional>
#include <random>
namespace il {
using EventId=std::uint32_t;
enum class EventTrigger { Action, Touch, Autorun, Parallel };
constexpr int maxGameValues=999;
constexpr int maxGameNumber=999999999;
constexpr std::size_t maxEventPages=16,maxEventCommands=128;
enum class CommandKind { Text, Transfer, Switch, SetVariable, AddVariable, SelfSwitch, IfSwitch, IfVariable, Else, End, Wait, Choice, IfVariableEqual, CallCommon, Script, Battle, ChangeGold, ChangeItem, ChangeExp, Shop, ChangePartyMember, ChangeHP, ChangeMP, RecoverAll, ChangeState, ChangeEquipment, ChangeWeapon, ChangeArmor, PlayBGM, PlayBGS, PlayME, PlaySE, FadeOut, FadeIn, FlashScreen, ShakeScreen, TintScreen, WeatherEffect, ShowPicture, MovePicture, RotatePicture, TintPicture, ErasePicture, SetMoveRoute, ScrollMap, ReturnCamera, ShowBalloon, ShowAnimation, ChangeFollowers, GatherFollowers, InputNumber, NameInput, SelectItem, Loop, BreakLoop, RepeatAbove, ExitEvent, Label, JumpLabel, ControlVariables, IfCompare, IfGameData, ReadGameData };
enum class OperandSource { Constant, Variable, Random };
enum class VariableOperation { Set, Add, Subtract, Multiply, Divide, Modulo };
enum class VariableComparison { Equal, GreaterEqual, LessEqual, Greater, Less, NotEqual };
struct VariableOptions {
    int operation=0; // VariableOperation or VariableComparison according to command kind
    OperandSource source=OperandSource::Constant;
    int operand=0,upper=0,last=0; // last=0 means a single destination; upper is inclusive random maximum
};
enum class GameDataKind { Gold, ItemCount, WeaponCount, ArmorCount, PartySize, PartyMember,
    ActorLevel, ActorHP, ActorMP, ActorTP, ActorState, ActorWeapon, ActorArmor, ActorParameter, ActorExp };
struct GameDataQuery {
    GameDataKind kind=GameDataKind::Gold;
    int id=0,detail=0;
    bool includeEquipped=false;
};
using GameDataReader=std::function<std::optional<int>(const GameDataQuery&)>;
bool validGameDataQuery(const GameDataQuery&) noexcept;
std::optional<int> readPartyData(const Database&,const Party&,const GameDataQuery&);
struct EventCommand {
    CommandKind kind=CommandKind::Text;
    std::string text{};
    std::optional<PlayerStart> target{};
    int index=1,value=0;
    std::vector<ShopGood> goods{};
    int extra=0; // command-specific flags
    PictureCommand picture{};
    int routeMotionMs=160;
    int effectMs=800;
    DialogueOptions dialogue{};
    VariableOptions variable{};
    GameDataQuery gameData{};
};
struct CommonEvent {
    int id;
    std::string name;
    std::vector<EventCommand> commands{};
};
using CommonEvents=std::vector<CommonEvent>;
constexpr std::size_t maxCommonEvents=256,maxExpandedCommands=4096;
enum class NpcMovement { Custom, Random, Approach };
constexpr std::size_t maxNpcSpriteBytes=2*1024*1024;
struct EventPage {
    EventTrigger trigger=EventTrigger::Action;
    bool solid=true;
    int switchId=0,variableId=0,variableMin=0; // zero disables condition
    std::vector<EventCommand> commands{};
    int selfSwitch=0; // 1-4 = A-D; zero disables condition
    std::string route{}; // D,L,R,U in order
    int routeInterval=350;
    bool repeatRoute=true,skipBlocked=false;
    NpcMovement movement=NpcMovement::Custom;
    std::string spritePng{};
};
struct GameState {
    std::array<bool,maxGameValues+1> switches{};
    std::array<int,maxGameValues+1> variables{};
    std::map<EventId,std::array<bool,4>> selfSwitches;
    bool selfSwitch(EventId event,int index) const noexcept;
};
struct MapEvent {
    EventId id;
    MapId map;
    Cell cell;
    std::string name;
    EventTrigger trigger=EventTrigger::Action;
    bool solid=true;
    std::string message;
    std::optional<PlayerStart> transfer;
    std::vector<EventPage> pages{};
};
constexpr std::size_t maxEvents=4096;
void validateEvents(const std::vector<MapEvent>& events,const std::vector<MapInfo>& maps,const CommonEvents& common={});
bool commonReferencesMap(const CommonEvents& common,MapId map) noexcept;
bool validRoute(const EventPage& page) noexcept;
std::vector<std::string> choiceOptions(const std::string& text);
EventPage legacyPage(const MapEvent& event);
const EventPage* activePage(const MapEvent& event,const GameState& state) noexcept;
bool eventVisible(const MapEvent& event,const GameState& state) noexcept;
bool eventSolid(const MapEvent& event,const GameState& state) noexcept;
bool eventTriggered(const MapEvent& event,const GameState& state,EventTrigger trigger) noexcept;
bool eventReferencesMap(const MapEvent& event,MapId map) noexcept;
Cell adjacentCell(Cell cell,Direction direction) noexcept;
const MapEvent* eventAt(const std::vector<MapEvent>& events,MapId map,Cell cell) noexcept;
const MapEvent* actionEvent(const std::vector<MapEvent>& events,MapId map,Cell cell,Direction direction,const GameState& state=GameState{}) noexcept;
bool eventBlocks(const std::vector<MapEvent>& events,MapId map,Cell cell,const GameState& state=GameState{}) noexcept;
constexpr std::size_t maxScriptBytes=8192;
// Returns an empty string on success or a diagnostic on failure.
using ScriptRunner=std::string(*)(std::string_view,GameState&,EventId);
struct BattleRequest {int troopId,resultVariable;bool allowEscape=false;};
struct ShopRequest {std::vector<ShopGood> goods;bool purchaseOnly=false;};
struct ForcedRoute {
    EventId event=0; // 0 = player
    std::string steps;
    int interval=160;
    bool skipBlocked=false;
    std::size_t cursor=0;
    int remaining=0;
    int motionMs=160;
};
struct EventSequence {
    explicit EventSequence(GameState* shared=nullptr,const CommonEvents* common=nullptr,ScriptRunner script=nullptr):shared_(shared),common_(common),script_(script){}
    GameState state;
    std::function<bool(const EventCommand&)> rewardHandler;
    GameDataReader dataReader;
    std::function<void(const EventCommand&)> audioHandler;
    std::function<void(const EventCommand&)> screenHandler;
    std::function<void(const EventCommand&)> pictureHandler;
    std::function<void(const EventCommand&)> followerHandler;
    std::function<bool(int,const std::string&)> nameHandler;
    std::function<bool(int)> itemSelectionHandler;
    std::function<int(const EventCommand&,EventId)> mapVisualHandler; // duration, negative if target unavailable
    std::string message;
    DialogueOptions dialogue{};
    std::uint64_t messageSerial=0;
    std::optional<PlayerStart> transfer;
    std::vector<std::string> choices;
    int waitMs=0;
    std::optional<BattleRequest> battleRequest;
    bool finishBattle(int result);
    std::optional<ShopRequest> shopRequest;
    bool finishShop();
    std::optional<ForcedRoute> moveRoute;
    bool finishMoveRoute(bool success);
    std::optional<InputRequest> inputRequest;
    std::uint64_t inputSerial=0;
    bool finishInput(int value);
    bool finishName(const std::string& name);
    bool cancelInput();
    bool choose(std::size_t index);
    void tick(int elapsedMs);
    bool active() const noexcept {return !message.empty() || transfer.has_value() || !choices.empty() || waitMs>0 || battleRequest.has_value() || shopRequest.has_value() || moveRoute.has_value() || inputRequest.has_value() || cursor_<commands_.size();}
    void reset(); // reset session and interpreter, retaining callbacks
    void begin(const MapEvent& event);
    void advance();
    void dismissMessage() {message.clear();dialogue={};++messageSerial;advance();}
    std::optional<PlayerStart> takeTransfer();
private:
    GameState* shared_=nullptr;
    const CommonEvents* common_=nullptr;
    ScriptRunner script_=nullptr;
    GameState& gameState() noexcept {return shared_?*shared_:state;}
    std::vector<EventCommand> commands_;
    std::size_t cursor_=0;
    EventId event_=0;
    int choiceVariable_=0;
    std::vector<std::size_t> flowTargets_;
    std::optional<std::mt19937> random_; // created lazily only for random variable commands
};
}

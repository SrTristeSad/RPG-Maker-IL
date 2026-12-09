#pragma once
#include <array>
#include <optional>
#include <string>
#include <string_view>
#include <vector>
#include <cstdint>
namespace il {
using RecordId=std::uint32_t;
constexpr RecordId maxRecordId=999;
constexpr int maxActorLevel=99,maxParameter=999999,maxItemPrice=99999999;
enum class Parameter : std::size_t { MaxHP, MaxMP, Attack, Defense, MagicAttack, MagicDefense, Agility, Luck };
using Parameters=std::array<int,8>;
struct ActorRecord {
    RecordId id=0;
    std::string name,nickname,profile;
    RecordId classId=0;
    int initialLevel=1,maxLevel=99;
    RecordId weaponId=0;
    std::array<RecordId,4> armorIds{}; // shield, head, body, accessory
    std::string battleSpritePng; // 9 x 6 side-view sheet
    std::string characterPng; // 3 x 4 map sprite
};
struct SkillLearning {int level=1;RecordId skillId=0;};
struct ElementRate {RecordId elementId=0;int percent=100;};
struct CombatTraits {
    int hit=100,evasion=0,critical=0;
    std::vector<ElementRate> elements;
};
struct DamageSettings {
    int attackPercent=200,defensePercent=100,variance=0,success=100;
    bool critical=true;
    RecordId stateId=0;
    int stateChance=100;
    int repeats=1;
    RecordId removeStateId=0;
};
struct ClassRecord {
    RecordId id=0;
    std::string name;
    Parameters base{100,20,10,10,10,10,10,10};
    Parameters growth{20,4,2,2,2,2,2,2};
    std::optional<std::vector<SkillLearning>> learnings{}; // absent = legacy all skills
    CombatTraits combat;
};
enum class ItemScope { None, OneAlly, AllAllies };
struct ItemRecord {
    RecordId id=0;
    std::string name,description;
    int icon=0,price=0;
    bool consumable=true;
    ItemScope scope=ItemScope::OneAlly;
    int recoverHP=0,recoverMP=0;
};
enum class SkillScope { OneEnemy, AllEnemies, OneAlly, AllAllies, User };
enum class SkillEffect { PhysicalDamage, MagicDamage, RecoverHP, RecoverMP, DrainHP, DrainMP, Revive };
struct SkillRecord {
    RecordId id=0;
    std::string name,description;
    int icon=0,mpCost=0,tpCost=0,power=0;
    SkillScope scope=SkillScope::OneEnemy;
    SkillEffect effect=SkillEffect::PhysicalDamage;
    RecordId elementId=0;
    RecordId animationId=0;
    DamageSettings damage;
};
struct WeaponRecord {
    RecordId id=0;
    std::string name,description;
    int icon=0,price=0;
    Parameters bonus{};
    RecordId typeId=0;
};
enum class ArmorSlot { Shield, Head, Body, Accessory };
struct ArmorRecord {
    RecordId id=0;
    std::string name,description;
    int icon=0,price=0;
    Parameters bonus{};
    ArmorSlot slot=ArmorSlot::Body;
    RecordId typeId=0;
};
enum class DropKind { Item, Weapon, Armor };
struct EnemyDrop {
    DropKind kind=DropKind::Item;
    RecordId id=0;
    int denominator=1; // 1 in denominator chance
};
enum class EnemyCondition { Always, HpAtMost, MpAtLeast, TurnAtLeast };
struct EnemyAction {
    RecordId skillId=0; // zero: basic attack
    int rating=5;
    EnemyCondition condition=EnemyCondition::Always;
    int threshold=0;
};
constexpr std::size_t maxEnemyActions=32;
struct EnemyRecord {
    RecordId id=0;
    std::string name;
    Parameters parameters{100,10,10,10,10,10,10,10};
    int exp=0,gold=0;
    std::vector<RecordId> skills;
    std::vector<EnemyDrop> drops;
    CombatTraits combat;
    std::vector<EnemyAction> actions;
    std::string battleSpritePng;
};
struct TroopMember {
    RecordId enemyId=0;
    int x=408,y=312;
    bool hidden=false;
};
struct TroopRecord {
    RecordId id=0;
    std::string name;
    std::vector<TroopMember> members;
};
enum class StateRestriction { None, CannotAct };
struct StateRecord {
    RecordId id=0;
    std::string name;
    int icon=0,priority=50;
    StateRestriction restriction=StateRestriction::None;
    int minTurns=1,maxTurns=3;
    bool removeAtBattleEnd=true;
    Parameters rates{100,100,100,100,100,100,100,100};
    int hpRegen=0,mpRegen=0; // signed percentage of base maximum per round
};
constexpr std::size_t maxTroopMembers=8,maxEnemySkills=32,maxEnemyDrops=3;
constexpr int maxReward=99999999;
struct BattleRewards {long long exp=0,gold=0;};
enum class Term : std::size_t { Level, HP, MP, TP, Attack, Guard, Skill, Item, Gold, Round, None, Count };
struct SystemSettings {
    int startingGold=0;
    bool encountersEnabled=true;
    bool showEnemyHP=true;
    bool agilityOrder=false;
    bool sideView=false;
    std::string battlebackPng;
    std::array<std::string,static_cast<std::size_t>(Term::Count)> terms{
        "Lv","HP","MP","TP","Attack","Guard","Skill","Item","Gold","Round","(none)"};
    bool showFollowers=true;
    std::string dialogueFont="Segoe UI";
    int dialogueFontPx=20,windowskin=0,iconset=0;
};
struct TypeRecord {RecordId id=0;std::string name;};
struct AnimationRecord {
    RecordId id=0;
    std::string name;
    std::string png;
    int columns=1,rows=1,frames=1,fps=12;
};
struct AnimationFrame {int x,y,width,height;};
constexpr std::size_t maxAnimationBytes=4*1024*1024;
constexpr std::size_t maxBattleGraphicsBytes=4*1024*1024;
// MZ-style 9 x 6 layout, motion 0..17, frame 0..2.
AnimationFrame sideViewFrame(std::string_view png,int motion,int frame);
AnimationFrame animationFrame(const AnimationRecord&,int frame);
int animationDurationMs(const AnimationRecord&);
struct Database {
    std::vector<ActorRecord> actors;
    std::vector<ClassRecord> classes;
    std::vector<ItemRecord> items;
    std::vector<SkillRecord> skills;
    std::vector<WeaponRecord> weapons;
    std::vector<ArmorRecord> armors;
    std::vector<EnemyRecord> enemies;
    std::vector<TroopRecord> troops;
    std::vector<StateRecord> states;
    std::vector<AnimationRecord> animations;
    SystemSettings system;
    std::vector<TypeRecord> elements,weaponTypes,armorTypes;

};
const std::string& term(const Database&,Term);
void validateDatabase(const Database& database);
const ActorRecord* findActor(const Database& database,RecordId id) noexcept;
const ClassRecord* findClass(const Database& database,RecordId id) noexcept;
const ItemRecord* findItem(const Database& database,RecordId id) noexcept;
const SkillRecord* findSkill(const Database&,RecordId) noexcept;
const WeaponRecord* findWeapon(const Database&,RecordId) noexcept;
const ArmorRecord* findArmor(const Database&,RecordId) noexcept;
const EnemyRecord* findEnemy(const Database&,RecordId) noexcept;
const TroopRecord* findTroop(const Database&,RecordId) noexcept;
const AnimationRecord* findAnimation(const Database&,RecordId) noexcept;
const StateRecord* findState(const Database&,RecordId) noexcept;
BattleRewards troopRewards(const Database&,const TroopRecord&);
Parameters stateParameters(const Parameters&,const StateRecord&);
Parameters actorParameters(const Database&,const ActorRecord&,int level);
std::vector<RecordId> learnedSkills(const Database& db,RecordId actorId,int level);
Parameters classParameters(const ClassRecord& record,int level);
}

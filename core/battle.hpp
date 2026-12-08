#pragma once
#include "database.hpp"
#include <map>
#include <random>
#include <optional>
namespace il {
constexpr int maxPartySize=4,maxInventoryCount=99;
struct Battler {
    RecordId id=0;
    std::string name;
    Parameters parameters{};
    int hp=0,mp=0,tp=0;
    bool guarding=false;
    std::map<RecordId,int> states;
    CombatTraits combat;
    bool alive() const noexcept {return hp>0;}
};
struct PartyActor {
    Battler battler;
    int level=1;
    long long exp=0;
    RecordId weaponId=0;
    std::array<RecordId,4> armorIds{};
};
struct Party {
    std::vector<PartyActor> actors;
    std::map<std::pair<DropKind,RecordId>,int> inventory;
    long long gold=0;
    std::map<RecordId,PartyActor> reserves; // departed actors retain their progress
    int count(DropKind kind,RecordId id) const;
    bool changeItem(DropKind kind,RecordId id,int delta);
    bool useItem(const Database& db,RecordId id,std::size_t target);
    // Slots: 0 weapon, 1 shield, 2 head, 3 body, 4 accessory. ID 0 unequips.
    bool equip(const Database& db,std::size_t actor,int slot,RecordId id);
    bool moveActor(std::size_t from,std::size_t to);
    bool changeMember(const Database&,RecordId,bool add);
    PartyActor* findMember(RecordId) noexcept;
    bool changeHp(RecordId,int delta,bool allowKnockout);
    bool changeMp(RecordId,int delta);
    bool recoverAll(RecordId);
    bool changeState(const Database&,RecordId,int signedStateId);
    bool changeEquipment(const Database&,RecordId,int slot,RecordId equipmentId);
    bool useSkill(const Database& db,std::size_t actor,RecordId id,std::size_t target);
    void changeGold(long long delta);
    void gainExperience(const Database& db,long long amount);
};
Party createParty(const Database& db,const std::vector<RecordId>& ids);
Parameters effectiveParameters(const Database& db,const Battler& battler);
bool applyState(const Database& db,Battler& battler,RecordId id,int turns);
enum class BattleResult { Ongoing, Victory, Defeat, Escaped };
enum class BattleAction { Attack, Guard, Skill, Item };
class Battle {
public:
    Battle(const Database& db,Party& party,RecordId troopId,std::uint32_t seed=1,bool allowEscape=false);
    BattleResult result() const noexcept {return result_;}
    const std::vector<Battler>& enemies() const noexcept {return enemies_;}
    const std::vector<TroopMember>& members() const noexcept {return members_;}
    std::size_t actorTurn() const noexcept {return actorTurn_;}
    const std::string& log() const noexcept {return log_;}
    int round() const noexcept {return round_;}
    bool act(BattleAction action,std::size_t target=0,RecordId id=0);
    void advanceRestrictedRound();
    bool canEscape() const noexcept {return allowEscape_;}
    bool escape();
private:
    const Database& db_;
    Party& party_;
    std::vector<Battler> enemies_;
    std::vector<TroopMember> members_;
    std::mt19937 rng_;
    BattleResult result_=BattleResult::Ongoing;
    std::size_t actorTurn_=0;
    int round_=1;
    std::string log_;
    bool allowEscape_=false;
    int escapeAttempts_=0;
    struct Turn {bool enemy;std::size_t index;int agility;};
    std::vector<Turn> turnOrder_;
    std::size_t turnCursor_=0;
    void buildTurnOrder();
    void advanceAgility(bool finishCurrent);
    void enemyAction(std::size_t index);
    void cleanup();
    bool cannotAct(const Battler& b) const;
    bool attack(Battler& source,Battler& target,int power,bool magical,RecordId element=0,const DamageSettings& settings=DamageSettings{},SkillEffect effect=SkillEffect::PhysicalDamage);
    bool roll(int percent);
    bool skill(Battler& source,const SkillRecord& skill,const std::vector<Battler*>& allies,const std::vector<Battler*>& opponents,std::size_t target);
    void enemyTurn();
    void nextActor();
    void finishRound();
    void evaluate();
};
}

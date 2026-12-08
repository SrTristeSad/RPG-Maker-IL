#include "battle.hpp"
#include <algorithm>
#include <limits>
#include <set>
#include <stdexcept>
namespace il {
namespace {
constexpr long long maxMoney=999999999;
constexpr long long maxExp=999999999;
int bounded(long long n,int upper){return static_cast<int>(std::clamp(n,0LL,static_cast<long long>(upper)));}
Battler makeBattler(RecordId id,const std::string& name,Parameters p){return {id,name,p,p[0],p[1]};}
std::vector<Battler*> partyTargets(Party& party){
    std::vector<Battler*> result;for(auto& a:party.actors)result.push_back(&a.battler);return result;
}
std::vector<Battler*> enemyTargets(std::vector<Battler>& enemies){
    std::vector<Battler*> result;for(auto& e:enemies)result.push_back(&e);return result;
}
std::size_t firstAlive(const std::vector<Battler*>& targets){
    for(std::size_t i=0;i<targets.size();++i)if(targets[i]->alive())return i;
    return targets.size();
}
void recover(Battler& b,int hp,int mp){
    if(!b.alive())return;
    b.hp=bounded(static_cast<long long>(b.hp)+hp,b.parameters[0]);
    b.mp=bounded(static_cast<long long>(b.mp)+mp,b.parameters[1]);
}
}
int Party::count(DropKind kind,RecordId id) const {
    const auto it=inventory.find({kind,id});return it==inventory.end()?0:it->second;
}
bool Party::changeItem(DropKind kind,RecordId id,int delta){
    if(!id || id>maxRecordId || static_cast<int>(kind)<0 || static_cast<int>(kind)>2)return false;
    const auto key=std::make_pair(kind,id);
    const auto value=static_cast<long long>(count(kind,id))+delta;
    if(value<0 || value>maxInventoryCount)return false;
    if(value==0)inventory.erase(key);else inventory[key]=static_cast<int>(value);
    return true;
}
bool Party::useItem(const Database& db,RecordId id,std::size_t target){
    const auto* item=findItem(db,id);
    if(!item || count(DropKind::Item,id)==0 || item->scope==ItemScope::None)return false;
    if(item->scope==ItemScope::OneAlly && (target>=actors.size() || !actors[target].battler.alive()))return false;
    if(item->scope==ItemScope::AllAllies && std::none_of(actors.begin(),actors.end(),[](const auto& a){return a.battler.alive();}))return false;
    if(item->scope==ItemScope::OneAlly)recover(actors[target].battler,item->recoverHP,item->recoverMP);
    else for(auto& a:actors)recover(a.battler,item->recoverHP,item->recoverMP);
    if(item->consumable)changeItem(DropKind::Item,id,-1);
    return true;
}
void Party::changeGold(long long delta){gold+=std::clamp(delta,-gold,maxMoney-gold);}
void Party::gainExperience(const Database& db,long long amount){
    if(amount<0)return;
    for(auto& a:actors){
        const auto* def=findActor(db,a.battler.id);if(!def)continue;
        a.exp+=std::min(amount,maxExp-a.exp);
        const int previous=a.level;
        while(a.level<def->maxLevel && a.exp>=100LL*a.level*a.level)++a.level;
        if(a.level!=previous){
            const auto old=a.battler.parameters;
            a.battler.parameters=actorParameters(db,*def,a.level);
            if(a.battler.alive())a.battler.hp=bounded(static_cast<long long>(a.battler.hp)+a.battler.parameters[0]-old[0],a.battler.parameters[0]);
            a.battler.mp=bounded(static_cast<long long>(a.battler.mp)+a.battler.parameters[1]-old[1],a.battler.parameters[1]);
        }
    }
}
Party createParty(const Database& db,const std::vector<RecordId>& ids){
    if(ids.size()>maxPartySize)throw std::invalid_argument("Too many party members");
    Party party;std::set<RecordId> seen;
    for(auto id:ids){
        const auto* def=findActor(db,id);
        if(!def || !seen.insert(id).second)throw std::invalid_argument("Invalid party member");
        const int level=def->initialLevel;
        party.actors.push_back({makeBattler(id,def->name,actorParameters(db,*def,level)),level,100LL*(level-1)*(level-1)});
    }
    return party;
}
Parameters effectiveParameters(const Database& db,const Battler& b){
    auto result=b.parameters;
    for(const auto& entry:b.states)if(const auto* s=findState(db,entry.first))result=stateParameters(result,*s);
    return result;
}
bool applyState(const Database& db,Battler& b,RecordId id,int turns){
    const auto* state=findState(db,id);
    if(!state || !b.alive() || turns<state->minTurns || turns>state->maxTurns)return false;
    if(turns==0)b.states.erase(id);else b.states[id]=turns;
    return true;
}
Battle::Battle(const Database& db,Party& party,RecordId troopId,std::uint32_t seed):db_(db),party_(party),rng_(seed){
    const auto* troop=findTroop(db,troopId);
    if(!troop || party.actors.empty())throw std::invalid_argument("Battle requires troop and party");
    for(const auto& member:troop->members){
        if(member.hidden)continue; // reveal command is not implemented
        const auto* enemy=findEnemy(db,member.enemyId);
        if(!enemy)throw std::invalid_argument("Missing enemy");
        members_.push_back(member);enemies_.push_back(makeBattler(enemy->id,enemy->name,enemy->parameters));
    }
    if(enemies_.empty())throw std::invalid_argument("Troop has no visible enemies");
    for(auto& a:party_.actors)a.battler.guarding=false;
    evaluate();nextActor();
}
bool Battle::cannotAct(const Battler& b) const{
    if(!b.alive())return true;
    for(const auto& entry:b.states)if(const auto* s=findState(db_,entry.first);s && s->restriction==StateRestriction::CannotAct)return true;
    return false;
}
void Battle::attack(Battler& source,Battler& target,int power,bool magical){
    const auto a=effectiveParameters(db_,source),b=effectiveParameters(db_,target);
    const auto offense=a[magical?4:2],defense=b[magical?5:3];
    long long damage=std::max(1LL,static_cast<long long>(offense)*2+power-defense);
    if(target.guarding)damage=std::max(1LL,damage/2);
    const int actual=static_cast<int>(std::min(damage,static_cast<long long>(target.hp)));
    target.hp-=actual;source.tp=std::min(100,source.tp+5);
    log_=source.name+" hits "+target.name+" for "+std::to_string(actual);
}
bool Battle::skill(Battler& source,const SkillRecord& s,const std::vector<Battler*>& allies,const std::vector<Battler*>& opponents,std::size_t target){
    if(source.mp<s.mpCost || source.tp<s.tpCost)return false;
    const bool damage=s.effect==SkillEffect::PhysicalDamage || s.effect==SkillEffect::MagicDamage;
    const bool enemy=s.scope==SkillScope::OneEnemy || s.scope==SkillScope::AllEnemies;
    if(damage!=enemy)return false;
    std::vector<Battler*> selected;
    if(s.scope==SkillScope::User)selected.push_back(&source);
    else{
        const auto& list=enemy?opponents:allies;
        if(s.scope==SkillScope::AllEnemies || s.scope==SkillScope::AllAllies){for(auto* b:list)if(b->alive())selected.push_back(b);}
        else if(target<list.size() && list[target]->alive())selected.push_back(list[target]);
    }
    if(selected.empty())return false;
    source.mp-=s.mpCost;source.tp-=s.tpCost;
    for(auto* b:selected){
        if(damage)attack(source,*b,s.power,s.effect==SkillEffect::MagicDamage);
        else recover(*b,s.effect==SkillEffect::RecoverHP?s.power:0,s.effect==SkillEffect::RecoverMP?s.power:0);
    }
    log_=source.name+" uses "+s.name;return true;
}
bool Battle::act(BattleAction action,std::size_t target,RecordId id){
    if(result_!=BattleResult::Ongoing || actorTurn_>=party_.actors.size())return false;
    auto& actor=party_.actors[actorTurn_].battler;
    if(cannotAct(actor))return false;
    switch(action){
        case BattleAction::Attack:
            if(target>=enemies_.size() || !enemies_[target].alive())return false;
            attack(actor,enemies_[target],0,false);break;
        case BattleAction::Guard:actor.guarding=true;log_=actor.name+" guards";break;
        case BattleAction::Skill:{
            const auto* s=findSkill(db_,id);
            const auto learned=learnedSkills(db_,actor.id,party_.actors[actorTurn_].level);
            if(!s || std::find(learned.begin(),learned.end(),id)==learned.end() || !skill(actor,*s,partyTargets(party_),enemyTargets(enemies_),target))return false;
            break;
        }
        case BattleAction::Item:
            if(!party_.useItem(db_,id,target))return false;
            log_=actor.name+" uses item";break;
        default:return false;
    }
    evaluate();++actorTurn_;nextActor();return true;
}
void Battle::enemyTurn(){
    auto allies=partyTargets(party_),opponents=enemyTargets(enemies_);
    for(auto& e:enemies_){
        if(cannotAct(e))continue;
        const auto target=firstAlive(allies);if(target==allies.size())break;
        bool used=false;
        if(const auto* def=findEnemy(db_,e.id))for(auto id:def->skills){
            const auto* s=findSkill(db_,id);if(!s)continue;
            const bool enemy=s->scope==SkillScope::OneEnemy || s->scope==SkillScope::AllEnemies;
            const auto selected=enemy?target:firstAlive(opponents);
            if(skill(e,*s,opponents,allies,selected)){used=true;break;}
        }
        if(!used)attack(e,*allies[target],0,false);
        evaluate();if(result_!=BattleResult::Ongoing)return;
    }
}
void Battle::finishRound(){
    auto update=[](Battler& b){
        b.guarding=false;
        for(auto it=b.states.begin();it!=b.states.end();){if(--it->second<=0)it=b.states.erase(it);else ++it;}
    };
    for(auto& a:party_.actors)update(a.battler);
    for(auto& e:enemies_)update(e);
    ++round_;actorTurn_=0;
}
void Battle::nextActor(){
    // If every actor is restricted, advance only one enemy round per call.
    if(result_!=BattleResult::Ongoing)return;
    while(actorTurn_<party_.actors.size() && cannotAct(party_.actors[actorTurn_].battler))++actorTurn_;
    if(actorTurn_==party_.actors.size()){
        enemyTurn();if(result_!=BattleResult::Ongoing)return;
        finishRound();
        while(actorTurn_<party_.actors.size() && cannotAct(party_.actors[actorTurn_].battler))++actorTurn_;
    }
}
void Battle::advanceRestrictedRound(){if(result_==BattleResult::Ongoing && actorTurn_>=party_.actors.size())nextActor();}
void Battle::evaluate(){
    if(result_!=BattleResult::Ongoing)return;
    if(std::none_of(party_.actors.begin(),party_.actors.end(),[](const auto& a){return a.battler.alive();})){
        result_=BattleResult::Defeat;log_="Defeat";
    }else if(std::none_of(enemies_.begin(),enemies_.end(),[](const auto& b){return b.alive();})){
        result_=BattleResult::Victory;long long exp=0,gold=0;
        for(const auto& enemy:enemies_)if(const auto* def=findEnemy(db_,enemy.id)){
            exp+=def->exp;gold+=def->gold;
            for(const auto& drop:def->drops)if(std::uniform_int_distribution<int>(1,drop.denominator)(rng_)==1)
                party_.changeItem(drop.kind,drop.id,1);
        }
        party_.gold=std::min(maxMoney,party_.gold+gold);party_.gainExperience(db_,exp);
        log_="Victory! EXP "+std::to_string(exp)+" / Gold "+std::to_string(gold);
    }
    if(result_!=BattleResult::Ongoing)for(auto& a:party_.actors){
        a.battler.guarding=false;
        for(auto it=a.battler.states.begin();it!=a.battler.states.end();){
            const auto* state=findState(db_,it->first);
            if(state && state->removeAtBattleEnd)it=a.battler.states.erase(it);else ++it;
        }
    }
}
}

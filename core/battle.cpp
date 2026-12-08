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
Battler makeBattler(RecordId id,const std::string& name,Parameters p,const CombatTraits& combat){Battler b{id,name,p,p[0],p[1]};b.combat=combat;return b;}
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
namespace {
ActorRecord equippedDefinition(const ActorRecord& def,const PartyActor& actor){
    auto result=def;result.weaponId=actor.weaponId;result.armorIds=actor.armorIds;return result;
}
void updateEquipmentStats(const Database& db,const ActorRecord& def,PartyActor& actor,bool levelUp){
    const auto old=actor.battler.parameters;
    const auto next=actorParameters(db,equippedDefinition(def,actor),actor.level);
    const bool alive=actor.battler.alive();
    actor.battler.parameters=next;
    // Equipment changes do not heal; level-up preserves the missing HP/MP.
    if(alive)actor.battler.hp=std::clamp(actor.battler.hp+(levelUp?next[0]-old[0]:0),1,next[0]);
    actor.battler.mp=bounded(static_cast<long long>(actor.battler.mp)+(levelUp?next[1]-old[1]:0),next[1]);
}
}
bool Party::equip(const Database& db,std::size_t index,int slot,RecordId id){
    if(index>=actors.size() || slot<0 || slot>4)return false;
    const auto& actor=actors[index];
    const auto* def=findActor(db,actor.battler.id);if(!def)return false;
    const auto kind=slot==0?DropKind::Weapon:DropKind::Armor;
    const auto old=slot==0?actor.weaponId:actor.armorIds[slot-1];
    if(old==id)return true;
    if(id){
        if(count(kind,id)<1)return false;
        if(slot==0){if(!findWeapon(db,id))return false;}
        else{const auto* armor=findArmor(db,id);if(!armor || static_cast<int>(armor->slot)!=slot-1)return false;}
    }
    if(old && count(kind,old)>=maxInventoryCount)return false;
    auto next=actor;
    if(slot==0)next.weaponId=id;else next.armorIds[slot-1]=id;
    updateEquipmentStats(db,*def,next,false);
    auto items=inventory;
    if(id){auto it=items.find({kind,id});if(--it->second==0)items.erase(it);}
    if(old)++items[{kind,old}];
    inventory=std::move(items);actors[index]=std::move(next);return true;
}
PartyActor* Party::findMember(RecordId id) noexcept{
    for(auto& a:actors)if(a.battler.id==id)return &a;
    auto it=reserves.find(id);return it==reserves.end()?nullptr:&it->second;
}
bool Party::changeMember(const Database& db,RecordId id,bool add){
    if(!findActor(db,id))return false;
    auto it=std::find_if(actors.begin(),actors.end(),[&](const auto& a){return a.battler.id==id;});
    if(add){
        if(it!=actors.end())return true;
        if(actors.size()>=maxPartySize)return false;
        auto reserve=reserves.find(id);
        if(reserve!=reserves.end()){actors.push_back(reserve->second);reserves.erase(reserve);}
        else{auto initial=createParty(db,{id});actors.push_back(std::move(initial.actors.front()));}
    }else if(it!=actors.end()){
        reserves.insert_or_assign(id,*it);actors.erase(it);
    }
    return true;
}
namespace {
template<class F> bool affectActors(Party& party,RecordId id,F fn){
    if(!id){for(auto& a:party.actors)fn(a.battler);return true;}
    if(auto* a=party.findMember(id)){fn(a->battler);return true;}
    return false;
}
}
bool Party::changeHp(RecordId id,int delta,bool allowKnockout){
    return affectActors(*this,id,[&](Battler& b){
        if(!b.alive())return;
        const auto hp=static_cast<long long>(b.hp)+delta;
        b.hp=static_cast<int>(std::clamp(hp,allowKnockout?0LL:1LL,static_cast<long long>(b.parameters[0])));
    });
}
bool Party::changeMp(RecordId id,int delta){
    return affectActors(*this,id,[&](Battler& b){b.mp=bounded(static_cast<long long>(b.mp)+delta,b.parameters[1]);});
}
bool Party::recoverAll(RecordId id){
    return affectActors(*this,id,[](Battler& b){b.hp=b.parameters[0];b.mp=b.parameters[1];b.tp=0;b.states.clear();b.guarding=false;});
}
bool Party::changeState(const Database& db,RecordId id,int signedStateId){
    if(!signedStateId || signedStateId < -static_cast<int>(maxRecordId) || signedStateId>static_cast<int>(maxRecordId))return false;
    const auto stateId=static_cast<RecordId>(signedStateId<0?-signedStateId:signedStateId);
    const auto* state=findState(db,stateId);if(!state)return false;
    return affectActors(*this,id,[&](Battler& b){
        if(signedStateId<0)b.states.erase(stateId);
        else if(b.alive() && state->maxTurns>0)b.states[stateId]=std::max(1,state->minTurns);
    });
}
bool Party::changeEquipment(const Database& db,RecordId id,int slot,RecordId equipmentId){
    const auto it=std::find_if(actors.begin(),actors.end(),[&](const auto& a){return a.battler.id==id;});
    return it!=actors.end() && equip(db,static_cast<std::size_t>(it-actors.begin()),slot,equipmentId);
}
bool Party::moveActor(std::size_t from,std::size_t to){
    if(from>=actors.size() || to>=actors.size())return false;
    if(from<to)std::rotate(actors.begin()+from,actors.begin()+from+1,actors.begin()+to+1);
    else if(to<from)std::rotate(actors.begin()+to,actors.begin()+from,actors.begin()+from+1);
    return true;
}
bool Party::useSkill(const Database& db,std::size_t index,RecordId id,std::size_t target){
    if(index>=actors.size())return false;
    auto& source=actors[index].battler;const auto* skill=findSkill(db,id);
    if(!source.alive() || !skill || source.mp<skill->mpCost || source.tp<skill->tpCost)return false;
    const auto learned=learnedSkills(db,source.id,actors[index].level);
    if(std::find(learned.begin(),learned.end(),id)==learned.end())return false;
    if(skill->effect!=SkillEffect::RecoverHP && skill->effect!=SkillEffect::RecoverMP)return false;
    for(const auto& entry:source.states)if(const auto* state=findState(db,entry.first);state && state->restriction==StateRestriction::CannotAct)return false;
    std::vector<Battler*> selected;
    if(skill->scope==SkillScope::User)selected.push_back(&source);
    else if(skill->scope==SkillScope::OneAlly && target<actors.size() && actors[target].battler.alive())selected.push_back(&actors[target].battler);
    else if(skill->scope==SkillScope::AllAllies){for(auto& a:actors)if(a.battler.alive())selected.push_back(&a.battler);}
    if(selected.empty())return false;
    source.mp-=skill->mpCost;source.tp-=skill->tpCost;
    for(auto* a:selected)recover(*a,skill->effect==SkillEffect::RecoverHP?skill->power:0,skill->effect==SkillEffect::RecoverMP?skill->power:0);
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
            updateEquipmentStats(db,*def,a,true);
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
        party.actors.push_back({makeBattler(id,def->name,actorParameters(db,*def,level),findClass(db,def->classId)->combat),level,100LL*(level-1)*(level-1),def->weaponId,def->armorIds});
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
Battle::Battle(const Database& db,Party& party,RecordId troopId,std::uint32_t seed,bool allowEscape):db_(db),party_(party),rng_(seed),allowEscape_(allowEscape){
    const auto* troop=findTroop(db,troopId);
    if(!troop || party.actors.empty())throw std::invalid_argument("Battle requires troop and party");
    for(const auto& member:troop->members){
        if(member.hidden)continue; // reveal command is not implemented
        const auto* enemy=findEnemy(db,member.enemyId);
        if(!enemy)throw std::invalid_argument("Missing enemy");
        members_.push_back(member);enemies_.push_back(makeBattler(enemy->id,enemy->name,enemy->parameters,enemy->combat));
    }
    if(enemies_.empty())throw std::invalid_argument("Troop has no visible enemies");
    for(auto& a:party_.actors)a.battler.guarding=false;
    evaluate();if(db_.system.agilityOrder){buildTurnOrder();advanceAgility(false);}else nextActor();
}
bool Battle::cannotAct(const Battler& b) const{
    if(!b.alive())return true;
    for(const auto& entry:b.states)if(const auto* s=findState(db_,entry.first);s && s->restriction==StateRestriction::CannotAct)return true;
    return false;
}
bool Battle::roll(int percent){
    if(percent<=0)return false;if(percent>=100)return true;
    return std::uniform_int_distribution<int>(1,100)(rng_)<=percent;
}
bool Battle::attack(Battler& source,Battler& target,int power,bool magical,RecordId element,const DamageSettings& settings,SkillEffect effect){
    if(!roll(settings.success)||!roll(source.combat.hit)||roll(target.combat.evasion)){
        log_=source.name+" misses "+target.name;return false;
    }
    const auto a=effectiveParameters(db_,source),b=effectiveParameters(db_,target);
    const auto offense=a[magical?4:2],defense=b[magical?5:3];
    long long damage=std::max(1LL,static_cast<long long>(offense)*settings.attackPercent/100+power-static_cast<long long>(defense)*settings.defensePercent/100);
    if(element)for(const auto& rate:target.combat.elements)if(rate.elementId==element){damage=damage*rate.percent/100;break;}
    const bool critical=settings.critical&&roll(source.combat.critical);
    if(critical)damage*=3;
    if(settings.variance>0 && damage>0){
        const auto range=damage*settings.variance/100;
        damage+=std::uniform_int_distribution<long long>(-range,range)(rng_);
    }
    if(target.guarding && damage>0)damage=std::max(1LL,damage/2);
    const bool mp=effect==SkillEffect::DrainMP;
    auto& resource=mp?target.mp:target.hp;
    const int actual=static_cast<int>(std::clamp(damage,0LL,static_cast<long long>(resource)));
    resource-=actual;source.tp=std::min(100,source.tp+5);
    if(effect==SkillEffect::DrainHP)recover(source,actual,0);
    if(effect==SkillEffect::DrainMP)recover(source,0,actual);
    log_=source.name+(critical?" critically hits ":" hits ")+target.name+" for "+std::to_string(actual)+(mp?" MP":" HP");
    return true;
}
bool Battle::skill(Battler& source,const SkillRecord& s,const std::vector<Battler*>& allies,const std::vector<Battler*>& opponents,std::size_t target){
    if(source.mp<s.mpCost || source.tp<s.tpCost)return false;
    const bool damage=s.effect==SkillEffect::PhysicalDamage || s.effect==SkillEffect::MagicDamage || s.effect==SkillEffect::DrainHP || s.effect==SkillEffect::DrainMP;
    const bool revive=s.effect==SkillEffect::Revive;
    const auto eligible=[&](const Battler& b){return revive?!b.alive():b.alive();};
    const bool enemy=s.scope==SkillScope::OneEnemy || s.scope==SkillScope::AllEnemies;
    if(damage!=enemy || (revive&&s.scope==SkillScope::User))return false;
    std::vector<Battler*> selected;
    if(s.scope==SkillScope::User)selected.push_back(&source);
    else{
        const auto& list=enemy?opponents:allies;
        if(s.scope==SkillScope::AllEnemies || s.scope==SkillScope::AllAllies){for(auto* b:list)if(eligible(*b))selected.push_back(b);}
        else if(target<list.size() && eligible(*list[target]))selected.push_back(list[target]);
    }
    if(selected.empty())return false;
    source.mp-=s.mpCost;source.tp-=s.tpCost;
    std::string report=source.name+" uses "+s.name;
    for(int repeat=0;repeat<s.damage.repeats;++repeat)for(auto* b:selected){
        if(!eligible(*b))continue;
        bool hit=false;
        if(damage){
            hit=attack(source,*b,s.power,s.effect!=SkillEffect::PhysicalDamage,s.elementId,s.damage,s.effect);report+="; "+log_;
        }else if((hit=roll(s.damage.success))){
            if(revive){b->hp=std::clamp(s.power,1,b->parameters[0]);b->guarding=false;report+="; revives "+b->name;}
            else recover(*b,s.effect==SkillEffect::RecoverHP?s.power:0,s.effect==SkillEffect::RecoverMP?s.power:0);
        }else report+="; misses "+b->name;
        if(hit && s.damage.removeStateId)b->states.erase(s.damage.removeStateId);
        if(hit && b->alive() && s.damage.stateId && roll(s.damage.stateChance)){
            if(const auto* state=findState(db_,s.damage.stateId);state && state->maxTurns>0){
                const int turns=std::uniform_int_distribution<int>(std::max(1,state->minTurns),state->maxTurns)(rng_);
                applyState(db_,*b,state->id,turns);
            }
        }
    }
    log_=std::move(report);return true;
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
    evaluate();if(db_.system.agilityOrder)advanceAgility(true);else{++actorTurn_;nextActor();}return true;
}
void Battle::enemyAction(std::size_t index){
    auto& e=enemies_[index];if(cannotAct(e))return;
    auto allies=partyTargets(party_),opponents=enemyTargets(enemies_);
    const auto target=firstAlive(allies);if(target==allies.size())return;
    auto use=[&](RecordId id){
        if(!id){attack(e,*allies[target],0,false);return true;}
        const auto* s=findSkill(db_,id);if(!s)return false;
        const bool hostile=s->scope==SkillScope::OneEnemy||s->scope==SkillScope::AllEnemies;
        std::size_t selected=target;
        if(!hostile){
            selected=firstAlive(opponents);
            if(s->effect==SkillEffect::Revive){
                selected=opponents.size();for(std::size_t i=0;i<opponents.size();++i)if(!opponents[i]->alive()){selected=i;break;}
                if(selected==opponents.size())return false;
            }else if(s->scope==SkillScope::OneAlly)for(std::size_t i=0;i<opponents.size();++i)
                if(opponents[i]->alive() && static_cast<long long>(opponents[i]->hp)*opponents[selected]->parameters[0]<static_cast<long long>(opponents[selected]->hp)*opponents[i]->parameters[0])selected=i;
        }
        return skill(e,*s,opponents,allies,selected);
    };
    bool used=false;
    if(const auto* def=findEnemy(db_,e.id)){
        if(def->actions.empty()){
            for(auto id:def->skills)if(use(id)){used=true;break;}
        }else{
            std::vector<const EnemyAction*> options;
            int total=0;
            for(const auto& action:def->actions){
                bool allowed=false;
                switch(action.condition){
                    case EnemyCondition::Always:allowed=true;break;
                    case EnemyCondition::HpAtMost:allowed=static_cast<long long>(e.hp)*100<=static_cast<long long>(e.parameters[0])*action.threshold;break;
                    case EnemyCondition::MpAtLeast:allowed=e.parameters[1]>0&&static_cast<long long>(e.mp)*100>=static_cast<long long>(e.parameters[1])*action.threshold;break;
                    case EnemyCondition::TurnAtLeast:allowed=round_>=action.threshold;break;
                }
                if(!allowed)continue;
                if(action.skillId){
                    const auto* s=findSkill(db_,action.skillId);if(!s||e.mp<s->mpCost||e.tp<s->tpCost)continue;
                    const bool damage=s->effect==SkillEffect::PhysicalDamage||s->effect==SkillEffect::MagicDamage||s->effect==SkillEffect::DrainHP||s->effect==SkillEffect::DrainMP;
                    const bool hostile=s->scope==SkillScope::OneEnemy||s->scope==SkillScope::AllEnemies;
                    if(damage!=hostile)continue;
                    if(s->effect==SkillEffect::Revive&&(s->scope==SkillScope::User||std::none_of(opponents.begin(),opponents.end(),[](const auto* b){return !b->alive();})))continue;
                }
                options.push_back(&action);total+=action.rating;
            }
            if(total>0){
                int ticket=std::uniform_int_distribution<int>(1,total)(rng_);
                for(const auto* action:options){ticket-=action->rating;if(ticket<=0){used=use(action->skillId);break;}}
            }
        }
    }
    if(!used)attack(e,*allies[target],0,false);
    evaluate();
}
void Battle::enemyTurn(){
    for(std::size_t i=0;i<enemies_.size()&&result_==BattleResult::Ongoing;++i)enemyAction(i);
}
void Battle::buildTurnOrder(){
    turnOrder_.clear();turnCursor_=0;actorTurn_=party_.actors.size();
    for(std::size_t i=0;i<party_.actors.size();++i)if(party_.actors[i].battler.alive())
        turnOrder_.push_back({false,i,effectiveParameters(db_,party_.actors[i].battler)[6]});
    for(std::size_t i=0;i<enemies_.size();++i)if(enemies_[i].alive())
        turnOrder_.push_back({true,i,effectiveParameters(db_,enemies_[i])[6]});
    std::stable_sort(turnOrder_.begin(),turnOrder_.end(),[](const Turn& a,const Turn& b){return a.agility>b.agility;});
}
void Battle::advanceAgility(bool finishCurrent){
    if(result_!=BattleResult::Ongoing)return;
    if(finishCurrent&&turnCursor_<turnOrder_.size())++turnCursor_;
    actorTurn_=party_.actors.size();
    // At most one round rollover per call, including when every actor is restricted.
    bool rolled=false;
    while(result_==BattleResult::Ongoing){
        if(turnCursor_>=turnOrder_.size()){
            if(rolled)return;
            finishRound();if(result_!=BattleResult::Ongoing)return;buildTurnOrder();rolled=true;
        }
        if(turnCursor_>=turnOrder_.size())return;
        const auto turn=turnOrder_[turnCursor_];
        if(turn.enemy){
            // After rollover defer enemy-only continuation until the next explicit advance
            // if no party member can act, to avoid repeated automatic rounds.
            if(rolled && std::none_of(party_.actors.begin(),party_.actors.end(),[&](const auto& a){return !cannotAct(a.battler);}))return;
            enemyAction(turn.index);++turnCursor_;
        }else if(cannotAct(party_.actors[turn.index].battler))++turnCursor_;
        else{actorTurn_=turn.index;return;}
    }
}
bool Battle::escape(){
    if(!allowEscape_||result_!=BattleResult::Ongoing||actorTurn_>=party_.actors.size()||cannotAct(party_.actors[actorTurn_].battler))return false;
    long long allyAgility=0,enemyAgility=0;int allies=0,enemies=0;
    for(const auto& a:party_.actors)if(a.battler.alive()){allyAgility+=effectiveParameters(db_,a.battler)[6];++allies;}
    for(const auto& e:enemies_)if(e.alive()){enemyAgility+=effectiveParameters(db_,e)[6];++enemies;}
    const long long ally=allyAgility/std::max(1,allies),enemy=enemyAgility/std::max(1,enemies);
    const int chance=static_cast<int>(std::clamp(50*ally/std::max(1LL,enemy)+10LL*escapeAttempts_,5LL,100LL));
    if(roll(chance)){result_=BattleResult::Escaped;log_="Escaped!";cleanup();return true;}
    escapeAttempts_=std::min(escapeAttempts_+1,10);
    if(db_.system.agilityOrder)advanceAgility(true);else{++actorTurn_;nextActor();}
    if(result_==BattleResult::Ongoing)log_="Escape failed";
    return true;
}
void Battle::finishRound(){
    auto update=[&](Battler& b){
        b.guarding=false;
        if(b.alive()){
            long long hp=0,mp=0;
            for(const auto& [id,turns]:b.states)if(const auto* state=findState(db_,id)){
                hp+=static_cast<long long>(b.parameters[0])*state->hpRegen/100;
                mp+=static_cast<long long>(b.parameters[1])*state->mpRegen/100;
            }
            b.hp=bounded(static_cast<long long>(b.hp)+hp,b.parameters[0]);
            b.mp=bounded(static_cast<long long>(b.mp)+mp,b.parameters[1]);
        }
        for(auto it=b.states.begin();it!=b.states.end();){if(--it->second<=0)it=b.states.erase(it);else ++it;}
    };
    for(auto& a:party_.actors)update(a.battler);
    for(auto& e:enemies_)update(e);
    ++round_;actorTurn_=0;evaluate();
}
void Battle::nextActor(){
    // If every actor is restricted, advance only one enemy round per call.
    if(result_!=BattleResult::Ongoing)return;
    while(actorTurn_<party_.actors.size() && cannotAct(party_.actors[actorTurn_].battler))++actorTurn_;
    if(actorTurn_==party_.actors.size()){
        enemyTurn();if(result_!=BattleResult::Ongoing)return;
        finishRound();if(result_!=BattleResult::Ongoing)return;
        while(actorTurn_<party_.actors.size() && cannotAct(party_.actors[actorTurn_].battler))++actorTurn_;
    }
}
void Battle::advanceRestrictedRound(){if(result_==BattleResult::Ongoing && actorTurn_>=party_.actors.size()){if(db_.system.agilityOrder)advanceAgility(false);else nextActor();}}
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
    if(result_!=BattleResult::Ongoing)cleanup();
}
void Battle::cleanup(){
    for(auto& a:party_.actors){
        a.battler.guarding=false;
        for(auto it=a.battler.states.begin();it!=a.battler.states.end();){
            const auto* state=findState(db_,it->first);
            if(state && state->removeAtBattleEnd)it=a.battler.states.erase(it);else ++it;
        }
    }
}
}

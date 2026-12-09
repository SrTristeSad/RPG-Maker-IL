#include "database.hpp"
#include "tileset.hpp"
#include "player.hpp"
#include <algorithm>
#include <set>
#include <stdexcept>
namespace il {
namespace {
template<class T> const T* find(const std::vector<T>& records,RecordId id) noexcept {
    for(const auto& record:records)if(record.id==id)return &record;
    return nullptr;
}
template<class T> void validateRecords(const std::vector<T>& records){
    if(records.size()>maxRecordId)throw std::invalid_argument("Too many database records");
    std::set<RecordId> ids;
    for(const auto& r:records)
        if(!r.id || r.id>maxRecordId || !ids.insert(r.id).second || r.name.empty() || r.name.size()>256)
            throw std::invalid_argument("Invalid or duplicate database ID/name");
}
bool bounded(int value,int max){return value>=0 && value<=max;}
}
const ActorRecord* findActor(const Database& db,RecordId id) noexcept{return find(db.actors,id);}
const ClassRecord* findClass(const Database& db,RecordId id) noexcept{return find(db.classes,id);}
const ItemRecord* findItem(const Database& db,RecordId id) noexcept{return find(db.items,id);}
const SkillRecord* findSkill(const Database& db,RecordId id) noexcept{return find(db.skills,id);}
const WeaponRecord* findWeapon(const Database& db,RecordId id) noexcept{return find(db.weapons,id);}
const ArmorRecord* findArmor(const Database& db,RecordId id) noexcept{return find(db.armors,id);}
const EnemyRecord* findEnemy(const Database& db,RecordId id) noexcept{return find(db.enemies,id);}
const TroopRecord* findTroop(const Database& db,RecordId id) noexcept{return find(db.troops,id);}
const StateRecord* findState(const Database& db,RecordId id) noexcept{return find(db.states,id);}
const std::string& term(const Database& db,Term key){return db.system.terms.at(static_cast<std::size_t>(key));}
const AnimationRecord* findAnimation(const Database& db,RecordId id) noexcept{return find(db.animations,id);}
AnimationFrame animationFrame(const AnimationRecord& a,int frame){
    if(a.columns<1 || a.columns>16 || a.rows<1 || a.rows>16 || a.frames<1 || a.frames>a.columns*a.rows ||
       a.fps<1 || a.fps>60 || frame<0 || frame>=a.frames)throw std::invalid_argument("Invalid animation grid or frame");
    const auto size=pngImageSize(a.png);
    if(size.width%a.columns || size.height%a.rows)throw std::invalid_argument("PNG dimensions must divide into animation grid");
    const int w=size.width/a.columns,h=size.height/a.rows;
    return {frame%a.columns*w,frame/a.columns*h,w,h};
}
int animationDurationMs(const AnimationRecord& a){
    animationFrame(a,0);return (a.frames*1000+a.fps-1)/a.fps;
}
AnimationFrame sideViewFrame(std::string_view png,int motion,int frame){
    const auto size=pngImageSize(png);
    if(size.width%9 || size.height%6 || motion<0 || motion>=18 || frame<0 || frame>=3)
        throw std::invalid_argument("Invalid side-view sheet or frame (expected 9 x 6)");
    const int w=size.width/9,h=size.height/6;
    return {(motion/6*3+frame)*w,(motion%6)*h,w,h};
}
void validateDatabase(const Database& db){
    std::size_t graphics=0;
    const auto graphic=[&](const std::string& png,bool sheet){
        if(png.empty())return;
        if(png.size()>maxBattleGraphicsBytes-graphics)throw std::invalid_argument("Battle graphics budget exceeded");
        if(sheet)sideViewFrame(png,0,0);else pngImageSize(png);
        graphics+=png.size();
    };
    graphic(db.system.battlebackPng,false);
    std::size_t characterBytes=0;
    for(const auto& a:db.actors){
        graphic(a.battleSpritePng,true);
        if(!a.characterPng.empty()){
            if(a.characterPng.size()>maxTilesetBytes-characterBytes)throw std::invalid_argument("Actor map sprite budget exceeded");
            characterSheetSize(a.characterPng);characterBytes+=a.characterPng.size();
        }
    }
    for(const auto& e:db.enemies)graphic(e.battleSpritePng,false);
    validateRecords(db.animations);
    std::size_t bytes=0;
    for(const auto& a:db.animations){
        animationFrame(a,0);
        if(a.png.size()>maxAnimationBytes-bytes)throw std::invalid_argument("Animation PNG budget exceeded");
        bytes+=a.png.size();
    }
    for(const auto& s:db.skills)if(s.animationId && !findAnimation(db,s.animationId))throw std::invalid_argument("Missing skill animation");
    validateRecords(db.elements);validateRecords(db.weaponTypes);validateRecords(db.armorTypes);
    if(db.system.dialogueFont.empty() || db.system.dialogueFont.size()>128 || db.system.dialogueFont.find_first_of("\r\n")!=std::string::npos ||
       db.system.dialogueFontPx<16 || db.system.dialogueFontPx>28 || db.system.windowskin<0 || db.system.windowskin>999 || db.system.iconset<0 || db.system.iconset>999)
        throw std::invalid_argument("Invalid dialogue style");
    if(!bounded(db.system.startingGold,maxReward))throw std::invalid_argument("Invalid starting gold");
    for(const auto& text:db.system.terms)
        if(text.empty() || text.size()>64 || text.find_first_of("\r\n\t")!=std::string::npos)
            throw std::invalid_argument("Invalid system term");
    for(const auto& s:db.skills)if(s.elementId && !find(db.elements,s.elementId))throw std::invalid_argument("Missing skill element");
    for(const auto& w:db.weapons)if(w.typeId && !find(db.weaponTypes,w.typeId))throw std::invalid_argument("Missing weapon type");
    for(const auto& a:db.armors)if(a.typeId && !find(db.armorTypes,a.typeId))throw std::invalid_argument("Missing armor type");
    validateRecords(db.actors);validateRecords(db.classes);validateRecords(db.items);
    validateRecords(db.skills);validateRecords(db.weapons);validateRecords(db.armors);
    validateRecords(db.enemies);validateRecords(db.troops);validateRecords(db.states);
    const auto validateCombat=[&](const CombatTraits& traits){
        if(!bounded(traits.hit,100)||!bounded(traits.evasion,100)||!bounded(traits.critical,100)||traits.elements.size()>maxRecordId)
            throw std::invalid_argument("Invalid combat rates");
        std::set<RecordId> seen;
        for(const auto& rate:traits.elements)
            if(!find(db.elements,rate.elementId)||!bounded(rate.percent,1000)||!seen.insert(rate.elementId).second)
                throw std::invalid_argument("Invalid elemental rate");
    };
    for(const auto& klass:db.classes)validateCombat(klass.combat);
    for(const auto& enemy:db.enemies)validateCombat(enemy.combat);
    for(const auto& skill:db.skills){
        const auto& v=skill.damage;
        if(!bounded(v.attackPercent,1000)||!bounded(v.defensePercent,1000)||!bounded(v.variance,100)||!bounded(v.success,100)||
           !bounded(v.stateChance,100)||v.repeats<1||v.repeats>9||(v.stateId&&!findState(db,v.stateId))||(v.removeStateId&&!findState(db,v.removeStateId)))throw std::invalid_argument("Invalid skill combat settings");
    }
    for(const auto& e:db.enemies){
        if(e.parameters[0]<1 || !std::all_of(e.parameters.begin(),e.parameters.end(),[](int n){return bounded(n,maxParameter);}) ||
           !bounded(e.exp,maxReward) || !bounded(e.gold,maxReward) || e.skills.size()>maxEnemySkills || e.drops.size()>maxEnemyDrops)
            throw std::invalid_argument("Invalid enemy");
        if(e.actions.size()>maxEnemyActions)throw std::invalid_argument("Too many enemy actions");
        for(const auto& action:e.actions){
            if((action.skillId&&!findSkill(db,action.skillId))||action.rating<1||action.rating>9||
               static_cast<int>(action.condition)<0||static_cast<int>(action.condition)>3||action.threshold<0||
               (action.condition==EnemyCondition::HpAtMost&&action.threshold>100)||
               (action.condition==EnemyCondition::MpAtLeast&&action.threshold>100)||
               (action.condition==EnemyCondition::TurnAtLeast&&(action.threshold<1||action.threshold>9999))||
               (action.condition==EnemyCondition::Always&&action.threshold!=0))throw std::invalid_argument("Invalid enemy action");
        }
        std::set<RecordId> skills;
        for(auto id:e.skills)if(!findSkill(db,id) || !skills.insert(id).second)throw std::invalid_argument("Invalid enemy skill");
        for(const auto& drop:e.drops){
            bool found=false;
            switch(drop.kind){
                case DropKind::Item:found=findItem(db,drop.id)!=nullptr;break;
                case DropKind::Weapon:found=findWeapon(db,drop.id)!=nullptr;break;
                case DropKind::Armor:found=findArmor(db,drop.id)!=nullptr;break;
            }
            if(!found || drop.denominator<1 || drop.denominator>1000)throw std::invalid_argument("Invalid enemy drop");
        }
    }
    for(const auto& troop:db.troops){
        if(troop.members.empty() || troop.members.size()>maxTroopMembers)throw std::invalid_argument("Invalid troop size");
        for(const auto& m:troop.members)if(!findEnemy(db,m.enemyId) || !bounded(m.x,815) || !bounded(m.y,623))
            throw std::invalid_argument("Invalid troop member");
    }
    for(const auto& s:db.states){
        if(s.hpRegen < -100 || s.hpRegen>100 || s.mpRegen < -100 || s.mpRegen>100 || !bounded(s.icon,65535) || !bounded(s.priority,100) || s.minTurns<0 || s.maxTurns<s.minTurns || s.maxTurns>999 ||
           (s.restriction!=StateRestriction::None && s.restriction!=StateRestriction::CannotAct) ||
           !std::all_of(s.rates.begin(),s.rates.end(),[](int n){return bounded(n,1000);}))
            throw std::invalid_argument("Invalid state");
    }
    const auto validEquipment=[](const auto& item){
        return item.description.size()<=4096 && bounded(item.icon,65535) && bounded(item.price,maxItemPrice) &&
            std::all_of(item.bonus.begin(),item.bonus.end(),[](int n){return n>=-maxParameter && n<=maxParameter;});
    };
    for(const auto& w:db.weapons)if(!validEquipment(w))throw std::invalid_argument("Invalid weapon");
    for(const auto& a:db.armors)if(!validEquipment(a)||static_cast<int>(a.slot)<0||static_cast<int>(a.slot)>3)
        throw std::invalid_argument("Invalid armor");
    for(const auto& s:db.skills)if(s.description.size()>4096 || !bounded(s.icon,65535) || !bounded(s.mpCost,maxParameter) ||
        !bounded(s.tpCost,100) || !bounded(s.power,maxParameter) || static_cast<int>(s.scope)<0 || static_cast<int>(s.scope)>4 ||
        static_cast<int>(s.effect)<0 || static_cast<int>(s.effect)>6)throw std::invalid_argument("Invalid skill");
    for(const auto& c:db.classes){
        if(c.learnings){
            std::set<RecordId> seen;
            if(c.learnings->size()>maxRecordId)throw std::invalid_argument("Too many skill learnings");
            for(const auto& learning:*c.learnings)if(learning.level<1 || learning.level>maxActorLevel || !findSkill(db,learning.skillId) || !seen.insert(learning.skillId).second)
                throw std::invalid_argument("Invalid or duplicate class skill learning");
        }
        for(std::size_t i=0;i<c.base.size();++i){
            if(!bounded(c.base[i],maxParameter) || !bounded(c.growth[i],maxParameter))
                throw std::invalid_argument("Invalid class parameter");
        }
        if(c.base[0]<1)throw std::invalid_argument("Class Max HP must be positive");
    }
    for(const auto& a:db.actors){
        if(!findClass(db,a.classId) || a.initialLevel<1 || a.maxLevel>maxActorLevel || a.initialLevel>a.maxLevel ||
           a.nickname.size()>256 || a.profile.size()>4096)
            throw std::invalid_argument("Invalid actor class, level or text");
        if(a.weaponId && !findWeapon(db,a.weaponId))throw std::invalid_argument("Missing actor weapon");
        for(std::size_t i=0;i<a.armorIds.size();++i)if(a.armorIds[i]){
            const auto* armor=findArmor(db,a.armorIds[i]);
            if(!armor || static_cast<std::size_t>(armor->slot)!=i)throw std::invalid_argument("Missing or incompatible actor armor");
        }
    }
    for(const auto& item:db.items){
        if(item.description.size()>4096 || !bounded(item.icon,65535) || !bounded(item.price,maxItemPrice) ||
           !bounded(item.recoverHP,maxParameter) || !bounded(item.recoverMP,maxParameter) ||
           (item.scope!=ItemScope::None && item.scope!=ItemScope::OneAlly && item.scope!=ItemScope::AllAllies))
            throw std::invalid_argument("Invalid item attributes");
    }
}
BattleRewards troopRewards(const Database& db,const TroopRecord& troop){
    BattleRewards rewards;
    for(const auto& member:troop.members){
        const auto* enemy=findEnemy(db,member.enemyId);
        if(!enemy)throw std::invalid_argument("Unknown troop enemy");
        rewards.exp+=enemy->exp;rewards.gold+=enemy->gold;
    }
    return rewards; // potential total, not awarded until battle logic exists
}
Parameters stateParameters(const Parameters& base,const StateRecord& state){
    Parameters result{};
    for(std::size_t i=0;i<8;++i){
        const auto value=static_cast<long long>(base[i])*state.rates[i]/100;
        result[i]=static_cast<int>(std::clamp(value,static_cast<long long>(i==0?1:0),static_cast<long long>(maxParameter)));
    }
    return result;
}
Parameters actorParameters(const Database& db,const ActorRecord& actor,int level){
    const auto* klass=findClass(db,actor.classId);
    if(!klass || level>actor.maxLevel)throw std::invalid_argument("Invalid actor class or level");
    const auto base=classParameters(*klass,level);
    std::array<long long,8> sum{};
    for(std::size_t i=0;i<8;++i)sum[i]=base[i];
    const auto add=[&](const Parameters& bonus){for(std::size_t i=0;i<8;++i)sum[i]+=bonus[i];};
    if(actor.weaponId){const auto* w=findWeapon(db,actor.weaponId);if(!w)throw std::invalid_argument("Missing weapon");add(w->bonus);}
    for(std::size_t i=0;i<4;++i)if(actor.armorIds[i]){
        const auto* a=findArmor(db,actor.armorIds[i]);
        if(!a || static_cast<std::size_t>(a->slot)!=i)throw std::invalid_argument("Invalid armor slot");add(a->bonus);
    }
    Parameters result{};
    for(std::size_t i=0;i<8;++i)result[i]=static_cast<int>(std::clamp(sum[i],static_cast<long long>(i==0?1:0),static_cast<long long>(maxParameter)));
    return result;
}
std::vector<RecordId> learnedSkills(const Database& db,RecordId actorId,int level){
    std::vector<RecordId> result;
    const auto* a=findActor(db,actorId);if(!a)return result;
    const auto* c=findClass(db,a->classId);if(!c)return result;
    if(!c->learnings){for(const auto& s:db.skills)result.push_back(s.id);}
    else for(const auto& l:*c->learnings)if(l.level<=level)result.push_back(l.skillId);
    return result;
}
Parameters classParameters(const ClassRecord& c,int level){
    if(level<1 || level>maxActorLevel)throw std::invalid_argument("Invalid level");
    Parameters result{};
    for(std::size_t i=0;i<result.size();++i){
        const auto value=static_cast<long long>(c.base[i])+static_cast<long long>(level-1)*c.growth[i];
        result[i]=static_cast<int>(std::clamp(value,static_cast<long long>(i==0?1:0),static_cast<long long>(maxParameter)));
    }
    return result;
}
}

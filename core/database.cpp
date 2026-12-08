#include "database.hpp"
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
void validateDatabase(const Database& db){
    validateRecords(db.actors);validateRecords(db.classes);validateRecords(db.items);
    validateRecords(db.skills);validateRecords(db.weapons);validateRecords(db.armors);
    const auto validEquipment=[](const auto& item){
        return item.description.size()<=4096 && bounded(item.icon,65535) && bounded(item.price,maxItemPrice) &&
            std::all_of(item.bonus.begin(),item.bonus.end(),[](int n){return n>=-maxParameter && n<=maxParameter;});
    };
    for(const auto& w:db.weapons)if(!validEquipment(w))throw std::invalid_argument("Invalid weapon");
    for(const auto& a:db.armors)if(!validEquipment(a)||static_cast<int>(a.slot)<0||static_cast<int>(a.slot)>3)
        throw std::invalid_argument("Invalid armor");
    for(const auto& s:db.skills)if(s.description.size()>4096 || !bounded(s.icon,65535) || !bounded(s.mpCost,maxParameter) ||
        !bounded(s.tpCost,100) || !bounded(s.power,maxParameter) || static_cast<int>(s.scope)<0 || static_cast<int>(s.scope)>4 ||
        static_cast<int>(s.effect)<0 || static_cast<int>(s.effect)>3)throw std::invalid_argument("Invalid skill");
    for(const auto& c:db.classes){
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

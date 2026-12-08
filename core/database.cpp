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
void validateDatabase(const Database& db){
    validateRecords(db.actors);validateRecords(db.classes);validateRecords(db.items);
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
    }
    for(const auto& item:db.items){
        if(item.description.size()>4096 || !bounded(item.icon,65535) || !bounded(item.price,maxItemPrice) ||
           !bounded(item.recoverHP,maxParameter) || !bounded(item.recoverMP,maxParameter) ||
           (item.scope!=ItemScope::None && item.scope!=ItemScope::OneAlly && item.scope!=ItemScope::AllAllies))
            throw std::invalid_argument("Invalid item attributes");
    }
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

#include "encounters.hpp"
#include <algorithm>
#include <set>
#include <stdexcept>
namespace il {
void validateEncounters(const std::vector<EncounterTable>& tables,const std::vector<MapInfo>& maps,const Database& db){
    if(tables.size()>maps.size())throw std::invalid_argument("Too many encounter tables");
    std::set<MapId> seen;
    for(const auto& t:tables){
        if(!seen.insert(t.map).second || std::none_of(maps.begin(),maps.end(),[&](const auto& m){return m.id==t.map;}) ||
           t.steps<1 || t.steps>999 || t.entries.empty() || t.entries.size()>maxEncounterEntries)
            throw std::invalid_argument("Invalid encounter table");
        for(const auto& e:t.entries)if(!findTroop(db,e.troopId) || e.region<0 || e.region>255 || e.weight<1 || e.weight>999)
            throw std::invalid_argument("Invalid encounter troop, region or weight");
    }
}
std::optional<RecordId> Encounters::step(const std::vector<EncounterTable>& tables,MapId map,int region){
    const auto table=std::find_if(tables.begin(),tables.end(),[&](const auto& t){return t.map==map;});
    if(map_!=map){map_=map;remaining_=0;}
    if(table==tables.end())return {};
    int total=0;
    for(const auto& e:table->entries)if(e.region==0 || e.region==region)total+=e.weight;
    if(total<=0)return {};
    if(remaining_<=0)remaining_=1+std::uniform_int_distribution<int>(0,table->steps-1)(random_)+std::uniform_int_distribution<int>(0,table->steps-1)(random_);
    if(--remaining_>0)return {};
    int roll=std::uniform_int_distribution<int>(1,total)(random_);
    for(const auto& e:table->entries)if(e.region==0 || e.region==region){roll-=e.weight;if(roll<=0)return e.troopId;}
    return {};
}
}

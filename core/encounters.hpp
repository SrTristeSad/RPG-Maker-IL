#pragma once
#include "database.hpp"
#include "map_catalog.hpp"
#include <optional>
#include <random>
namespace il {
struct EncounterEntry {RecordId troopId=0;int region=0,weight=10;};
struct EncounterTable {MapId map=0;int steps=30;std::vector<EncounterEntry> entries;};
constexpr std::size_t maxEncounterEntries=8;
void validateEncounters(const std::vector<EncounterTable>& tables,const std::vector<MapInfo>& maps,const Database& db);
class Encounters {
public:
    explicit Encounters(std::uint32_t seed=1):random_(seed){}
    std::optional<RecordId> step(const std::vector<EncounterTable>& tables,MapId map,int region);
    void reset() noexcept {map_=0;remaining_=0;}
private:
    std::mt19937 random_;
    MapId map_=0;
    int remaining_=0;
};
}

#include "encounters.hpp"
#include <iostream>
#include <stdexcept>
#define CHECK(e) do{if(!(e)){std::cerr<<"Failed at "<<__LINE__<<'\n';return 1;}}while(false)
int main(){
    using namespace il;
    Database db;db.troops.push_back({1,"Test",{}});
    std::vector<MapInfo> maps{{1,0,"World",5,5},{2,1,"Home",4,4}};
    std::vector<EncounterTable> tables{{1,1,{{1,5,10}}}};
    validateEncounters(tables,maps,db);Encounters clock;
    CHECK(!clock.step(tables,1,4));CHECK(clock.step(tables,1,5)==1);
    CHECK(!clock.step(tables,2,5));CHECK(clock.step(tables,1,5)==1);
    tables[0].entries[0].weight=0;
    bool rejected=false;try{validateEncounters(tables,maps,db);}catch(const std::invalid_argument&){rejected=true;}CHECK(rejected);
    std::cout<<"Encounter tests passed\n";
}

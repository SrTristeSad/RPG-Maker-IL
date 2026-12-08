#include "database.hpp"
#include <iostream>
#include <stdexcept>
#define CHECK(e) do{if(!(e)){std::cerr<<"Failed at "<<__LINE__<<'\n';return 1;}}while(false)
template<class F> bool rejects(F fn){try{fn();}catch(const std::invalid_argument&){return true;}return false;}
int main(){
    using namespace il;
    Database db;validateDatabase(db);
    db.classes.push_back({1,"Warrior"});
    db.actors.push_back({1,"Hero","","",1,1,99});
    db.items.push_back({1,"Potion","Restore HP",0,50,true,ItemScope::OneAlly,100,0});
    validateDatabase(db);
    CHECK(findClass(db,1) && findActor(db,1) && findItem(db,1) && !findActor(db,2));
    const auto params=classParameters(db.classes[0],10);
    CHECK(params[0]==280 && params[1]==56 && params[2]==28);
    CHECK(rejects([&]{classParameters(db.classes[0],0);}));
    auto invalid=db;invalid.classes.clear();CHECK(rejects([&]{validateDatabase(invalid);}));
    invalid=db;invalid.actors.push_back(db.actors[0]);CHECK(rejects([&]{validateDatabase(invalid);}));
    invalid=db;invalid.actors[0].initialLevel=99;invalid.actors[0].maxLevel=5;CHECK(rejects([&]{validateDatabase(invalid);}));
    invalid=db;invalid.items[0].price=-1;CHECK(rejects([&]{validateDatabase(invalid);}));
    invalid=db;invalid.classes[0].base[0]=0;CHECK(rejects([&]{validateDatabase(invalid);}));
    invalid=db;invalid.items[0].scope=static_cast<ItemScope>(99);CHECK(rejects([&]{validateDatabase(invalid);}));
    auto capped=db.classes[0];capped.growth[0]=maxParameter;CHECK(classParameters(capped,99)[0]==maxParameter);
    std::cout<<"Database tests passed\n";
}

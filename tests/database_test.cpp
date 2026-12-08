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
    db.skills.push_back({1,"Fire","",0,5,0,30,SkillScope::OneEnemy,SkillEffect::MagicDamage});
    WeaponRecord sword;sword.id=1;sword.name="Sword";sword.bonus[2]=15;db.weapons.push_back(sword);
    ArmorRecord armor;armor.id=1;armor.name="Plate";armor.bonus[3]=20;armor.bonus[6]=-5;db.armors.push_back(armor);
    db.actors[0].weaponId=1;db.actors[0].armorIds[2]=1;
    validateDatabase(db);
    CHECK(findSkill(db,1)&&findWeapon(db,1)&&findArmor(db,1));
    auto equipped=actorParameters(db,db.actors[0],1);
    CHECK(equipped[2]==25 && equipped[3]==30 && equipped[6]==5);
    invalid=db;invalid.weapons.clear();CHECK(rejects([&]{validateDatabase(invalid);}));
    invalid=db;invalid.actors[0].armorIds[0]=1;CHECK(rejects([&]{validateDatabase(invalid);}));
    invalid=db;invalid.skills[0].tpCost=101;CHECK(rejects([&]{validateDatabase(invalid);}));
    EnemyRecord slime;slime.id=1;slime.name="Slime";slime.exp=8;slime.gold=3;slime.skills={1};slime.drops={{DropKind::Item,1,4}};
    db.enemies.push_back(slime);db.troops.push_back({1,"Slimes",{{1,100,200,false},{1,200,200,true}}});
    StateRecord state;state.id=1;state.name="Weak";state.rates[2]=50;db.states.push_back(state);
    validateDatabase(db);CHECK(findEnemy(db,1)&&findTroop(db,1)&&findState(db,1));
    const auto rewards=troopRewards(db,db.troops[0]);CHECK(rewards.exp==16 && rewards.gold==6);
    CHECK(stateParameters(equipped,state)[2]==12);
    invalid=db;invalid.enemies.clear();CHECK(rejects([&]{validateDatabase(invalid);}));
    invalid=db;invalid.skills.clear();CHECK(rejects([&]{validateDatabase(invalid);}));
    invalid=db;invalid.items.clear();CHECK(rejects([&]{validateDatabase(invalid);}));
    invalid=db;invalid.enemies[0].drops[0].denominator=0;CHECK(rejects([&]{validateDatabase(invalid);}));
    invalid=db;invalid.troops[0].members[0].x=816;CHECK(rejects([&]{validateDatabase(invalid);}));
    invalid=db;invalid.states[0].minTurns=4;CHECK(rejects([&]{validateDatabase(invalid);}));
    db.elements.push_back({1,"Fire"});db.weaponTypes.push_back({1,"Sword"});db.armorTypes.push_back({1,"Heavy"});
    db.skills[0].elementId=1;db.weapons[0].typeId=1;db.armors[0].typeId=1;
    db.system.startingGold=50;db.system.encountersEnabled=false;db.system.terms[static_cast<std::size_t>(Term::Gold)]="G";
    validateDatabase(db);CHECK(term(db,Term::Gold)=="G");
    invalid=db;invalid.elements.clear();CHECK(rejects([&]{validateDatabase(invalid);}));
    invalid=db;invalid.weaponTypes.clear();CHECK(rejects([&]{validateDatabase(invalid);}));
    invalid=db;invalid.system.startingGold=-1;CHECK(rejects([&]{validateDatabase(invalid);}));
    invalid=db;invalid.system.terms[0]="";CHECK(rejects([&]{validateDatabase(invalid);}));
    std::string png("\x89PNG\r\n\x1a\n",8);
    png.append("\0\0\0\x0d" "IHDR",8);png.append("\0\0\0\x60\0\0\0\x30",8);png.resize(33,'\0');
    db.animations.push_back({1,"Spark",png,2,1,2,10});db.skills[0].animationId=1;validateDatabase(db);
    const auto frame=animationFrame(db.animations[0],1);CHECK(frame.x==48 && frame.width==48 && animationDurationMs(db.animations[0])==200);
    invalid=db;invalid.animations.clear();CHECK(rejects([&]{validateDatabase(invalid);}));
    invalid=db;invalid.animations[0].columns=5;CHECK(rejects([&]{validateDatabase(invalid);}));
    invalid=db;invalid.animations[0].frames=3;CHECK(rejects([&]{validateDatabase(invalid);}));
    auto side=png;side.replace(16,8,std::string("\0\0\0\x5a\0\0\0\x3c",8));
    db.actors[0].battleSpritePng=side;db.enemies[0].battleSpritePng=png;db.system.sideView=true;db.system.battlebackPng=png;validateDatabase(db);
    CHECK(sideViewFrame(side,6,0).x==30&&sideViewFrame(side,6,0).y==0);
    invalid=db;invalid.actors[0].battleSpritePng=png;CHECK(rejects([&]{validateDatabase(invalid);}));
    std::cout<<"Database tests passed\n";
}

#include "battle.hpp"
#include <iostream>
#define CHECK(e) do{if(!(e)){std::cerr<<"Failed at "<<__LINE__<<'\n';return 1;}}while(false)
int main(){
    using namespace il;
    Database db;db.classes.push_back({1,"Hero class"});
    db.actors.push_back({1,"Hero","","",1,1,99});
    db.items.push_back({1,"Potion","",0,0,true,ItemScope::OneAlly,25,5});
    db.skills.push_back({1,"Fire","",0,5,0,30,SkillScope::OneEnemy,SkillEffect::MagicDamage});
    EnemyRecord enemy;enemy.id=1;enemy.name="Slime";enemy.parameters={20,0,4,0,0,0,0,0};
    enemy.exp=100;enemy.gold=10;enemy.drops={{DropKind::Item,1,1}};
    db.enemies.push_back(enemy);db.troops.push_back({1,"Slime group",{{1,100,100,false},{1,200,100,true}}});
    StateRecord stun;stun.id=1;stun.name="Stun";stun.restriction=StateRestriction::CannotAct;db.states.push_back(stun);
    validateDatabase(db);auto party=createParty(db,{1});
    CHECK(party.actors[0].battler.hp==100 && party.actors[0].battler.mp==20);
    CHECK(!party.changeItem(DropKind::Item,1,-1));CHECK(party.changeItem(DropKind::Item,1,1));
    party.actors[0].battler.hp=50;CHECK(party.useItem(db,1,0));CHECK(party.actors[0].battler.hp==75 && party.count(DropKind::Item,1)==0);
    Battle battle(db,party,1);CHECK(battle.enemies().size()==1);
    CHECK(!battle.act(BattleAction::Attack,1));CHECK(battle.act(BattleAction::Guard));CHECK(battle.round()==2);
    CHECK(battle.act(BattleAction::Skill,0,1));CHECK(battle.result()==BattleResult::Victory);
    CHECK(party.gold==10 && party.actors[0].level==2 && party.count(DropKind::Item,1)==1);
    CHECK(!battle.act(BattleAction::Attack));CHECK(party.gold==10);
    auto restricted=createParty(db,{1});CHECK(applyState(db,restricted.actors[0].battler,1,2));
    Battle wait(db,restricted,1);CHECK(wait.actorTurn()==1);wait.advanceRestrictedRound();CHECK(wait.actorTurn()==0);
    auto defeated=createParty(db,{1});defeated.actors[0].battler.hp=1;
    Battle loss(db,defeated,1);CHECK(loss.act(BattleAction::Guard));CHECK(loss.result()==BattleResult::Defeat && defeated.gold==0);
    db.classes[0].learnings=std::vector<SkillLearning>{{2,1}};
    auto learner=createParty(db,{1});Battle learning(db,learner,1);
    CHECK(learnedSkills(db,1,1).empty() && !learning.act(BattleAction::Skill,0,1));
    learner.gainExperience(db,100);CHECK(learner.actors[0].level==2 && learnedSkills(db,1,2).size()==1);
    CHECK(learning.act(BattleAction::Skill,0,1));
    learner.changeGold(-999);CHECK(learner.gold==0);learner.changeGold(50);CHECK(learner.gold==50);
    WeaponRecord sword;sword.id=1;sword.name="Sword";sword.bonus[2]=10;db.weapons.push_back(sword);
    WeaponRecord axe;axe.id=2;axe.name="Axe";axe.bonus[2]=20;db.weapons.push_back(axe);
    ArmorRecord helmet;helmet.id=1;helmet.name="Helmet";helmet.slot=ArmorSlot::Head;helmet.bonus[0]=50;db.armors.push_back(helmet);
    db.actors[0].weaponId=1;
    db.actors.push_back({2,"Mage","","",1,1,99});
    db.skills.push_back({2,"Heal","",0,3,0,20,SkillScope::OneAlly,SkillEffect::RecoverHP});
    db.classes[0].learnings->push_back({1,2});
    validateDatabase(db);
    auto field=createParty(db,{1,2});
    CHECK(field.actors[0].weaponId==1 && field.actors[0].battler.parameters[2]==20);
    CHECK(field.changeItem(DropKind::Weapon,2,1));
    CHECK(field.equip(db,0,0,2) && field.count(DropKind::Weapon,2)==0 && field.count(DropKind::Weapon,1)==1);
    CHECK(field.actors[0].battler.parameters[2]==30);
    field.gainExperience(db,100);CHECK(field.actors[0].level==2 && field.actors[0].battler.parameters[2]==32);
    CHECK(field.changeItem(DropKind::Weapon,2,99));CHECK(!field.equip(db,0,0,1));
    CHECK(field.actors[0].weaponId==2 && field.count(DropKind::Weapon,1)==1);
    CHECK(field.changeItem(DropKind::Armor,1,1));CHECK(!field.equip(db,0,1,1));
    const auto oldHp=field.actors[0].battler.hp;
    CHECK(field.equip(db,0,2,1) && field.actors[0].battler.parameters[0]==170 && field.actors[0].battler.hp==oldHp);
    field.actors[0].battler.hp=10;const auto mp=field.actors[1].battler.mp;
    CHECK(field.useSkill(db,1,2,0) && field.actors[0].battler.hp==30 && field.actors[1].battler.mp==mp-3);
    CHECK(!field.useSkill(db,1,1,0));CHECK(field.moveActor(0,1) && field.actors[1].weaponId==2);
    CHECK(field.equip(db,1,2,0) && field.count(DropKind::Armor,1)==1);
    std::cout<<"Battle tests passed\n";
}

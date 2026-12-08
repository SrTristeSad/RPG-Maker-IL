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
    std::cout<<"Battle tests passed\n";
}

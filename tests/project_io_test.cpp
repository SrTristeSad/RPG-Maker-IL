#include "project_io.hpp"
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <random>
#include <stdexcept>
#include <string>

#define CHECK(expr) do { if (!(expr)) { std::cerr << "Failed at line " << __LINE__ << '\n'; return 1; } } while(false)

template<typename F> bool rejects(F fn) {
    try { fn(); } catch (const std::exception&) { return true; }
    return false;
}
struct TestFolder {
    std::filesystem::path path;
    ~TestFolder() { std::error_code ec; if (!path.empty()) std::filesystem::remove_all(path,ec); }
};
int main() {
    il::ProjectDocument doc{il::Project{"RPG \"IL\" \\ test",2,2},il::MapGrid(2,2)};
    doc.map.setTile(1,1,3,std::numeric_limits<il::TileId>::max());
    doc.map.setTile(0,1,1,12);
    // Core validates IHDR size and preserves bytes; Qt validates complete PNG decoding.
    std::string header("\x89PNG\r\n\x1a\n",8);
    header.append("\0\0\0\x0d" "IHDR",8);
    header.append("\0\0\0\x60\0\0\0\x30",8);
    header.resize(33,'\0');
    doc.sheets[0]=header;
    CHECK(il::pngSheetSize(header).width==96 && il::pngSheetSize(header).height==48);
    CHECK(rejects([&]{ il::pngSheetSize("not png"); }));
    auto a2=header;
    a2.replace(16,8,std::string("\0\0\x03\0\0\0\x02\x40",8));
    doc.sheets[il::a2SheetSlot]=a2;
    CHECK(il::pngSheetSize(a2).width==768 && il::pngSheetSize(a2).height==576);
    il::validateSheets(doc.sheets);
    doc.sheets[il::a2SheetSlot]=header;
    CHECK(rejects([&]{il::validateSheets(doc.sheets);}));
    doc.sheets[il::a2SheetSlot]=a2;
    doc.sheets[il::a1SheetSlot]=a2;
    auto sizedHeader=[&](const std::string& size) {
        auto bytes=header; bytes.replace(16,8,size); return bytes;
    };
    doc.sheets[il::a3SheetSlot]=sizedHeader(std::string("\0\0\x03\0\0\0\x01\x80",8));
    doc.sheets[il::a4SheetSlot]=sizedHeader(std::string("\0\0\x03\0\0\0\x02\xd0",8));
    doc.sheets[il::a5SheetSlot]=sizedHeader(std::string("\0\0\x01\x80\0\0\x03\0",8));
    il::validateSheets(doc.sheets);
    auto wrong=doc.sheets;
    wrong[il::a4SheetSlot]=header;
    CHECK(rejects([&]{il::validateSheets(wrong);}));
    doc.map.setChannel(1,0,il::MapGrid::regionChannel,255);
    doc.map.setChannel(0,1,il::MapGrid::shadowChannel,7);
    doc.properties.set(1024,il::aboveCharacter|il::ladderFlag);
    doc.properties.set(1025,il::blockAll|il::damageFlag);
    doc.initialMapName="World";
    doc.maps.push_back({2,1,"Town",il::MapGrid(3,4)});
    doc.maps[0].grid.setTile(2,3,3,71);
    doc.maps[0].grid.setChannel(2,3,il::MapGrid::regionChannel,43);
    doc.nextMapId=3;
    doc.playerStart=il::PlayerStart{2,{2,3}};
    doc.characterPng=sizedHeader(std::string("\0\0\0\x60\0\0\0\x80",8));
    doc.events.push_back({1,2,{1,1},"NPC",il::EventTrigger::Action,true,"Hello",il::PlayerStart{1,{0,0}}});
    il::EventPage page=il::legacyPage(doc.events[0]);
    page.selfSwitch=2;
    page.movement=il::NpcMovement::Approach;page.route="RDLU";page.routeInterval=400;page.repeatRoute=false;page.skipBlocked=true;
    page.switchId=3;page.variableId=2;page.variableMin=-10;
    page.commands.push_back({il::CommandKind::AddVariable,"",{},2,-5});
    page.commands.push_back({il::CommandKind::Wait,"",{},1,100});
    page.commands.push_back({il::CommandKind::Choice,"Yes\nNo",{},1});
    doc.events[0].pages.push_back(page);
    doc.commonEvents.push_back({1,"Shared",{{il::CommandKind::AddVariable,"",{},3,2}}});
    doc.events[0].pages[0].commands.push_back({il::CommandKind::CallCommon,"",{},1});
    il::EventCommand variable;variable.kind=il::CommandKind::ControlVariables;variable.index=4;
    variable.variable={3,il::OperandSource::Random,-20,30,7};
    doc.events[0].pages[0].commands.push_back(variable);
    il::EventCommand comparison;comparison.kind=il::CommandKind::IfCompare;comparison.index=4;
    comparison.variable={5,il::OperandSource::Variable,7,0,0};
    doc.events[0].pages[0].commands.push_back(comparison);
    doc.events[0].pages[0].commands.push_back({il::CommandKind::End});
    doc.events[0].pages[0].commands.push_back({il::CommandKind::Loop});
    doc.events[0].pages[0].commands.push_back({il::CommandKind::BreakLoop});
    doc.events[0].pages[0].commands.push_back({il::CommandKind::RepeatAbove});
    doc.events[0].pages[0].commands.push_back({il::CommandKind::JumpLabel,"finish"});
    doc.events[0].pages[0].commands.push_back({il::CommandKind::Label,"finish"});
    doc.events[0].pages[0].commands.push_back({il::CommandKind::ExitEvent});
    doc.commonEvents[0].commands.push_back({il::CommandKind::Script,"game.set_switch(1,true)"});
    doc.database.classes.push_back({1,"Warrior"});
    doc.database.actors.push_back({1,"Hero","Knight","Profile",1,2,99});
    doc.database.items.push_back({1,"Potion","Recover HP",2,50,true,il::ItemScope::OneAlly,100,0});
    doc.database.skills.push_back({1,"Fire","",1,4,0,20,il::SkillScope::OneEnemy,il::SkillEffect::MagicDamage});
    il::WeaponRecord sword;sword.id=1;sword.name="Sword";sword.bonus[2]=12;doc.database.weapons.push_back(sword);
    il::ArmorRecord armor;armor.id=1;armor.name="Plate";armor.bonus[6]=-3;doc.database.armors.push_back(armor);
    doc.database.actors[0].weaponId=1;doc.database.actors[0].armorIds[2]=1;
    il::EnemyRecord slime;slime.id=1;slime.name="Slime";slime.exp=8;slime.gold=3;slime.skills={1};slime.drops={{il::DropKind::Item,1,4}};
    doc.database.enemies.push_back(slime);doc.database.troops.push_back({1,"Slimes",{{1,100,200,true}}});
    il::StateRecord state;state.id=1;state.name="Weak";state.rates[2]=50;doc.database.states.push_back(state);
    doc.startingParty=std::vector<il::RecordId>{1};
    doc.database.classes[0].learnings=std::vector<il::SkillLearning>{{3,1}};
    doc.encounters.push_back({1,15,{{1,2,10}}});
    doc.database.elements.push_back({1,"Fire"});doc.database.weaponTypes.push_back({1,"Sword"});doc.database.armorTypes.push_back({1,"Heavy"});
    doc.database.skills[0].elementId=1;doc.database.weapons[0].typeId=1;doc.database.armors[0].typeId=1;
    doc.database.system.startingGold=75;doc.database.system.encountersEnabled=false;doc.database.system.showEnemyHP=false;
    doc.database.system.terms[static_cast<std::size_t>(il::Term::Gold)]="Coins";
    doc.database.animations.push_back({1,"Spark",header,2,1,2,10});doc.database.skills[0].animationId=1;
    il::EventCommand shop;shop.kind=il::CommandKind::Shop;shop.goods={{il::DropKind::Item,1,15},{il::DropKind::Weapon,1,-1}};shop.value=1;
    il::EventCommand hp;hp.kind=il::CommandKind::ChangeHP;hp.index=0;hp.value=-20;hp.extra=1;
    doc.commonEvents[0].commands.push_back(hp);
    doc.commonEvents[0].commands.push_back(shop);
    doc.database.classes[0].combat.hit=90;doc.database.enemies[0].combat.elements={{1,50}};
    doc.database.skills[0].damage.variance=20;doc.database.skills[0].damage.stateId=1;
    doc.database.system.agilityOrder=true;doc.database.enemies[0].actions={{1,7,il::EnemyCondition::HpAtMost,50}};
    doc.database.skills[0].damage.repeats=3;doc.database.skills[0].damage.removeStateId=1;doc.database.states[0].hpRegen=-10;doc.database.states[0].mpRegen=5;
    auto sv=header;sv.replace(16,8,std::string("\0\0\0\x5a\0\0\0\x3c",8));
    doc.database.actors[0].characterPng=doc.characterPng;doc.database.system.showFollowers=false;
    doc.database.actors[0].battleSpritePng=sv;doc.database.enemies[0].battleSpritePng=header;doc.database.system.sideView=true;doc.database.system.battlebackPng=header;
    auto encoded = il::encodeProject(doc);
    auto decoded = il::decodeProject(encoded);
    CHECK(decoded.project.title==doc.project.title);
    const auto& loopCommands=decoded.events[0].pages[0].commands;
    const auto& math=loopCommands[6];const auto& compare=loopCommands[7];
    CHECK(math.kind==il::CommandKind::ControlVariables&&math.index==4&&math.variable.operation==3&&math.variable.source==il::OperandSource::Random&&math.variable.operand==-20&&math.variable.upper==30&&math.variable.last==7);
    CHECK(compare.kind==il::CommandKind::IfCompare&&compare.variable.operation==5&&compare.variable.source==il::OperandSource::Variable&&compare.variable.operand==7);
    CHECK(loopCommands[loopCommands.size()-6].kind==il::CommandKind::Loop);
    CHECK(loopCommands[loopCommands.size()-5].kind==il::CommandKind::BreakLoop);
    CHECK(loopCommands[loopCommands.size()-4].kind==il::CommandKind::RepeatAbove);
    CHECK(loopCommands[loopCommands.size()-3].kind==il::CommandKind::JumpLabel&&loopCommands[loopCommands.size()-3].text=="finish");
    CHECK(loopCommands[loopCommands.size()-2].kind==il::CommandKind::Label&&loopCommands[loopCommands.size()-2].text=="finish");
    CHECK(loopCommands.back().kind==il::CommandKind::ExitEvent);
    CHECK(decoded.sheets==doc.sheets);
    CHECK(decoded.database.actors[0].battleSpritePng==sv&&decoded.database.enemies[0].battleSpritePng==header&&decoded.database.system.sideView&&decoded.database.system.battlebackPng==header);
    const auto motion=il::sideViewFrame(sv,17,2);CHECK(motion.x==80&&motion.y==50&&motion.width==10&&motion.height==10);
    CHECK(decoded.database.skills[0].damage.repeats==3&&decoded.database.skills[0].damage.removeStateId==1&&decoded.database.states[0].hpRegen==-10&&decoded.database.states[0].mpRegen==5);
    CHECK(decoded.database.system.agilityOrder&&decoded.database.enemies[0].actions[0].rating==7&&decoded.database.enemies[0].actions[0].threshold==50);
    CHECK(decoded.database.classes[0].combat.hit==90 && decoded.database.enemies[0].combat.elements[0].percent==50);
    CHECK(decoded.database.skills[0].damage.variance==20 && decoded.database.skills[0].damage.stateId==1);
    CHECK(decoded.commonEvents[0].commands[2].kind==il::CommandKind::ChangeHP && decoded.commonEvents[0].commands[2].index==0 && decoded.commonEvents[0].commands[2].extra==1);
    CHECK(decoded.commonEvents[0].commands.back().kind==il::CommandKind::Shop && decoded.commonEvents[0].commands.back().goods.size()==2 && decoded.commonEvents[0].commands.back().goods[1].price==-1);
    CHECK(decoded.database.animations.size()==1 && decoded.database.animations[0].png==header && decoded.database.skills[0].animationId==1);
    CHECK(decoded.database.system.startingGold==75 && !decoded.database.system.encountersEnabled && !decoded.database.system.showEnemyHP);
    CHECK(il::term(decoded.database,il::Term::Gold)=="Coins" && decoded.database.elements[0].name=="Fire");
    CHECK(decoded.database.skills[0].elementId==1 && decoded.database.weapons[0].typeId==1 && decoded.database.armors[0].typeId==1);
    CHECK(decoded.database.classes[0].learnings && decoded.database.classes[0].learnings->front().level==3);
    CHECK(decoded.encounters.size()==1 && decoded.encounters[0].steps==15 && decoded.encounters[0].entries[0].region==2);
    CHECK(decoded.startingParty && decoded.startingParty->size()==1 && decoded.startingParty->front()==1);
    CHECK(decoded.database.enemies.size()==1 && decoded.database.enemies[0].drops[0].denominator==4 && decoded.database.enemies[0].skills[0]==1);
    CHECK(decoded.database.troops.size()==1 && decoded.database.troops[0].members[0].hidden && decoded.database.troops[0].members[0].x==100);
    CHECK(decoded.database.states.size()==1 && decoded.database.states[0].rates[2]==50);
    CHECK(decoded.database.skills.size()==1 && decoded.database.skills[0].mpCost==4);
    CHECK(decoded.database.weapons.size()==1 && decoded.database.weapons[0].bonus[2]==12);
    CHECK(decoded.database.armors.size()==1 && decoded.database.armors[0].bonus[6]==-3);
    CHECK(decoded.database.actors[0].weaponId==1 && decoded.database.actors[0].armorIds[2]==1);
    CHECK(decoded.database.actors.size()==1 && decoded.database.actors[0].classId==1 && decoded.database.actors[0].initialLevel==2);
    CHECK(decoded.database.classes.size()==1 && decoded.database.classes[0].growth[0]==20);
    CHECK(decoded.database.items.size()==1 && decoded.database.items[0].recoverHP==100 && decoded.database.items[0].price==50);
    CHECK(decoded.commonEvents[0].commands[1].kind==il::CommandKind::Script && decoded.commonEvents[0].commands[1].text=="game.set_switch(1,true)");
    CHECK(decoded.commonEvents.size()==1 && decoded.commonEvents[0].name=="Shared" && decoded.commonEvents[0].commands[0].value==2);
    CHECK(decoded.events[0].pages[0].movement==il::NpcMovement::Approach && decoded.events[0].pages[0].route=="RDLU" && decoded.events[0].pages[0].routeInterval==400 && !decoded.events[0].pages[0].repeatRoute && decoded.events[0].pages[0].skipBlocked);
    CHECK(decoded.events[0].pages.size()==1 && decoded.events[0].pages[0].switchId==3 && decoded.events[0].pages[0].variableMin==-10 && decoded.events[0].pages[0].selfSwitch==2 && decoded.events[0].pages[0].commands[5].kind==il::CommandKind::CallCommon && decoded.events[0].pages[0].commands[2].value==-5);
    CHECK(decoded.events.size()==1 && decoded.events[0].message=="Hello" && decoded.events[0].transfer && decoded.events[0].transfer->map==1);
    CHECK(decoded.playerStart && decoded.playerStart->map==2 && decoded.playerStart->cell.x==2 && decoded.playerStart->cell.y==3);
    CHECK(decoded.characterPng==doc.characterPng);
    CHECK(decoded.database.actors[0].characterPng==doc.characterPng && !decoded.database.system.showFollowers);
    CHECK(decoded.initialMapName=="World" && decoded.nextMapId==3 && decoded.maps.size()==1);
    CHECK(decoded.maps[0].id==2 && decoded.maps[0].parent==1 && decoded.maps[0].grid.tile(2,3,3)==71 && decoded.maps[0].grid.region(2,3)==43);
    CHECK(decoded.properties.entries()==doc.properties.entries());
    CHECK(decoded.map.region(1,0)==255 && decoded.map.shadowOverride(0,1)==7);
    CHECK(decoded.map.shadowOverride(1,1)==il::MapGrid::autoShadow);
    CHECK(decoded.project.width==2 && decoded.project.height==2);
    CHECK(decoded.map.tile(1,1,3)==std::numeric_limits<il::TileId>::max());
    CHECK(decoded.map.tile(0,1,1)==12 && decoded.map.tile(0,1,0)==0);
    const auto invalid = [&](const std::string& from,const std::string& to) {
        auto changed=encoded;
        const auto pos=changed.find(from);
        if (pos==std::string::npos) return false;
        changed.replace(pos,from.size(),to);
        return rejects([&]{ il::decodeProject(changed); });
    };
    CHECK(invalid("\"version\":1","\"version\":2"));
    CHECK(invalid("\"playerStart\":[2,2,3]","\"playerStart\":[2,3,3]"));
    CHECK(invalid("\"playerStart\":[2,2,3]","\"playerStart\":[999,2,3]"));
    CHECK(invalid("\"nextMapId\":3","\"nextMapId\":2"));
    CHECK(invalid("\"parent\":1","\"parent\":2"));
    CHECK(invalid("\"tileProperties\":[[1024,48],[1025,271]]","\"tileProperties\":[[1024,65535]]"));
    CHECK(invalid("\"tileProperties\":[[1024,48],[1025,271]]","\"tileProperties\":[[1024,48],[1024,1]]"));
    CHECK(invalid("\"regions\":[0,255,0,0]","\"regions\":[0,256,0,0]"));
    CHECK(invalid("\"shadows\":[16,16,7,16]","\"shadows\":[16,16,17,16]"));
    CHECK(invalid("89504e47","zz504e47"));
    CHECK(invalid("\"width\":2","\"width\":257"));
    CHECK(invalid("\"width\":2","\"width\":0"));
    CHECK(invalid("4294967295","4294967296"));
    CHECK(invalid("4294967295","-1"));
    CHECK(invalid("4294967295","1.5"));
    CHECK(invalid("4294967295","0,0"));
    CHECK(rejects([&]{ il::decodeProject(encoded.substr(0,encoded.size()/2)); }));
    CHECK(rejects([&]{ il::decodeProject(std::string(24*1024*1024+1,' ')); }));
    CHECK(rejects([&]{ il::decodeProject(std::string(100,'[')+std::string(100,']')); }));
    std::random_device random;
    const auto candidate=std::filesystem::temp_directory_path()/("il-test-"+std::to_string(random()));
    CHECK(std::filesystem::create_directory(candidate));
    TestFolder folder{candidate};
    const auto file=folder.path/"game.ilproject";
    il::saveProject(file,doc);
    CHECK(il::loadProject(file).map.tile(0,1,1)==12);
    doc.project.title="Updated";
    il::saveProject(file,doc);
    CHECK(il::loadProject(file).project.title=="Updated");
    doc.project.width=3;
    CHECK(rejects([&]{ il::saveProject(file,doc); }));
    CHECK(il::loadProject(file).project.title=="Updated");
    CHECK(rejects([&]{ il::loadProject(folder.path/"missing.ilproject"); }));
    doc.project.width=2;
    CHECK(rejects([&]{ il::saveProject(folder.path/"missing"/"game.ilproject",doc); }));
    std::cout << "Project IO tests passed\n";
}

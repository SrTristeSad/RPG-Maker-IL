#include <QFontComboBox>
#include "player.hpp"
#include "database_dialog.hpp"
#include "character_generator.hpp"
#include "event_dialog.hpp"
#include <QFileDialog>
#include <QFile>
#include <QImage>
#include <QPixmap>
#include <QTimer>
#include <QTableWidget>
#include <QHeaderView>
#include <QDialog>
#include <QDialogButtonBox>
#include <QTabWidget>
#include <QListWidget>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QFormLayout>
#include <QGridLayout>
#include <QLabel>
#include <QPushButton>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QComboBox>
#include <QSpinBox>
#include <QCheckBox>
#include <QMessageBox>
#include <algorithm>
#include <array>
#include <stdexcept>
#include <utility>
#include <type_traits>
namespace {
QString str(const std::string& s){return QString::fromUtf8(s.data(),static_cast<qsizetype>(s.size()));}
std::string utf8(const QString& s){return s.toUtf8().toStdString();}
QSpinBox* number(int minimum,int maximum,int value){
    auto* box=new QSpinBox;box->setRange(minimum,maximum);box->setValue(value);return box;
}
bool acceptDialog(QDialog& dialog,QVBoxLayout* layout){
    auto* buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel);layout->addWidget(buttons);
    QObject::connect(buttons,&QDialogButtonBox::accepted,&dialog,&QDialog::accept);
    QObject::connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
    return dialog.exec()==QDialog::Accepted;
}
bool editBattleGraphic(QWidget* parent,std::string& png,bool sheet,bool character=false){
    QDialog dialog(parent);dialog.setWindowTitle(character?"Map Character":sheet?"Side-view Battler":"Battle Graphic");dialog.resize(480,360);
    auto staged=png;auto* layout=new QVBoxLayout(&dialog);
    auto* preview=new QLabel;preview->setAlignment(Qt::AlignCenter);preview->setMinimumHeight(180);layout->addWidget(preview,1);
    auto* note=new QLabel(character?"PNG: 3 columns x 4 rows, max 768 x 768":sheet?"PNG: 9 columns x 6 rows, max 768 x 768":"PNG: max 768 x 768");layout->addWidget(note);
    auto refresh=[&]{
        QImage image;if(!staged.empty())image.loadFromData(reinterpret_cast<const uchar*>(staged.data()),static_cast<int>(staged.size()),"PNG");
        if(image.isNull()){preview->setText("No graphic");return;}
        preview->setPixmap(QPixmap::fromImage(image.scaled(420,220,Qt::KeepAspectRatio,Qt::FastTransformation)));
    };
    auto* row=new QHBoxLayout;layout->addLayout(row);auto* import=new QPushButton("Import PNG...");auto* clear=new QPushButton("Clear");row->addWidget(import);row->addWidget(clear);
    QObject::connect(import,&QPushButton::clicked,&dialog,[&]{
        const auto path=QFileDialog::getOpenFileName(&dialog,"Import Graphic",QString(),"PNG (*.png)");if(path.isEmpty())return;
        QFile file(path);if(!file.open(QIODevice::ReadOnly)||file.size()>static_cast<qint64>(il::maxTilesetBytes)){QMessageBox::warning(&dialog,"Graphic","Invalid file size");return;}
        const auto bytes=file.readAll();std::string next(bytes.constData(),static_cast<std::size_t>(bytes.size()));
        try{if(character)il::characterSheetSize(next);else if(sheet)il::sideViewFrame(next,0,0);else il::pngImageSize(next);}
        catch(const std::exception& error){QMessageBox::warning(&dialog,"Graphic",QString::fromUtf8(error.what()));return;}
        QImage decoded;if(!decoded.loadFromData(bytes,"PNG")){QMessageBox::warning(&dialog,"Graphic","Cannot decode PNG");return;}
        staged=std::move(next);refresh();
    });
    QObject::connect(clear,&QPushButton::clicked,&dialog,[&]{staged.clear();refresh();});
    refresh();if(!acceptDialog(dialog,layout))return false;png=std::move(staged);return true;
}
bool editActor(QWidget* parent,il::ActorRecord& a,const il::Database& db){
    if(db.classes.empty()){QMessageBox::warning(parent,"Actors","Create a class first.");return false;}
    QDialog dialog(parent);dialog.setWindowTitle("Actor");dialog.resize(470,360);
    auto* layout=new QVBoxLayout(&dialog);auto* form=new QFormLayout;layout->addLayout(form);
    auto* name=new QLineEdit(str(a.name));name->setMaxLength(128);
    auto* nick=new QLineEdit(str(a.nickname));nick->setMaxLength(128);
    auto* profile=new QPlainTextEdit(str(a.profile));
    auto* klass=new QComboBox;
    for(const auto& c:db.classes)klass->addItem(QStringLiteral("%1: %2").arg(c.id,3,10,QChar('0')).arg(str(c.name)),static_cast<quint32>(c.id));
    if(a.classId)klass->setCurrentIndex(klass->findData(static_cast<quint32>(a.classId)));
    auto* level=number(1,il::maxActorLevel,a.initialLevel);auto* max=number(1,il::maxActorLevel,a.maxLevel);
    form->addRow("Name",name);form->addRow("Nickname",nick);form->addRow("Class",klass);
    form->addRow("Initial Level",level);form->addRow("Max Level",max);form->addRow("Profile",profile);
    auto* weapon=new QComboBox;weapon->addItem("(None)",0u);
    for(const auto& w:db.weapons)weapon->addItem(str(w.name),static_cast<quint32>(w.id));
    weapon->setCurrentIndex(weapon->findData(static_cast<quint32>(a.weaponId)));form->addRow("Weapon",weapon);
    std::array<QComboBox*,4> armor{};
    const char* labels[]={"Shield","Head","Body","Accessory"};
    for(int i=0;i<4;++i){
        armor[i]=new QComboBox;armor[i]->addItem("(None)",0u);
        for(const auto& item:db.armors)if(static_cast<int>(item.slot)==i)armor[i]->addItem(str(item.name),static_cast<quint32>(item.id));
        armor[i]->setCurrentIndex(armor[i]->findData(static_cast<quint32>(a.armorIds[i])));form->addRow(labels[i],armor[i]);
    }
    auto battleSprite=a.battleSpritePng;auto* graphic=new QPushButton("Side-view Battler...");
    form->addRow(graphic);QObject::connect(graphic,&QPushButton::clicked,&dialog,[&]{editBattleGraphic(&dialog,battleSprite,true);});
    auto mapSprite=a.characterPng;auto* mapGraphic=new QPushButton("Map Character...");
    form->addRow(mapGraphic);QObject::connect(mapGraphic,&QPushButton::clicked,&dialog,[&]{editBattleGraphic(&dialog,mapSprite,false,true);});
    auto* generate=new QPushButton("Generate Character...");form->addRow(generate);
    QObject::connect(generate,&QPushButton::clicked,&dialog,[&]{il::character::edit(&dialog,mapSprite,&battleSprite);});
    if(!acceptDialog(dialog,layout))return false;
    a.characterPng=std::move(mapSprite);
    a.battleSpritePng=std::move(battleSprite);
    a.weaponId=weapon->currentData().toUInt();
    for(int i=0;i<4;++i)a.armorIds[i]=armor[i]->currentData().toUInt();
    a.name=utf8(name->text().trimmed());a.nickname=utf8(nick->text());a.profile=utf8(profile->toPlainText());
    a.classId=klass->currentData().toUInt();a.initialLevel=level->value();a.maxLevel=max->value();return true;
}
bool editCombatTraits(QWidget* parent,il::CombatTraits& traits,const il::Database& db){
    QDialog dialog(parent);dialog.setWindowTitle("Combat Traits");dialog.resize(520,440);
    auto* layout=new QVBoxLayout(&dialog);auto* form=new QFormLayout;layout->addLayout(form);
    auto* hit=number(0,100,traits.hit);auto* evade=number(0,100,traits.evasion);auto* crit=number(0,100,traits.critical);
    form->addRow("Hit (%)",hit);form->addRow("Evasion (%)",evade);form->addRow("Critical (%)",crit);
    layout->addWidget(new QLabel("Elemental damage received (0 immune, 100 normal, 200 double)"));
    auto* table=new QTableWidget(static_cast<int>(db.elements.size()),2);table->setHorizontalHeaderLabels({"Element","Rate (%)"});table->horizontalHeader()->setStretchLastSection(true);
    std::vector<QSpinBox*> rates;
    for(std::size_t i=0;i<db.elements.size();++i){
        const auto& element=db.elements[i];int rate=100;for(const auto& v:traits.elements)if(v.elementId==element.id)rate=v.percent;
        auto* label=new QTableWidgetItem(str(element.name));label->setFlags(label->flags()&~Qt::ItemIsEditable);table->setItem(static_cast<int>(i),0,label);
        auto* value=number(0,1000,rate);table->setCellWidget(static_cast<int>(i),1,value);rates.push_back(value);
    }
    layout->addWidget(table,1);
    if(!acceptDialog(dialog,layout))return false;
    traits.hit=hit->value();traits.evasion=evade->value();traits.critical=crit->value();traits.elements.clear();
    for(std::size_t i=0;i<rates.size();++i)if(rates[i]->value()!=100)traits.elements.push_back({db.elements[i].id,rates[i]->value()});
    return true;
}
bool editDamageSettings(QWidget* parent,il::DamageSettings& damage,const il::Database& db){
    QDialog dialog(parent);dialog.setWindowTitle("Damage and Effects");
    auto* layout=new QVBoxLayout(&dialog);auto* form=new QFormLayout;layout->addLayout(form);
    auto* atk=number(0,1000,damage.attackPercent);auto* def=number(0,1000,damage.defensePercent);
    auto* variance=number(0,100,damage.variance);auto* success=number(0,100,damage.success);auto* critical=new QCheckBox;critical->setChecked(damage.critical);
    auto* state=new QComboBox;state->addItem("(None)",0u);for(const auto& s:db.states)state->addItem(str(s.name),static_cast<quint32>(s.id));
    state->setCurrentIndex(state->findData(static_cast<quint32>(damage.stateId)));auto* chance=number(0,100,damage.stateChance);
    form->addRow("Attack multiplier (%)",atk);form->addRow("Defense multiplier (%)",def);form->addRow("Variance (+/- %)",variance);
    form->addRow("Success (%)",success);form->addRow("Allow critical",critical);form->addRow("Apply state",state);form->addRow("State chance (%)",chance);
    auto* repeats=number(1,9,damage.repeats);form->addRow("Repeats",repeats);
    auto* removeState=new QComboBox;removeState->addItem("(None)",0u);
    for(const auto& s:db.states)removeState->addItem(str(s.name),static_cast<quint32>(s.id));
    removeState->setCurrentIndex(removeState->findData(static_cast<quint32>(damage.removeStateId)));form->addRow("Remove state on hit",removeState);
    layout->addWidget(new QLabel("Damage = attack * multiplier + power - defense * multiplier. Recovery uses power."));
    if(!acceptDialog(dialog,layout))return false;
    damage={atk->value(),def->value(),variance->value(),success->value(),critical->isChecked(),state->currentData().toUInt(),chance->value(),repeats->value(),removeState->currentData().toUInt()};return true;
}
bool editClass(QWidget* parent,il::ClassRecord& c,const il::Database& db){
    QDialog dialog(parent);dialog.setWindowTitle("Class");dialog.resize(620,620);
    auto* layout=new QVBoxLayout(&dialog);auto* form=new QFormLayout;layout->addLayout(form);
    auto* name=new QLineEdit(str(c.name));name->setMaxLength(128);form->addRow("Name",name);
    auto* grid=new QGridLayout;layout->addLayout(grid);
    grid->addWidget(new QLabel("Parameter"),0,0);grid->addWidget(new QLabel("Level 1"),0,1);
    grid->addWidget(new QLabel("Growth / level"),0,2);grid->addWidget(new QLabel("Preview"),0,3);
    const std::array<const char*,8> labels{"Max HP","Max MP","Attack","Defense","M. Attack","M. Defense","Agility","Luck"};
    std::array<QSpinBox*,8> base{},growth{};std::array<QLabel*,8> preview{};
    auto* level=number(1,99,1);
    auto refresh=[&]{auto staged=c;for(std::size_t i=0;i<8;++i){staged.base[i]=base[i]->value();staged.growth[i]=growth[i]->value();}
        const auto result=il::classParameters(staged,level->value());
        for(std::size_t i=0;i<8;++i)preview[i]->setText(QString::number(result[i]));};
    for(int i=0;i<8;++i){
        base[i]=number(i==0?1:0,il::maxParameter,c.base[i]);growth[i]=number(0,il::maxParameter,c.growth[i]);preview[i]=new QLabel;
        grid->addWidget(new QLabel(labels[i]),i+1,0);grid->addWidget(base[i],i+1,1);grid->addWidget(growth[i],i+1,2);grid->addWidget(preview[i],i+1,3);
    }
    grid->addWidget(new QLabel("Preview level"),9,0);grid->addWidget(level,9,1);
    for(int i=0;i<8;++i){
        QObject::connect(base[i],&QSpinBox::valueChanged,&dialog,[&](int){refresh();});
        QObject::connect(growth[i],&QSpinBox::valueChanged,&dialog,[&](int){refresh();});
    }
    QObject::connect(level,&QSpinBox::valueChanged,&dialog,[&](int){refresh();});refresh();
    auto combat=c.combat;auto* combatButton=new QPushButton("Combat Traits...");layout->addWidget(combatButton);
    QObject::connect(combatButton,&QPushButton::clicked,&dialog,[&]{editCombatTraits(&dialog,combat,db);});
    auto* legacy=new QCheckBox("All skills (legacy compatibility)");legacy->setChecked(!c.learnings);layout->addWidget(legacy);
    auto* list=new QListWidget;layout->addWidget(list);
    auto staged=c.learnings.value_or(std::vector<il::SkillLearning>{});
    auto rebuild=[&]{list->clear();for(const auto& l:staged){
        const auto* skill=il::findSkill(db,l.skillId);
        list->addItem(QStringLiteral("Level %1: %2").arg(l.level).arg(skill?str(skill->name):QString::number(l.skillId)));
    }};
    auto* row=new QHBoxLayout;layout->addLayout(row);auto* skill=new QComboBox;
    for(const auto& s:db.skills)skill->addItem(str(s.name),static_cast<quint32>(s.id));
    auto* learnLevel=number(1,99,1);auto* add=new QPushButton("Add");auto* remove=new QPushButton("Remove");
    row->addWidget(skill);row->addWidget(learnLevel);row->addWidget(add);row->addWidget(remove);
    QObject::connect(add,&QPushButton::clicked,&dialog,[&]{
        const auto id=skill->currentData().toUInt();if(!id)return;
        auto it=std::find_if(staged.begin(),staged.end(),[&](const auto& l){return l.skillId==id;});
        if(it!=staged.end())it->level=learnLevel->value();else staged.push_back({learnLevel->value(),id});rebuild();
    });
    QObject::connect(remove,&QPushButton::clicked,&dialog,[&]{const int i=list->currentRow();if(i>=0){staged.erase(staged.begin()+i);rebuild();}});
    rebuild();
    if(!acceptDialog(dialog,layout))return false;
    c.combat=std::move(combat);
    if(legacy->isChecked())c.learnings.reset();else c.learnings=std::move(staged);
    c.name=utf8(name->text().trimmed());for(int i=0;i<8;++i){c.base[i]=base[i]->value();c.growth[i]=growth[i]->value();}return true;
}
bool editItem(QWidget* parent,il::ItemRecord& item){
    QDialog dialog(parent);dialog.setWindowTitle("Item");dialog.resize(490,400);
    auto* layout=new QVBoxLayout(&dialog);auto* form=new QFormLayout;layout->addLayout(form);
    auto* name=new QLineEdit(str(item.name));name->setMaxLength(128);
    auto* description=new QPlainTextEdit(str(item.description));
    auto* icon=number(0,65535,item.icon);auto* price=number(0,il::maxItemPrice,item.price);
    auto* consumable=new QCheckBox;consumable->setChecked(item.consumable);
    auto* scope=new QComboBox;scope->addItems({"None","One Ally","All Allies"});scope->setCurrentIndex(static_cast<int>(item.scope));
    auto* hp=number(0,il::maxParameter,item.recoverHP);auto* mp=number(0,il::maxParameter,item.recoverMP);
    form->addRow("Name",name);form->addRow("Description",description);form->addRow("Icon ID",icon);form->addRow("Price",price);
    form->addRow("Consumable",consumable);form->addRow("Scope",scope);form->addRow("Recover HP",hp);form->addRow("Recover MP",mp);
    if(!acceptDialog(dialog,layout))return false;
    item.name=utf8(name->text().trimmed());item.description=utf8(description->toPlainText());
    item.icon=icon->value();item.price=price->value();item.consumable=consumable->isChecked();item.scope=static_cast<il::ItemScope>(scope->currentIndex());
    item.recoverHP=hp->value();item.recoverMP=mp->value();return true;
}
bool editSkill(QWidget* parent,il::SkillRecord& s,const il::Database& db){
    QDialog dialog(parent);dialog.setWindowTitle("Skill");dialog.resize(510,420);
    auto* layout=new QVBoxLayout(&dialog);auto* form=new QFormLayout;layout->addLayout(form);
    auto* name=new QLineEdit(str(s.name));name->setMaxLength(128);auto* description=new QPlainTextEdit(str(s.description));
    auto* icon=number(0,65535,s.icon);auto* mp=number(0,il::maxParameter,s.mpCost);auto* tp=number(0,100,s.tpCost);
    auto* power=number(0,il::maxParameter,s.power);
    auto* scope=new QComboBox;scope->addItems({"One Enemy","All Enemies","One Ally","All Allies","User"});scope->setCurrentIndex(static_cast<int>(s.scope));
    auto* effect=new QComboBox;effect->addItems({"Physical Damage","Magic Damage","Recover HP","Recover MP","Drain HP","Drain MP","Revive"});effect->setCurrentIndex(static_cast<int>(s.effect));
    form->addRow("Name",name);form->addRow("Description",description);form->addRow("Icon",icon);form->addRow("MP Cost",mp);form->addRow("TP Cost",tp);
    auto* element=new QComboBox;element->addItem("(None)",0u);
    for(const auto& type:db.elements)element->addItem(str(type.name),static_cast<quint32>(type.id));
    element->setCurrentIndex(element->findData(static_cast<quint32>(s.elementId)));
    auto* animation=new QComboBox;animation->addItem("(None)",0u);
    for(const auto& a:db.animations)animation->addItem(str(a.name),static_cast<quint32>(a.id));
    animation->setCurrentIndex(animation->findData(static_cast<quint32>(s.animationId)));
    form->addRow("Scope",scope);form->addRow("Effect",effect);form->addRow("Power",power);form->addRow("Element",element);form->addRow("Animation",animation);
    auto damage=s.damage;auto* damageButton=new QPushButton("Damage and Effects...");form->addRow(damageButton);
    QObject::connect(damageButton,&QPushButton::clicked,&dialog,[&]{editDamageSettings(&dialog,damage,db);});
    if(!acceptDialog(dialog,layout))return false;
    s.damage=damage;
    s.name=utf8(name->text().trimmed());s.description=utf8(description->toPlainText());s.icon=icon->value();
    s.mpCost=mp->value();s.tpCost=tp->value();s.power=power->value();s.scope=static_cast<il::SkillScope>(scope->currentIndex());
    s.effect=static_cast<il::SkillEffect>(effect->currentIndex());s.elementId=element->currentData().toUInt();s.animationId=animation->currentData().toUInt();return true;
}
template<class Equipment>
bool editEquipment(QWidget* parent,Equipment& item,const il::Database& db){
    constexpr bool armor=std::is_same_v<Equipment,il::ArmorRecord>;
    QDialog dialog(parent);dialog.setWindowTitle(armor?"Armor":"Weapon");dialog.resize(500,480);
    auto* layout=new QVBoxLayout(&dialog);auto* form=new QFormLayout;layout->addLayout(form);
    auto* name=new QLineEdit(str(item.name));name->setMaxLength(128);auto* description=new QPlainTextEdit(str(item.description));
    auto* icon=number(0,65535,item.icon);auto* price=number(0,il::maxItemPrice,item.price);
    form->addRow("Name",name);form->addRow("Description",description);form->addRow("Icon",icon);form->addRow("Price",price);
    auto* type=new QComboBox;type->addItem("(None)",0u);
    for(const auto& entry:armor?db.armorTypes:db.weaponTypes)type->addItem(str(entry.name),static_cast<quint32>(entry.id));
    type->setCurrentIndex(type->findData(static_cast<quint32>(item.typeId)));form->addRow("Type",type);
    QComboBox* slot=nullptr;
    if constexpr(armor){slot=new QComboBox;slot->addItems({"Shield","Head","Body","Accessory"});slot->setCurrentIndex(static_cast<int>(item.slot));form->addRow("Slot",slot);}
    const char* labels[]={"Max HP","Max MP","Attack","Defense","M. Attack","M. Defense","Agility","Luck"};
    std::array<QSpinBox*,8> values{};
    for(int i=0;i<8;++i){values[i]=number(-il::maxParameter,il::maxParameter,item.bonus[i]);form->addRow(labels[i],values[i]);}
    if(!acceptDialog(dialog,layout))return false;
    item.name=utf8(name->text().trimmed());item.description=utf8(description->toPlainText());item.icon=icon->value();item.price=price->value();
    for(int i=0;i<8;++i)item.bonus[i]=values[i]->value();
    if constexpr(armor)item.slot=static_cast<il::ArmorSlot>(slot->currentIndex());
    item.typeId=type->currentData().toUInt();
    return true;
}
const char* parameterLabels[]={"Max HP","Max MP","Attack","Defense","M. Attack","M. Defense","Agility","Luck"};
std::array<QSpinBox*,8> parameterFields(QFormLayout* form,const il::Parameters& values,int maximum,bool positiveHP){
    std::array<QSpinBox*,8> fields{};
    for(int i=0;i<8;++i){fields[i]=number(i==0 && positiveHP?1:0,maximum,values[i]);form->addRow(parameterLabels[i],fields[i]);}
    return fields;
}
bool editEnemyActions(QWidget* parent,std::vector<il::EnemyAction>& actions,const il::Database& db){
    auto staged=actions;QDialog dialog(parent);dialog.setWindowTitle("Enemy Actions");dialog.resize(580,420);
    auto* layout=new QVBoxLayout(&dialog);layout->addWidget(new QLabel("Weighted actions override the legacy skill list. Empty = legacy."));
    auto* list=new QListWidget;layout->addWidget(list,1);
    const char* conditions[]={"Always","HP <= %","MP >= %","Turn >="};
    auto rebuild=[&](int row){
        list->clear();for(const auto& a:staged){
            const auto* skill=il::findSkill(db,a.skillId);
            list->addItem(QStringLiteral("%1 | rating %2 | %3 %4").arg(skill?str(skill->name):QStringLiteral("Attack")).arg(a.rating)
                .arg(QString::fromLatin1(conditions[static_cast<int>(a.condition)])).arg(a.threshold));
        }if(row>=0&&row<list->count())list->setCurrentRow(row);
    };
    auto configure=[&](il::EnemyAction& a){
        QDialog sub(&dialog);sub.setWindowTitle("Action");auto* box=new QVBoxLayout(&sub);auto* form=new QFormLayout;box->addLayout(form);
        auto* skill=new QComboBox;skill->addItem("Basic Attack",0u);for(const auto& s:db.skills)skill->addItem(str(s.name),static_cast<quint32>(s.id));skill->setCurrentIndex(skill->findData(static_cast<quint32>(a.skillId)));
        auto* rating=number(1,9,a.rating);auto* condition=new QComboBox;condition->addItems({"Always","HP at most (%)","MP at least (%)","Turn at least"});condition->setCurrentIndex(static_cast<int>(a.condition));
        auto* threshold=number(0,9999,a.threshold);
        auto update=[&]{const int c=condition->currentIndex();threshold->setEnabled(c!=0);threshold->setRange(c==3?1:0,c==0?0:c==3?9999:100);};
        QObject::connect(condition,&QComboBox::currentIndexChanged,&sub,[&](int){update();});update();
        form->addRow("Action",skill);form->addRow("Rating",rating);form->addRow("Condition",condition);form->addRow("Threshold",threshold);
        if(!acceptDialog(sub,box))return false;
        a={skill->currentData().toUInt(),rating->value(),static_cast<il::EnemyCondition>(condition->currentIndex()),threshold->value()};return true;
    };
    auto* row=new QHBoxLayout;layout->addLayout(row);auto* add=new QPushButton("Add");auto* edit=new QPushButton("Edit");auto* remove=new QPushButton("Remove");
    for(auto* b:{add,edit,remove})row->addWidget(b);
    QObject::connect(add,&QPushButton::clicked,&dialog,[&]{if(staged.size()>=il::maxEnemyActions)return;il::EnemyAction a;if(configure(a)){staged.push_back(a);rebuild(static_cast<int>(staged.size()-1));}});
    QObject::connect(edit,&QPushButton::clicked,&dialog,[&]{int i=list->currentRow();if(i>=0&&configure(staged[i]))rebuild(i);});
    QObject::connect(remove,&QPushButton::clicked,&dialog,[&]{int i=list->currentRow();if(i>=0){staged.erase(staged.begin()+i);rebuild(i);}});
    rebuild(0);if(!acceptDialog(dialog,layout))return false;actions=std::move(staged);return true;
}
bool editEnemy(QWidget* parent,il::EnemyRecord& enemy,const il::Database& db){
    QDialog dialog(parent);dialog.setWindowTitle("Enemy");dialog.resize(680,600);
    auto* layout=new QVBoxLayout(&dialog);auto* tabs=new QTabWidget;layout->addWidget(tabs);
    auto* basic=new QWidget;auto* form=new QFormLayout(basic);
    auto* name=new QLineEdit(str(enemy.name));name->setMaxLength(128);
    form->addRow("Name",name);auto fields=parameterFields(form,enemy.parameters,il::maxParameter,true);
    auto* exp=number(0,il::maxReward,enemy.exp);auto* gold=number(0,il::maxReward,enemy.gold);
    form->addRow("EXP",exp);form->addRow("Gold",gold);auto combat=enemy.combat;auto* combatButton=new QPushButton("Combat Traits...");form->addRow(combatButton);
    QObject::connect(combatButton,&QPushButton::clicked,&dialog,[&]{editCombatTraits(&dialog,combat,db);});tabs->addTab(basic,"General");
    auto battleSprite=enemy.battleSpritePng;auto* graphicTab=new QWidget;auto* graphicsLayout=new QVBoxLayout(graphicTab);
    auto* graphic=new QPushButton("Enemy Battler PNG...");graphicsLayout->addWidget(graphic);graphicsLayout->addStretch();
    QObject::connect(graphic,&QPushButton::clicked,&dialog,[&]{editBattleGraphic(&dialog,battleSprite,false);});
    tabs->addTab(graphicTab,"Graphics");
    auto* actions=new QWidget;auto* actionLayout=new QVBoxLayout(actions);
    actionLayout->addWidget(new QLabel("Available skills (basic attack remains available)"));
    auto* skills=new QListWidget;actionLayout->addWidget(skills);
    for(const auto& s:db.skills){
        auto* item=new QListWidgetItem(QStringLiteral("%1: %2").arg(s.id).arg(str(s.name)),skills);
        item->setData(Qt::UserRole,static_cast<quint32>(s.id));
        item->setCheckState(std::find(enemy.skills.begin(),enemy.skills.end(),s.id)!=enemy.skills.end()?Qt::Checked:Qt::Unchecked);
    }
    auto actionRules=enemy.actions;auto* rulesButton=new QPushButton("Action Patterns...");actionLayout->addWidget(rulesButton);
    QObject::connect(rulesButton,&QPushButton::clicked,&dialog,[&]{editEnemyActions(&dialog,actionRules,db);});
    tabs->addTab(actions,"Skills");
    auto* rewards=new QWidget;auto* rewardForm=new QGridLayout(rewards);
    rewardForm->addWidget(new QLabel("Type"),0,0);rewardForm->addWidget(new QLabel("Drop"),0,1);rewardForm->addWidget(new QLabel("Chance 1/N"),0,2);
    std::array<QComboBox*,3> kind{},record{};std::array<QSpinBox*,3> chance{};
    for(int i=0;i<3;++i){
        kind[i]=new QComboBox;kind[i]->addItems({"None","Item","Weapon","Armor"});
        record[i]=new QComboBox;chance[i]=number(1,1000,1);
        auto update=[&,i]{
            const int k=kind[i]->currentIndex();record[i]->clear();
            auto populate=[&](const auto& list){for(const auto& row:list)record[i]->addItem(str(row.name),static_cast<quint32>(row.id));};
            if(k==1)populate(db.items);else if(k==2)populate(db.weapons);else if(k==3)populate(db.armors);
            record[i]->setEnabled(k!=0);chance[i]->setEnabled(k!=0);
        };
        QObject::connect(kind[i],&QComboBox::currentIndexChanged,&dialog,[update](int){update();});
        if(static_cast<std::size_t>(i)<enemy.drops.size()){
            const auto& drop=enemy.drops[i];kind[i]->setCurrentIndex(static_cast<int>(drop.kind)+1);update();
            record[i]->setCurrentIndex(record[i]->findData(static_cast<quint32>(drop.id)));chance[i]->setValue(drop.denominator);
        }else update();
        rewardForm->addWidget(kind[i],i+1,0);rewardForm->addWidget(record[i],i+1,1);rewardForm->addWidget(chance[i],i+1,2);
    }
    tabs->addTab(rewards,"Drops");
    if(!acceptDialog(dialog,layout))return false;
    enemy.name=utf8(name->text().trimmed());for(int i=0;i<8;++i)enemy.parameters[i]=fields[i]->value();
    enemy.battleSpritePng=std::move(battleSprite);enemy.combat=std::move(combat);enemy.exp=exp->value();enemy.gold=gold->value();enemy.skills.clear();enemy.drops.clear();enemy.actions=std::move(actionRules);
    for(int i=0;i<skills->count();++i)if(skills->item(i)->checkState()==Qt::Checked)enemy.skills.push_back(skills->item(i)->data(Qt::UserRole).toUInt());
    for(int i=0;i<3;++i)if(kind[i]->currentIndex()!=0)enemy.drops.push_back({static_cast<il::DropKind>(kind[i]->currentIndex()-1),record[i]->currentData().toUInt(),chance[i]->value()});
    return true;
}
bool editTroop(QWidget* parent,il::TroopRecord& troop,const il::Database& db){
    if(db.enemies.empty()){QMessageBox::warning(parent,"Troops","Create an enemy first.");return false;}
    QDialog dialog(parent);dialog.setWindowTitle("Troop");dialog.resize(690,500);
    auto* layout=new QVBoxLayout(&dialog);auto* form=new QFormLayout;layout->addLayout(form);
    auto* name=new QLineEdit(str(troop.name));name->setMaxLength(128);form->addRow("Name",name);
    auto* list=new QListWidget;layout->addWidget(list,1);
    auto* rewards=new QLabel;layout->addWidget(rewards);
    auto members=troop.members;
    auto rebuild=[&](int selected){
        list->clear();il::TroopRecord preview;preview.members=members;
        for(const auto& m:members){const auto* e=il::findEnemy(db,m.enemyId);
            list->addItem(QStringLiteral("%1 (%2, %3)%4").arg(e?str(e->name):QStringLiteral("?")).arg(m.x).arg(m.y).arg(m.hidden?" [Hidden]":""));}
        const auto total=il::troopRewards(db,preview);
        rewards->setText(QStringLiteral("Potential rewards: %1 EXP / %2 gold").arg(static_cast<qlonglong>(total.exp)).arg(static_cast<qlonglong>(total.gold)));
        if(selected>=0 && selected<list->count())list->setCurrentRow(selected);
    };
    auto configure=[&](il::TroopMember& member){
        QDialog sub(&dialog);sub.setWindowTitle("Troop Member");
        auto* box=new QVBoxLayout(&sub);auto* fields=new QFormLayout;box->addLayout(fields);
        auto* enemy=new QComboBox;for(const auto& e:db.enemies)enemy->addItem(str(e.name),static_cast<quint32>(e.id));
        if(member.enemyId)enemy->setCurrentIndex(enemy->findData(static_cast<quint32>(member.enemyId)));
        auto* x=number(0,815,member.x);auto* y=number(0,623,member.y);
        auto* hidden=new QCheckBox;hidden->setChecked(member.hidden);
        fields->addRow("Enemy",enemy);fields->addRow("X",x);fields->addRow("Y",y);fields->addRow("Initially hidden",hidden);
        if(!acceptDialog(sub,box))return false;
        member={enemy->currentData().toUInt(),x->value(),y->value(),hidden->isChecked()};return true;
    };
    auto* row=new QHBoxLayout;layout->addLayout(row);
    auto* add=new QPushButton("Add");auto* edit=new QPushButton("Edit");auto* remove=new QPushButton("Remove");
    for(auto* b:{add,edit,remove})row->addWidget(b);
    QObject::connect(add,&QPushButton::clicked,&dialog,[&]{if(members.size()>=il::maxTroopMembers)return;
        il::TroopMember m;if(configure(m)){members.push_back(m);rebuild(static_cast<int>(members.size()-1));}});
    QObject::connect(edit,&QPushButton::clicked,&dialog,[&]{int i=list->currentRow();if(i>=0 && configure(members[i]))rebuild(i);});
    QObject::connect(remove,&QPushButton::clicked,&dialog,[&]{int i=list->currentRow();if(i>=0){members.erase(members.begin()+i);rebuild(i);}});
    rebuild(0);if(!acceptDialog(dialog,layout))return false;
    troop.name=utf8(name->text().trimmed());troop.members=std::move(members);return true;
}
bool editState(QWidget* parent,il::StateRecord& state,const il::Database&){
    QDialog dialog(parent);dialog.setWindowTitle("State");dialog.resize(520,540);
    auto* layout=new QVBoxLayout(&dialog);auto* form=new QFormLayout;layout->addLayout(form);
    auto* name=new QLineEdit(str(state.name));name->setMaxLength(128);
    auto* icon=number(0,65535,state.icon);auto* priority=number(0,100,state.priority);
    auto* restrict=new QComboBox;restrict->addItems({"None","Cannot Act"});restrict->setCurrentIndex(static_cast<int>(state.restriction));
    auto* minimum=number(0,999,state.minTurns);auto* maximum=number(0,999,state.maxTurns);
    auto* remove=new QCheckBox;remove->setChecked(state.removeAtBattleEnd);
    form->addRow("Name",name);form->addRow("Icon",icon);form->addRow("Priority",priority);form->addRow("Restriction",restrict);
    form->addRow("Minimum turns",minimum);form->addRow("Maximum turns",maximum);form->addRow("Remove at battle end",remove);
    auto* hpRegen=number(-100,100,state.hpRegen);auto* mpRegen=number(-100,100,state.mpRegen);
    form->addRow("HP regeneration / round (%)",hpRegen);form->addRow("MP regeneration / round (%)",mpRegen);
    form->addRow(new QLabel("Parameter rates (%)"));
    auto rates=parameterFields(form,state.rates,1000,false);
    if(!acceptDialog(dialog,layout))return false;
    state.name=utf8(name->text().trimmed());state.icon=icon->value();state.priority=priority->value();
    state.restriction=static_cast<il::StateRestriction>(restrict->currentIndex());state.minTurns=minimum->value();state.maxTurns=maximum->value();
    state.removeAtBattleEnd=remove->isChecked();state.hpRegen=hpRegen->value();state.mpRegen=mpRegen->value();for(int i=0;i<8;++i)state.rates[i]=rates[i]->value();return true;
}
bool editAnimation(QWidget* parent,il::AnimationRecord& a,const il::Database&){
    auto next=a;QDialog dialog(parent);dialog.setWindowTitle("Animation");dialog.resize(520,530);
    auto* layout=new QVBoxLayout(&dialog);auto* form=new QFormLayout;layout->addLayout(form);
    auto* name=new QLineEdit(str(a.name));name->setMaxLength(128);form->addRow("Name",name);
    auto* import=new QPushButton("Import PNG sheet...");form->addRow(import);
    auto* cols=number(1,16,a.columns);auto* rows=number(1,16,a.rows);auto* frames=number(1,256,a.frames);auto* fps=number(1,60,a.fps);
    form->addRow("Columns",cols);form->addRow("Rows",rows);form->addRow("Frames",frames);form->addRow("FPS",fps);
    auto* preview=new QLabel("Import a PNG");preview->setAlignment(Qt::AlignCenter);preview->setMinimumHeight(200);layout->addWidget(preview,1);
    auto* status=new QLabel;layout->addWidget(status);
    QImage image;if(!next.png.empty())image.loadFromData(reinterpret_cast<const uchar*>(next.png.data()),static_cast<int>(next.png.size()),"PNG");
    int frame=0;
    auto update=[&]{
        next.columns=cols->value();next.rows=rows->value();next.frames=frames->value();next.fps=fps->value();
        try{
            const auto rect=il::animationFrame(next,frame%next.frames);
            if(image.isNull())throw std::invalid_argument("PNG not decoded");
            preview->setPixmap(QPixmap::fromImage(image.copy(rect.x,rect.y,rect.width,rect.height).scaled(280,200,Qt::KeepAspectRatio,Qt::FastTransformation)));
            status->setText(QStringLiteral("%1 x %2 | %3 ms").arg(rect.width).arg(rect.height).arg(il::animationDurationMs(next)));
            frame=(frame+1)%next.frames;
        }catch(const std::exception& error){preview->setText("No valid preview");status->setText(QString::fromUtf8(error.what()));}
    };
    QObject::connect(import,&QPushButton::clicked,&dialog,[&]{
        const auto path=QFileDialog::getOpenFileName(&dialog,"Import Animation",QString(),"PNG (*.png)");if(path.isEmpty())return;
        QFile file(path);if(!file.open(QIODevice::ReadOnly)||file.size()>static_cast<qint64>(il::maxTilesetBytes)){QMessageBox::warning(&dialog,"Animation","Invalid PNG size");return;}
        const auto bytes=file.readAll();std::string png(bytes.constData(),static_cast<std::size_t>(bytes.size()));
        try{il::pngImageSize(png);}catch(const std::exception& error){QMessageBox::warning(&dialog,"Animation",QString::fromUtf8(error.what()));return;}
        QImage decoded;if(!decoded.loadFromData(bytes,"PNG")){QMessageBox::warning(&dialog,"Animation","Cannot decode PNG");return;}
        next.png=std::move(png);image=std::move(decoded);frame=0;update();
    });
    QTimer timer;timer.setInterval(1000/fps->value());QObject::connect(&timer,&QTimer::timeout,&dialog,update);
    QObject::connect(fps,&QSpinBox::valueChanged,&dialog,[&](int value){timer.setInterval(1000/value);update();});
    timer.start();update();
    if(!acceptDialog(dialog,layout))return false;
    next.name=utf8(name->text().trimmed());next.columns=cols->value();next.rows=rows->value();next.frames=frames->value();next.fps=fps->value();
    a=std::move(next);return true;
}
template<class Record,class Edit>
QWidget* makeTable(QDialog& dialog,il::Database& staged,std::vector<Record> il::Database::* member,Edit edit,bool& changed,const char* prefix){
    auto* tab=new QWidget;auto* layout=new QVBoxLayout(tab);
    auto* list=new QListWidget;layout->addWidget(list,1);
    auto* row=new QHBoxLayout;layout->addLayout(row);
    auto* add=new QPushButton("New");auto* update=new QPushButton("Edit");auto* remove=new QPushButton("Delete");
    for(auto* button:{add,update,remove})row->addWidget(button);
    auto rebuild=[&staged,member,list](il::RecordId selected){
        list->clear();for(const auto& r:staged.*member){
            auto* item=new QListWidgetItem(QStringLiteral("%1: %2").arg(r.id,3,10,QChar('0')).arg(str(r.name)),list);
            item->setData(Qt::UserRole,static_cast<quint32>(r.id));if(r.id==selected)list->setCurrentItem(item);
        }
    };
    auto selected=[list](){return list->currentItem()?list->currentItem()->data(Qt::UserRole).toUInt():0u;};
    auto commit=[&dialog,&staged,&changed,rebuild](il::Database next,il::RecordId id){
        try{il::validateDatabase(next);staged=std::move(next);changed=true;rebuild(id);}
        catch(const std::exception& error){QMessageBox::warning(&dialog,"Database",QString::fromUtf8(error.what()));}
    };
    QObject::connect(add,&QPushButton::clicked,&dialog,[&dialog,&staged,member,edit,commit,prefix]{
        auto next=staged;auto& records=next.*member;
        il::RecordId id=1;while(id<=il::maxRecordId && std::any_of(records.begin(),records.end(),[&](const auto& r){return r.id==id;}))++id;
        if(id>il::maxRecordId){QMessageBox::warning(&dialog,"Database","Record limit reached.");return;}
        Record record;record.id=id;record.name=std::string(prefix)+" "+std::to_string(id);
        if(edit(&dialog,record,next)){records.push_back(std::move(record));std::sort(records.begin(),records.end(),[](const auto& a,const auto& b){return a.id<b.id;});commit(std::move(next),id);}
    });
    QObject::connect(update,&QPushButton::clicked,&dialog,[&dialog,&staged,member,edit,commit,selected]{
        const auto id=selected();auto next=staged;auto& records=next.*member;
        auto it=std::find_if(records.begin(),records.end(),[&](const auto& r){return r.id==id;});
        if(it!=records.end() && edit(&dialog,*it,next))commit(std::move(next),id);
    });
    QObject::connect(remove,&QPushButton::clicked,&dialog,[&dialog,&staged,member,commit,selected]{
        const auto id=selected();if(!id)return;
        if(QMessageBox::question(&dialog,"Delete","Delete the selected record?",QMessageBox::Yes|QMessageBox::No,QMessageBox::No)!=QMessageBox::Yes)return;
        auto next=staged;auto& records=next.*member;
        records.erase(std::remove_if(records.begin(),records.end(),[&](const auto& r){return r.id==id;}),records.end());
        commit(std::move(next),0);
    });
    rebuild(0);return tab;
}
}
bool editDatabase(QWidget* parent,il::ProjectDocument& document,const TilePropertiesEditor& editTiles,il::TilesetId profile){
    auto staged=document.database;auto properties=il::tilesetProperties(document,profile);auto common=document.commonEvents;bool changed=false;
    QDialog dialog(parent);dialog.setWindowTitle("Database");dialog.resize(860,600);
    auto* layout=new QVBoxLayout(&dialog);auto* tabs=new QTabWidget;layout->addWidget(tabs,1);
    tabs->addTab(makeTable(dialog,staged,&il::Database::actors,editActor,changed,"Actor"),"Actors");
    tabs->addTab(makeTable(dialog,staged,&il::Database::classes,editClass,changed,"Class"),"Classes");
    tabs->addTab(makeTable(dialog,staged,&il::Database::skills,editSkill,changed,"Skill"),"Skills");
    tabs->addTab(makeTable(dialog,staged,&il::Database::items,[](QWidget* p,il::ItemRecord& i,const il::Database&){return editItem(p,i);},changed,"Item"),"Items");
    tabs->addTab(makeTable(dialog,staged,&il::Database::weapons,editEquipment<il::WeaponRecord>,changed,"Weapon"),"Weapons");
    tabs->addTab(makeTable(dialog,staged,&il::Database::armors,editEquipment<il::ArmorRecord>,changed,"Armor"),"Armors");
    tabs->addTab(makeTable(dialog,staged,&il::Database::enemies,editEnemy,changed,"Enemy"),"Enemies");
    tabs->addTab(makeTable(dialog,staged,&il::Database::troops,editTroop,changed,"Troop"),"Troops");
    tabs->addTab(makeTable(dialog,staged,&il::Database::states,editState,changed,"State"),"States");
    tabs->addTab(makeTable(dialog,staged,&il::Database::animations,editAnimation,changed,"Animation"),"Animations");
    auto* tiles=new QWidget;auto* tileLayout=new QVBoxLayout(tiles);
    tileLayout->addWidget(new QLabel("Project tileset: edit the current tile passage and terrain properties."));
    auto* tileButton=new QPushButton("Edit Tileset Properties...");tileLayout->addWidget(tileButton);tileLayout->addStretch();
    QObject::connect(tileButton,&QPushButton::clicked,&dialog,[&]{if(editTiles && editTiles(&dialog,properties))changed=true;});
    tabs->addTab(tiles,"Tilesets");
    auto* commonTab=new QWidget;auto* commonLayout=new QVBoxLayout(commonTab);
    commonLayout->addWidget(new QLabel("Reusable event command lists."));
    auto* commonButton=new QPushButton("Edit Common Events...");commonLayout->addWidget(commonButton);commonLayout->addStretch();
    QObject::connect(commonButton,&QPushButton::clicked,&dialog,[&]{
        if(editCommonEvents(&dialog,common,document.events,il::mapInfos(document)))changed=true;
    });
    tabs->addTab(commonTab,"Common Events");
    auto* system1=new QWidget;auto* form1=new QFormLayout(system1);
    auto* gold=number(0,il::maxReward,staged.system.startingGold);form1->addRow("Starting Gold",gold);
    auto* sideView=new QCheckBox;sideView->setChecked(staged.system.sideView);form1->addRow("Side-view battle",sideView);
    auto* followers=new QCheckBox;followers->setChecked(staged.system.showFollowers);form1->addRow("Show player followers",followers);
    auto background=staged.system.battlebackPng;auto* backgroundButton=new QPushButton("Battle Background...");
    form1->addRow(backgroundButton);QObject::connect(backgroundButton,&QPushButton::clicked,&dialog,[&]{editBattleGraphic(&dialog,background,false);});
    tabs->addTab(system1,"System 1");
    auto* system2=new QWidget;auto* form2=new QFormLayout(system2);
    auto* encounters=new QCheckBox;encounters->setChecked(staged.system.encountersEnabled);
    auto* hp=new QCheckBox;hp->setChecked(staged.system.showEnemyHP);
    form2->addRow("Enable random encounters",encounters);form2->addRow("Show enemy HP gauges",hp);
    auto* agility=new QCheckBox;agility->setChecked(staged.system.agilityOrder);form2->addRow("Agility-based turn order",agility);
    tabs->addTab(system2,"System 2");
    auto* appearance=new QWidget;auto* styleForm=new QFormLayout(appearance);
    auto* fontFamily=new QFontComboBox;fontFamily->setEditable(true);fontFamily->setEditText(str(staged.system.dialogueFont));styleForm->addRow("Dialogue font",fontFamily);
    auto* fontPx=number(16,28,staged.system.dialogueFontPx);styleForm->addRow("Font size (px)",fontPx);
    auto* skin=new QComboBox;auto* icons=new QComboBox;skin->addItem("Default",0);icons->addItem("(None)",0);
    for(const auto& picture:document.pictures){
        const auto size=il::pngImageSize(picture.png);const auto name=QStringLiteral("%1: %2").arg(picture.id).arg(str(picture.name));
        if(size.width==192 && size.height==192)skin->addItem(name,picture.id);
        if(size.width==512 && size.height>=32 && size.height%32==0)icons->addItem(name,picture.id);
    }
    skin->setCurrentIndex(std::max(0,skin->findData(staged.system.windowskin)));icons->setCurrentIndex(std::max(0,icons->findData(staged.system.iconset)));
    styleForm->addRow("Window skin",skin);styleForm->addRow("Icon sheet",icons);
    auto* styleNote=new QLabel("Import PNGs into Game > Picture Library first. Windowskin: 192 x 192. Icon sheet: 512 pixels wide, 32 x 32 cells. Dialogue escapes: \\C[0-31] color, \\I[n] icon.");styleNote->setWordWrap(true);styleForm->addRow(styleNote);
    tabs->addTab(appearance,"Appearance");
    auto editType=[](QWidget* parent,il::TypeRecord& type,const il::Database&){
        QDialog sub(parent);sub.setWindowTitle("Type");auto* layout=new QVBoxLayout(&sub);
        auto* name=new QLineEdit(str(type.name));name->setMaxLength(128);layout->addWidget(name);
        if(!acceptDialog(sub,layout))return false;type.name=utf8(name->text().trimmed());return true;
    };
    auto* types=new QTabWidget;
    types->addTab(makeTable(dialog,staged,&il::Database::elements,editType,changed,"Element"),"Elements");
    types->addTab(makeTable(dialog,staged,&il::Database::weaponTypes,editType,changed,"Weapon Type"),"Weapon Types");
    types->addTab(makeTable(dialog,staged,&il::Database::armorTypes,editType,changed,"Armor Type"),"Armor Types");
    tabs->addTab(types,"Types");
    auto* terms=new QWidget;auto* termForm=new QFormLayout(terms);
    const char* labels[]={"Level","HP","MP","TP","Attack","Guard","Skill","Item","Currency","Round","Empty list"};
    std::array<QLineEdit*,static_cast<std::size_t>(il::Term::Count)> entries{};
    for(std::size_t i=0;i<entries.size();++i){
        entries[i]=new QLineEdit(str(staged.system.terms[i]));entries[i]->setMaxLength(32);termForm->addRow(labels[i],entries[i]);
    }
    tabs->addTab(terms,"Terms");
    auto* buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel);layout->addWidget(buttons);
    QObject::connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
    QObject::connect(buttons,&QDialogButtonBox::accepted,&dialog,[&]{
        auto next=staged;next.system.startingGold=gold->value();next.system.encountersEnabled=encounters->isChecked();next.system.showEnemyHP=hp->isChecked();next.system.agilityOrder=agility->isChecked();next.system.sideView=sideView->isChecked();next.system.showFollowers=followers->isChecked();next.system.battlebackPng=background;
        next.system.dialogueFont=utf8(fontFamily->currentText().trimmed());next.system.dialogueFontPx=fontPx->value();next.system.windowskin=skin->currentData().toInt();next.system.iconset=icons->currentData().toInt();
        for(std::size_t i=0;i<entries.size();++i)next.system.terms[i]=utf8(entries[i]->text().trimmed());
        try{il::validateDatabase(next);auto candidate=document;candidate.database=next;candidate.commonEvents=common;il::tilesetProperties(candidate,profile)=properties;
            il::validateEvents(candidate.events,il::mapInfos(candidate),candidate.commonEvents);il::validateRpgReferences(candidate);}
        catch(const std::exception& error){QMessageBox::warning(&dialog,"Database",QString::fromUtf8(error.what()));return;}
        changed=changed || next.system.startingGold!=staged.system.startingGold || next.system.encountersEnabled!=staged.system.encountersEnabled ||
            next.system.showEnemyHP!=staged.system.showEnemyHP || next.system.agilityOrder!=staged.system.agilityOrder || next.system.sideView!=staged.system.sideView || next.system.showFollowers!=staged.system.showFollowers || next.system.battlebackPng!=staged.system.battlebackPng || next.system.terms!=staged.system.terms || next.system.dialogueFont!=staged.system.dialogueFont || next.system.dialogueFontPx!=staged.system.dialogueFontPx || next.system.windowskin!=staged.system.windowskin || next.system.iconset!=staged.system.iconset;
        staged=std::move(next);dialog.accept();
    });
    if(dialog.exec()!=QDialog::Accepted || !changed)return false;
    document.database=std::move(staged);il::tilesetProperties(document,profile)=std::move(properties);document.commonEvents=std::move(common);return true;
}


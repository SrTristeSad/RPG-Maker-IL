#include "event_dialog.hpp"
#include "character_generator.hpp"
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QGridLayout>
#include <QListWidget>
#include <QPushButton>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QSpinBox>
#include <QComboBox>
#include <QCheckBox>
#include <QMessageBox>
#include <algorithm>
#include <limits>
#include <stdexcept>
#include <QLabel>
#include <QFileDialog>
#include <QFile>
#include <QImage>
#include <QPixmap>
#include <QStringList>
namespace {
QString str(const std::string& s){return QString::fromUtf8(s.data(),static_cast<qsizetype>(s.size()));}
QString variableLabel(const il::EventCommand& c){
    const auto& v=c.variable;
    const bool compare=c.kind==il::CommandKind::IfCompare;
    const QStringList operations=compare?QStringList{"=",">=","<=",">","<","!="}:QStringList{"=","+=","-=","*=","/=","%="};
    const auto lhs=v.last>c.index?QStringLiteral("Variables %1-%2").arg(c.index).arg(v.last):QStringLiteral("Variable %1").arg(c.index);
    const auto rhs=v.source==il::OperandSource::Variable?QStringLiteral("Variable %1").arg(v.operand):
        v.source==il::OperandSource::Random?QStringLiteral("Random(%1, %2)").arg(v.operand).arg(v.upper):QString::number(v.operand);
    return (compare?QStringLiteral("IF "):QString())+lhs+" "+operations.value(v.operation,"?")+" "+rhs;
}
QStringList gameDataNames(){return {"Gold","Item count","Weapon count","Armor count","Party size","Actor in party",
    "Actor level","Actor HP","Actor MP","Actor TP","Actor has state","Actor equipped weapon","Actor equipped armor","Actor parameter","Actor EXP"};}
QString gameDataLabel(const il::EventCommand& c){
    const auto& q=c.gameData;const auto& v=c.variable;
    auto name=gameDataNames().value(static_cast<int>(q.kind),"?");
    if(q.id)name+=QStringLiteral(" #%1").arg(q.id);
    if(q.kind==il::GameDataKind::ActorParameter)name+=QStringLiteral(" [%1]").arg(q.detail);
    else if(q.detail)name+=QStringLiteral(" / #%1").arg(q.detail);
    if(q.includeEquipped)name+=" (with equipped)";
    if(c.kind==il::CommandKind::ReadGameData)return QStringLiteral("Variable %1 = %2").arg(c.index).arg(name);
    const QStringList ops{"=",">=","<=",">","<","!="};
    return "IF "+name+" "+ops.value(v.operation,"?")+" "+
        (v.source==il::OperandSource::Variable?QStringLiteral("Variable %1").arg(v.operand):QString::number(v.operand));
}
QString commandLabel(const il::EventCommand& c){
    switch(c.kind){
        case il::CommandKind::Text:return "Show Text: "+(c.dialogue.speaker.empty()?QString():str(c.dialogue.speaker)+": ")+str(c.text).left(64);
        case il::CommandKind::Transfer:return c.target?QStringLiteral("Transfer: MAP%1 (%2,%3)").arg(c.target->map).arg(c.target->cell.x).arg(c.target->cell.y):QStringLiteral("Transfer");
        case il::CommandKind::Switch:return QStringLiteral("Switch %1 = %2").arg(c.index).arg(c.value?"ON":"OFF");
        case il::CommandKind::SetVariable:return QStringLiteral("Variable %1 = %2").arg(c.index).arg(c.value);
        case il::CommandKind::AddVariable:return QStringLiteral("Variable %1 += %2").arg(c.index).arg(c.value);
        case il::CommandKind::SelfSwitch:return QStringLiteral("Self Switch %1 = %2").arg(c.index).arg(c.value?"ON":"OFF");
        case il::CommandKind::IfSwitch:return QStringLiteral("IF Switch %1 = %2").arg(c.index).arg(c.value?"ON":"OFF");
        case il::CommandKind::IfVariable:return QStringLiteral("IF Variable %1 >= %2").arg(c.index).arg(c.value);
        case il::CommandKind::IfVariableEqual:return QStringLiteral("IF Variable %1 = %2").arg(c.index).arg(c.value);
        case il::CommandKind::CallCommon:return QStringLiteral("Call Common Event %1").arg(c.index);
        case il::CommandKind::ChangePartyMember:return QStringLiteral("Change Party Member %1: %2").arg(c.index).arg(c.value?"Add":"Remove");
        case il::CommandKind::ChangeHP:return QStringLiteral("Change HP (actor %1): %2").arg(c.index).arg(c.value);
        case il::CommandKind::ChangeMP:return QStringLiteral("Change MP (actor %1): %2").arg(c.index).arg(c.value);
        case il::CommandKind::RecoverAll:return QStringLiteral("Recover All (actor %1)").arg(c.index);
        case il::CommandKind::ChangeState:return QStringLiteral("Change State (actor %1): %2").arg(c.index).arg(c.value);
        case il::CommandKind::ChangeEquipment:return QStringLiteral("Change Equipment (actor %1, slot %2): %3").arg(c.index).arg(c.extra).arg(c.value);
        case il::CommandKind::ChangeWeapon:return QStringLiteral("Change Weapon %1: %2").arg(c.index).arg(c.value);
        case il::CommandKind::ChangeArmor:return QStringLiteral("Change Armor %1: %2").arg(c.index).arg(c.value);
        case il::CommandKind::Shop:return QStringLiteral("Shop Processing (%1 goods)").arg(static_cast<int>(c.goods.size()));
        case il::CommandKind::ScrollMap:return QStringLiteral("Scroll Map: %1 tiles").arg(c.value);
        case il::CommandKind::ReturnCamera:return QStringLiteral("Return Camera to Player");
        case il::CommandKind::ShowBalloon:return QStringLiteral("Show Balloon: %1").arg(c.value);
        case il::CommandKind::InputNumber:return QStringLiteral("Input Number: Variable %1 (%2 digits)").arg(c.index).arg(c.value);
        case il::CommandKind::NameInput:return QStringLiteral("Name Input: Actor %1 (%2 characters)").arg(c.index).arg(c.value);
        case il::CommandKind::SelectItem:return QStringLiteral("Select Item: Variable %1").arg(c.index);
        case il::CommandKind::ChangeFollowers:return c.value?QStringLiteral("Change Player Followers: Show"):QStringLiteral("Change Player Followers: Hide");
        case il::CommandKind::GatherFollowers:return QStringLiteral("Gather Followers");
        case il::CommandKind::ShowAnimation:return QStringLiteral("Show Animation: %1").arg(c.value);
        case il::CommandKind::SetMoveRoute:return QStringLiteral("Set Movement Route: %1 (%2)").arg((c.extra&2)?QStringLiteral("This Event"):c.index==0?QStringLiteral("Player"):QString::number(c.index)).arg(str(c.text).left(40));
        case il::CommandKind::ShowPicture:case il::CommandKind::MovePicture:case il::CommandKind::RotatePicture:case il::CommandKind::TintPicture:case il::CommandKind::ErasePicture:
            return QStringLiteral("%1: #%2").arg(QStringList{"Show Picture","Move Picture","Rotate Picture","Tint Picture","Erase Picture","Set Movement Route"}.at(static_cast<int>(c.kind)-38)).arg(c.index);
        case il::CommandKind::FadeOut:case il::CommandKind::FadeIn:case il::CommandKind::FlashScreen:case il::CommandKind::ShakeScreen:case il::CommandKind::TintScreen:case il::CommandKind::WeatherEffect:
            return QStringLiteral("%1: %2 / %3%4").arg(QStringList{"Fade Out","Fade In","Flash Screen","Shake Screen","Tint Screen","Weather"}.at(static_cast<int>(c.kind)-32)).arg(c.index).arg(c.value).arg(c.extra?" (wait)":"");
        case il::CommandKind::PlayBGM:case il::CommandKind::PlayBGS:case il::CommandKind::PlayME:case il::CommandKind::PlaySE:
            return QStringLiteral("%1: Audio %2, volume %3").arg(QStringList{"BGM","BGS","ME","SE"}.at(static_cast<int>(c.kind)-28)).arg(c.index).arg(c.value);
        case il::CommandKind::ChangeGold:return QStringLiteral("Change Gold: %1").arg(c.value);
        case il::CommandKind::ChangeItem:return QStringLiteral("Change Item %1: %2").arg(c.index).arg(c.value);
        case il::CommandKind::ChangeExp:return QStringLiteral("Change EXP: %1").arg(c.value);
        case il::CommandKind::Battle:return QStringLiteral("Battle Processing: Troop %1 -> Variable %2").arg(c.index).arg(c.value);
        case il::CommandKind::Script:return "Run Lua Script: "+str(c.text).left(64);
        case il::CommandKind::Else:return "ELSE";
        case il::CommandKind::End:return "END";
        case il::CommandKind::Loop:return "Loop";
        case il::CommandKind::BreakLoop:return "Break Loop";
        case il::CommandKind::RepeatAbove:return "Repeat Above";
        case il::CommandKind::ExitEvent:return "Exit Event Processing";
        case il::CommandKind::Label:return "Label: "+str(c.text);
        case il::CommandKind::JumpLabel:return "Jump to Label: "+str(c.text);
        case il::CommandKind::ControlVariables:case il::CommandKind::IfCompare:return variableLabel(c);
        case il::CommandKind::IfGameData:case il::CommandKind::ReadGameData:return gameDataLabel(c);
        case il::CommandKind::Wait:return QStringLiteral("Wait %1 ms").arg(c.value);
        case il::CommandKind::Choice:return QStringLiteral("Show Choices -> Variable %1").arg(c.index);
    }
    return {};
}
bool editShopGoods(QWidget* parent,std::vector<il::ShopGood>& goods){
    auto staged=goods;QDialog dialog(parent);dialog.setWindowTitle("Shop Goods");dialog.resize(530,380);
    auto* layout=new QVBoxLayout(&dialog);auto* list=new QListWidget;layout->addWidget(list,1);
    auto rebuild=[&](int selected){list->clear();const char* labels[]={"Item","Weapon","Armor"};
        for(const auto& g:staged)list->addItem(QStringLiteral("%1 %2 — %3").arg(QString::fromLatin1(labels[static_cast<int>(g.kind)])).arg(g.id).arg(g.price<0?QStringLiteral("Database price"):QString::number(g.price)));
        if(selected>=0 && selected<list->count())list->setCurrentRow(selected);};
    auto configure=[&](il::ShopGood& g){
        QDialog sub(&dialog);sub.setWindowTitle("Merchandise");auto* box=new QVBoxLayout(&sub);auto* form=new QFormLayout;box->addLayout(form);
        auto* kind=new QComboBox;kind->addItems({"Item","Weapon","Armor"});kind->setCurrentIndex(static_cast<int>(g.kind));
        auto* id=new QSpinBox;id->setRange(1,il::maxRecordId);id->setValue(g.id?g.id:1);
        auto* price=new QSpinBox;price->setRange(-1,il::maxItemPrice);price->setSpecialValueText("Database price");price->setValue(g.price);
        form->addRow("Type",kind);form->addRow("Database ID",id);form->addRow("Price",price);
        auto* buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel);box->addWidget(buttons);
        QObject::connect(buttons,&QDialogButtonBox::accepted,&sub,&QDialog::accept);QObject::connect(buttons,&QDialogButtonBox::rejected,&sub,&QDialog::reject);
        if(sub.exec()!=QDialog::Accepted)return false;g={static_cast<il::DropKind>(kind->currentIndex()),static_cast<il::RecordId>(id->value()),price->value()};return true;
    };
    auto* row=new QHBoxLayout;layout->addLayout(row);auto* add=new QPushButton("Add");auto* edit=new QPushButton("Edit");auto* remove=new QPushButton("Remove");
    for(auto* b:{add,edit,remove})row->addWidget(b);
    QObject::connect(add,&QPushButton::clicked,&dialog,[&]{if(staged.size()>=il::maxShopGoods)return;il::ShopGood g;if(configure(g)){staged.push_back(g);rebuild(static_cast<int>(staged.size()-1));}});
    QObject::connect(edit,&QPushButton::clicked,&dialog,[&]{const int i=list->currentRow();if(i>=0 && configure(staged[i]))rebuild(i);});
    QObject::connect(remove,&QPushButton::clicked,&dialog,[&]{const int i=list->currentRow();if(i>=0){staged.erase(staged.begin()+i);rebuild(i);}});
    auto* buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel);layout->addWidget(buttons);
    QObject::connect(buttons,&QDialogButtonBox::accepted,&dialog,[&]{if(staged.empty()){QMessageBox::warning(&dialog,"Shop","Add at least one good.");return;}dialog.accept();});
    QObject::connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
    rebuild(0);if(dialog.exec()!=QDialog::Accepted)return false;goods=std::move(staged);return true;
}
bool editRouteSteps(QWidget* parent,std::string& route,bool advanced){
    QDialog dialog(parent);dialog.setWindowTitle("Movement Route");dialog.resize(650,430);
    auto* layout=new QVBoxLayout(&dialog);auto* content=new QHBoxLayout;layout->addLayout(content,1);
    auto* list=new QListWidget;content->addWidget(list,1);auto* tools=new QVBoxLayout;content->addLayout(tools,1);
    const std::string codes="DLRUdlruW1234";
    const QStringList names={"Move Down","Move Left","Move Right","Move Up","Turn Down","Turn Left","Turn Right","Turn Up","Wait","Jump Down (2 tiles)","Jump Left (2 tiles)","Jump Right (2 tiles)","Jump Up (2 tiles)"};
    auto staged=route;
    auto rebuild=[&](int selection){
        list->clear();for(char code:staged){
            const auto index=codes.find(code);
            list->addItem(index==std::string::npos?QStringLiteral("Unknown"):names.at(static_cast<int>(index)));
        }
        if(list->count())list->setCurrentRow(std::clamp(selection,0,list->count()-1));
    };
    auto add=[&](char code){
        if(staged.size()>=128)return;const int index=list->currentRow()+1;staged.insert(staged.begin()+index,code);rebuild(index);
    };
    auto* commands=new QGridLayout;tools->addLayout(commands);
    for(int i=0;i<(advanced?13:4);++i){
        auto* button=new QPushButton(names.at(i));commands->addWidget(button,i/2,i%2);
        QObject::connect(button,&QPushButton::clicked,&dialog,[&,i]{add(codes[i]);});
    }
    tools->addStretch();auto* up=new QPushButton("Move earlier");auto* down=new QPushButton("Move later");auto* remove=new QPushButton("Delete");auto* clear=new QPushButton("Clear");
    for(auto* b:{up,down,remove,clear})tools->addWidget(b);
    auto reorder=[&](int delta){const int i=list->currentRow(),j=i+delta;if(i>=0&&j>=0&&j<list->count()){std::swap(staged[i],staged[j]);rebuild(j);}};
    QObject::connect(up,&QPushButton::clicked,&dialog,[&]{reorder(-1);});QObject::connect(down,&QPushButton::clicked,&dialog,[&]{reorder(1);});
    QObject::connect(remove,&QPushButton::clicked,&dialog,[&]{const int i=list->currentRow();if(i>=0){staged.erase(staged.begin()+i);rebuild(i);}});
    QObject::connect(clear,&QPushButton::clicked,&dialog,[&]{staged.clear();rebuild(0);});
    auto* buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel);layout->addWidget(buttons);
    QObject::connect(buttons,&QDialogButtonBox::accepted,&dialog,[&]{if(advanced && staged.empty()){QMessageBox::warning(&dialog,"Movement Route","Add at least one command.");return;}dialog.accept();});
    QObject::connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
    rebuild(0);if(dialog.exec()!=QDialog::Accepted)return false;route=std::move(staged);return true;
}
bool editForcedRoute(QWidget* parent,il::EventCommand& c){
    QDialog dialog(parent);dialog.setWindowTitle("Set Movement Route");
    auto* layout=new QVBoxLayout(&dialog);auto* form=new QFormLayout;layout->addLayout(form);
    auto* target=new QComboBox;target->addItems({"Player","This Event","Event ID"});
    target->setCurrentIndex((c.extra&2)?1:c.index?2:0);
    auto* id=new QSpinBox;id->setRange(1,il::maxGameValues);id->setValue(std::max(1,c.index));id->setEnabled(target->currentIndex()==2);
    QObject::connect(target,&QComboBox::currentIndexChanged,&dialog,[&](int i){id->setEnabled(i==2);});
    auto* interval=new QSpinBox;interval->setRange(160,60000);interval->setValue(std::max(160,c.value));
    auto* speed=new QSpinBox;speed->setRange(80,2000);speed->setValue(c.routeMotionMs);speed->setSuffix(" ms");
    auto* skip=new QCheckBox("Skip blocked movements");skip->setChecked((c.extra&1)!=0);
    auto steps=c.text;auto* edit=new QPushButton("Edit movement commands...");
    auto* count=new QLabel;auto refresh=[&]{count->setText(QStringLiteral("%1 commands").arg(static_cast<int>(steps.size())));};refresh();
    QObject::connect(edit,&QPushButton::clicked,&dialog,[&]{if(editRouteSteps(&dialog,steps,true))refresh();});
    form->addRow("Target",target);form->addRow("Event ID",id);form->addRow("Step interval (ms)",interval);form->addRow("Motion duration",speed);form->addRow(skip);form->addRow(edit,count);
    layout->addWidget(new QLabel("The event waits until the route finishes. Jump commands land two tiles away."));
    auto* buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel);layout->addWidget(buttons);
    QObject::connect(buttons,&QDialogButtonBox::accepted,&dialog,[&]{if(steps.empty()){QMessageBox::warning(&dialog,"Movement Route","Add at least one command.");return;}dialog.accept();});
    QObject::connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
    if(dialog.exec()!=QDialog::Accepted)return false;
    c.kind=il::CommandKind::SetMoveRoute;c.text=std::move(steps);c.index=target->currentIndex()==2?id->value():0;c.value=interval->value();c.routeMotionMs=speed->value();c.extra=(skip->isChecked()?1:0)|(target->currentIndex()==1?2:0);return true;
}
bool editMapVisual(QWidget* parent,il::EventCommand& c){
    QDialog dialog(parent);dialog.setWindowTitle(commandLabel(c));auto* layout=new QVBoxLayout(&dialog);
    auto* form=new QFormLayout;layout->addLayout(form);
    const bool character=c.kind==il::CommandKind::ShowBalloon||c.kind==il::CommandKind::ShowAnimation;
    const bool balloon=c.kind==il::CommandKind::ShowBalloon;
    QComboBox *target=nullptr,*direction=nullptr,*icon=nullptr;QSpinBox *eventId=nullptr,*amount=nullptr;
    if(character){
        target=new QComboBox;target->addItems({"Player","This Event","Event ID"});
        target->setCurrentIndex((c.extra&2)?1:c.index?2:0);form->addRow("Target",target);
        eventId=new QSpinBox;eventId->setRange(1,999);eventId->setValue(std::max(1,c.index));eventId->setEnabled(target->currentIndex()==2);form->addRow("Event ID",eventId);
        QObject::connect(target,&QComboBox::currentIndexChanged,&dialog,[&](int i){eventId->setEnabled(i==2);});
        if(balloon){icon=new QComboBox;icon->addItems({"Exclamation","Question","Music","Heart","Anger","Sweat","Ellipsis","Sleep"});icon->setCurrentIndex(std::clamp(c.value-1,0,7));form->addRow("Icon",icon);}
        else{amount=new QSpinBox;amount->setRange(1,999);amount->setValue(std::max(1,c.value));form->addRow("Database animation ID",amount);}
    }else if(c.kind==il::CommandKind::ScrollMap){
        direction=new QComboBox;direction->addItems({"Down","Left","Right","Up"});direction->setCurrentIndex(std::clamp(c.index,0,3));form->addRow("Direction",direction);
        amount=new QSpinBox;amount->setRange(1,256);amount->setValue(std::max(1,c.value));form->addRow("Distance (tiles)",amount);
    }
    auto* duration=new QSpinBox;duration->setRange(character?1:0,60000);duration->setValue(c.effectMs);duration->setSuffix(" ms");
    if(c.kind!=il::CommandKind::ShowAnimation)form->addRow("Duration",duration);else{duration->hide();form->addRow(new QLabel("Animation duration is determined by the database."));}
    auto* wait=new QCheckBox("Wait for completion");wait->setChecked((c.extra&1)!=0);form->addRow(wait);
    auto* buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel);layout->addWidget(buttons);
    QObject::connect(buttons,&QDialogButtonBox::accepted,&dialog,&QDialog::accept);QObject::connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
    if(dialog.exec()!=QDialog::Accepted)return false;
    c.extra=wait->isChecked()?1:0;c.effectMs=duration->value();
    if(character){c.index=target->currentIndex()==2?eventId->value():0;if(target->currentIndex()==1)c.extra|=2;c.value=balloon?icon->currentIndex()+1:amount->value();}
    else if(direction){c.index=direction->currentIndex();c.value=amount->value();}
    return true;
}
bool editPictureOptions(QWidget* parent,il::PictureOp op,int& slot,il::PictureCommand& p){
    QDialog dialog(parent);dialog.setWindowTitle("Picture Parameters");auto* layout=new QVBoxLayout(&dialog);
    auto* form=new QFormLayout;layout->addLayout(form);
    auto spin=[&](const char* label,int min,int max,int value){auto* box=new QSpinBox;box->setRange(min,max);box->setValue(value);form->addRow(label,box);return box;};
    auto* number=spin("Picture number (layer)",1,il::maxPictureSlots,slot);
    QSpinBox *asset=nullptr,*x=nullptr,*y=nullptr,*sx=nullptr,*sy=nullptr,*opacity=nullptr,*rotation=nullptr,*duration=nullptr;
    QComboBox *origin=nullptr,*tone=nullptr;QCheckBox* wait=nullptr;
    if(op==il::PictureOp::Show)asset=spin("Picture Library asset ID",1,999,p.asset);
    if(op==il::PictureOp::Show || op==il::PictureOp::Move){
        origin=new QComboBox;origin->addItems({"Upper Left","Center"});origin->setCurrentIndex(p.origin);form->addRow("Origin",origin);
        x=spin("X",-4096,4096,p.x);y=spin("Y",-4096,4096,p.y);
        sx=spin("Scale X (%)",0,500,p.scaleX);sy=spin("Scale Y (%)",0,500,p.scaleY);opacity=spin("Opacity",0,255,p.opacity);
    }
    if(op==il::PictureOp::Rotate)rotation=spin("Degrees / second",-720,720,p.rotation);
    if(op==il::PictureOp::Tint){tone=new QComboBox;tone->addItems({"Normal","Night","Sunset","Dim","Green"});tone->setCurrentIndex(p.tint);form->addRow("Tone",tone);}
    if(op==il::PictureOp::Move || op==il::PictureOp::Tint){
        duration=spin("Duration (ms)",0,60000,p.duration);wait=new QCheckBox("Wait for completion");wait->setChecked(p.wait!=0);form->addRow(wait);
    }
    auto* buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel);layout->addWidget(buttons);
    QObject::connect(buttons,&QDialogButtonBox::accepted,&dialog,&QDialog::accept);
    QObject::connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
    if(dialog.exec()!=QDialog::Accepted)return false;
    slot=number->value();if(asset)p.asset=asset->value();if(origin)p.origin=origin->currentIndex();
    if(x){p.x=x->value();p.y=y->value();p.scaleX=sx->value();p.scaleY=sy->value();p.opacity=opacity->value();}
    if(rotation)p.rotation=rotation->value();if(tone)p.tint=tone->currentIndex();if(duration){p.duration=duration->value();p.wait=wait->isChecked()?1:0;}
    return true;
}
bool editDialogue(QWidget* parent,il::EventCommand& c){
    QDialog dialog(parent);dialog.setWindowTitle("Show Text");dialog.resize(620,440);
    auto* layout=new QVBoxLayout(&dialog);auto* form=new QFormLayout;layout->addLayout(form);
    auto* speaker=new QLineEdit(str(c.dialogue.speaker));speaker->setMaxLength(64);form->addRow("Speaker",speaker);
    auto* portrait=new QSpinBox;portrait->setRange(0,999);portrait->setValue(c.dialogue.portrait);form->addRow("Picture Library portrait (0 = none)",portrait);
    auto* position=new QComboBox;position->addItems({"Top","Middle","Bottom"});position->setCurrentIndex(c.dialogue.position);form->addRow("Window Position",position);
    auto* background=new QComboBox;background->addItems({"Window","Dim","Transparent"});background->setCurrentIndex(c.dialogue.background);form->addRow("Background",background);
    auto* speed=new QSpinBox;speed->setRange(0,200);speed->setValue(c.dialogue.speed);speed->setSuffix(" ms");form->addRow("Time per character (0 = instant)",speed);
    auto* color=new QComboBox;color->addItems({"White","Yellow","Red","Blue","Green","Gray"});color->setCurrentIndex(c.dialogue.color);form->addRow("Text color",color);
    auto* message=new QPlainTextEdit(str(c.text));layout->addWidget(message,1);
    layout->addWidget(new QLabel("UTF-8: \\V[1] variable, \\C[1] color, \\I[0] icon. Long messages paginate automatically."));
    auto* buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel);layout->addWidget(buttons);
    QObject::connect(buttons,&QDialogButtonBox::accepted,&dialog,[&]{
        if(message->toPlainText().toUtf8().size()>1024||speaker->text().toUtf8().size()>128){QMessageBox::warning(&dialog,"Show Text","Message or speaker is too long.");return;}
        dialog.accept();
    });
    QObject::connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
    if(dialog.exec()!=QDialog::Accepted)return false;
    c.kind=il::CommandKind::Text;c.text=message->toPlainText().toUtf8().toStdString();
    c.dialogue={speaker->text().toUtf8().toStdString(),portrait->value(),position->currentIndex(),background->currentIndex(),speed->value(),color->currentIndex()};
    return true;
}
bool editVariableOptions(QWidget* parent,il::EventCommand& c){
    const bool compare=c.kind==il::CommandKind::IfCompare;
    const auto& v=c.variable;
    QDialog dialog(parent);dialog.setWindowTitle(compare?"Conditional Branch: Variable":"Control Variables");
    auto* layout=new QVBoxLayout(&dialog);auto* form=new QFormLayout;layout->addLayout(form);
    auto* first=new QSpinBox;first->setRange(1,il::maxGameValues);first->setValue(c.index);
    auto* last=new QSpinBox;last->setRange(1,il::maxGameValues);last->setValue(v.last?v.last:c.index);
    auto* op=new QComboBox;op->addItems(compare?QStringList{"Equal","Greater or equal","Less or equal","Greater","Less","Not equal"}:
        QStringList{"Set","Add","Subtract","Multiply","Divide","Modulo"});op->setCurrentIndex(v.operation);
    auto* source=new QComboBox;source->addItems({"Constant","Variable"});if(!compare)source->addItem("Random range");
    source->setCurrentIndex(static_cast<int>(v.source));
    auto* operand=new QSpinBox;auto* upper=new QSpinBox;
    operand->setRange(-il::maxGameNumber,il::maxGameNumber);operand->setValue(v.operand);
    upper->setRange(-il::maxGameNumber,il::maxGameNumber);upper->setValue(v.upper);
    form->addRow(compare?"Variable ID":"First variable ID",first);
    if(!compare)form->addRow("Last variable ID",last);else last->hide();
    form->addRow("Operation",op);form->addRow("Operand source",source);
    auto* operandLabel=new QLabel("Value");form->addRow(operandLabel,operand);
    auto* upperLabel=new QLabel("Maximum (inclusive)");form->addRow(upperLabel,upper);
    auto update=[&]{
        const bool variable=source->currentIndex()==1,random=source->currentIndex()==2;
        operand->setRange(variable?1:-il::maxGameNumber,variable?il::maxGameValues:il::maxGameNumber);
        operandLabel->setText(variable?"Source variable ID":random?"Minimum (inclusive)":"Value");
        upper->setEnabled(random);upperLabel->setEnabled(random);
        last->setMinimum(first->value());
    };
    QObject::connect(source,&QComboBox::currentIndexChanged,&dialog,[&](int){update();});
    QObject::connect(first,qOverload<int>(&QSpinBox::valueChanged),&dialog,[&](int){last->setMinimum(first->value());});
    update();
    auto* buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel);layout->addWidget(buttons);
    QObject::connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
    QObject::connect(buttons,&QDialogButtonBox::accepted,&dialog,[&]{
        if(source->currentIndex()==2&&operand->value()>upper->value()){
            QMessageBox::warning(&dialog,"Invalid random range","The minimum must not exceed the maximum.");return;
        }
        dialog.accept();
    });
    if(dialog.exec()!=QDialog::Accepted)return false;
    c.index=first->value();c.variable={op->currentIndex(),static_cast<il::OperandSource>(source->currentIndex()),
        operand->value(),source->currentIndex()==2?upper->value():0,compare||last->value()==first->value()?0:last->value()};
    return true;
}
bool editGameData(QWidget* parent,il::EventCommand& c){
    const bool compare=c.kind==il::CommandKind::IfGameData;
    const auto& q=c.gameData;const auto& v=c.variable;
    QDialog dialog(parent);dialog.setWindowTitle(compare?"Conditional Branch: Game Data":"Read Game Data");
    auto* layout=new QVBoxLayout(&dialog);auto* form=new QFormLayout;layout->addLayout(form);
    auto* kind=new QComboBox;kind->addItems(gameDataNames());kind->setCurrentIndex(static_cast<int>(q.kind));
    auto* id=new QSpinBox;id->setRange(1,il::maxGameValues);id->setValue(q.id);
    auto* detail=new QSpinBox;detail->setRange(1,il::maxGameValues);
    auto* parameter=new QComboBox;parameter->addItems({"Max HP","Max MP","Attack","Defense","Magic Attack","Magic Defense","Agility","Luck"});
    if(q.kind==il::GameDataKind::ActorParameter)parameter->setCurrentIndex(q.detail);
    else detail->setValue(q.detail);
    auto* equipped=new QCheckBox("Include equipped by active party");equipped->setChecked(q.includeEquipped);
    auto* dest=new QSpinBox;dest->setRange(1,il::maxGameValues);dest->setValue(c.index);
    auto* op=new QComboBox;op->addItems({"Equal","Greater or equal","Less or equal","Greater","Less","Not equal"});op->setCurrentIndex(v.operation);
    auto* source=new QComboBox;source->addItems({"Constant","Variable"});source->setCurrentIndex(static_cast<int>(v.source));
    auto* rhs=new QSpinBox;rhs->setRange(-il::maxGameNumber,il::maxGameNumber);rhs->setValue(v.operand);
    form->addRow("Game data",kind);auto* idLabel=new QLabel("Record ID");form->addRow(idLabel,id);
    auto* detailLabel=new QLabel("Second record ID");form->addRow(detailLabel,detail);
    form->addRow("Parameter",parameter);form->addRow(equipped);
    if(compare){form->addRow("Comparison",op);form->addRow("Compare with",source);form->addRow("Value / variable ID",rhs);}
    else{form->addRow("Destination variable",dest);op->hide();source->hide();rhs->hide();}
    auto update=[&]{
        const int k=kind->currentIndex();
        id->setEnabled(k!=0&&k!=4);idLabel->setText(k>=5?"Actor ID":"Record ID");
        detail->setEnabled(k>=10&&k<=12);
        detailLabel->setText(k==10?"State ID":k==11?"Weapon ID":k==12?"Armor ID":"Second record ID");
        parameter->setEnabled(k==13);equipped->setEnabled(k==2||k==3);
        const bool variable=source->currentIndex()==1;
        rhs->setRange(variable?1:-il::maxGameNumber,variable?il::maxGameValues:il::maxGameNumber);
    };
    QObject::connect(kind,&QComboBox::currentIndexChanged,&dialog,[&](int){update();});
    QObject::connect(source,&QComboBox::currentIndexChanged,&dialog,[&](int){update();});update();
    auto* buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel);layout->addWidget(buttons);
    QObject::connect(buttons,&QDialogButtonBox::accepted,&dialog,&QDialog::accept);
    QObject::connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
    if(dialog.exec()!=QDialog::Accepted)return false;
    c.gameData={static_cast<il::GameDataKind>(kind->currentIndex()),id->isEnabled()?id->value():0,
        parameter->isEnabled()?parameter->currentIndex():detail->isEnabled()?detail->value():0,
        equipped->isEnabled()&&equipped->isChecked()};
    c.index=compare?1:dest->value();
    if(compare)c.variable={op->currentIndex(),static_cast<il::OperandSource>(source->currentIndex()),rhs->value(),0,0};
    return true;
}
bool editCommand(QWidget* parent,il::EventCommand& c,const std::vector<il::MapInfo>& maps){
    QDialog dialog(parent);dialog.setWindowTitle("Event Command");
    auto* layout=new QVBoxLayout(&dialog);auto* form=new QFormLayout;layout->addLayout(form);
    auto* kind=new QComboBox;kind->addItems({"Show Text","Transfer Player","Control Switch","Set Variable","Add Variable","Self Switch A-D","IF Switch","IF Variable >=","ELSE","END","Wait (ms)","Show Choices","IF Variable =","Call Common Event","Run Lua Script","Battle Processing","Change Gold","Change Item","Change EXP","Shop Processing","Change Party Member","Change HP","Change MP","Recover All","Change State","Change Equipment","Change Weapon","Change Armor","Play / Stop BGM","Play / Stop BGS","Play / Stop ME","Play / Stop SE","Fade Out Screen","Fade In Screen","Flash Screen","Shake Screen","Tint Screen","Set Weather","Show Picture","Move Picture","Rotate Picture","Tint Picture","Erase Picture","Set Movement Route","Scroll Map","Return Camera","Show Balloon Icon","Show Animation","Change Player Followers","Gather Followers","Input Number","Name Input Processing","Select Item","Loop","Break Loop","Repeat Above","Exit Event Processing","Label","Jump to Label","Control Variables","Conditional Branch: Variable","Conditional Branch: Game Data","Read Game Data"});
    kind->setCurrentIndex(static_cast<int>(c.kind));
    auto* text=new QPlainTextEdit(str(c.text));
    auto* target=new QComboBox;for(const auto& map:maps)target->addItem(str(map.name),static_cast<quint32>(map.id));
    auto* tx=new QSpinBox;auto* ty=new QSpinBox;auto* index=new QSpinBox;auto* value=new QSpinBox;auto* extra=new QSpinBox;
    auto goods=c.goods;auto* goodsButton=new QPushButton("Edit Goods...");
    QObject::connect(goodsButton,&QPushButton::clicked,&dialog,[&]{editShopGoods(&dialog,goods);});
    index->setRange(1,il::maxGameValues);index->setValue(c.index);
    auto update=[&]{
        const int k=kind->currentIndex();goodsButton->setEnabled(k==19);text->setEnabled(k==0 || k==11 || k==14);
        text->setPlaceholderText(k==14?"game.set_variable(1, 42)":k==11?"2-4 options, one per line":"Message");target->setEnabled(k==1);tx->setEnabled(k==1);ty->setEnabled(k==1);
        index->setEnabled((k>=2 && k<=7)||k==11||k==12||k==13||k==15||k==17||k>=20);
        value->setEnabled((k>=2 && k<=7)||k==10||k==12||(k>=15&&k!=23));
        index->setRange((k>=21&&k<=24)||k>=28?0:1,k==5?4:il::maxGameValues);
        extra->setEnabled(k==15||k==21||k==25);extra->setRange(0,k==25?4:1);
        const bool boolean=k==2||k==5||k==6||k==19||k==20;
        value->setRange(boolean||k==18?0:(k==10||k==15)?1:k==17?-99:-il::maxGameNumber,boolean?1:k==10?60000:k==15?il::maxGameValues:k==17?99:il::maxGameNumber);
        if(k==24)value->setRange(-il::maxGameValues,il::maxGameValues);
        if(k==25)value->setRange(0,il::maxGameValues);
        if(k==26||k==27)value->setRange(-99,99);
        if(k>=28){value->setRange(0,100);}
        extra->setToolTip(k==15?"1 allows escape; 0 forbids":k==25?"0 weapon, 1 shield, 2 head, 3 body, 4 accessory":"1 permits knockout; 0 leaves at least 1 HP");
        index->setToolTip(k>=28?"Audio Library ID; 0 stops channel":k>=20&&k<=25?"Actor ID; 0 = active party for HP/MP/recovery/state":k==15?"Troop ID from Database":"Switch, variable or common event ID");
        value->setToolTip(k>=28?"Volume 0-100":k==20?"1 add, 0 remove":k==24?"Positive state ID adds; negative removes":k==25?"Equipment ID; 0 unequip":k==19?"0 = buy/sell, 1 = purchase only":k==15?"Result variable ID: 1 victory, 2 defeat, 3 escape, 0 error":"Command value");
        if(k>=32 && k<=37){
            index->setRange(0,k==32||k==33?0:k==34||k==37?3:k==35?32:4);
            value->setRange(0,k==37?100:60000);
            extra->setEnabled(k!=37);extra->setRange(0,1);
            index->setToolTip(k==34?"0 white, 1 red, 2 blue, 3 yellow":k==35?"Shake amplitude in pixels":k==36?"0 normal, 1 night, 2 sunset, 3 dim, 4 green":k==37?"0 none, 1 rain, 2 storm, 3 snow":"Unused");
            value->setToolTip(k==37?"Weather intensity 0-100":"Duration in milliseconds (0 immediate)");
            extra->setToolTip("1 waits for effect to finish; 0 continues immediately");
        }
        if(k>=38 && k<=42){index->setEnabled(false);value->setEnabled(false);extra->setEnabled(false);}
        if(k>=43){text->setEnabled(false);index->setEnabled(false);value->setEnabled(false);extra->setEnabled(false);}
        if(k==static_cast<int>(il::CommandKind::Label)||k==static_cast<int>(il::CommandKind::JumpLabel)){
            text->setEnabled(true);text->setPlaceholderText("Case-sensitive label name (1-64 UTF-8 bytes)");
        }
        if(k==48){value->setEnabled(true);value->setRange(0,1);value->setToolTip("0 hide, 1 show");}
        const auto id=target->currentData().toUInt();
        const auto it=std::find_if(maps.begin(),maps.end(),[&](const auto& map){return map.id==id;});
        tx->setRange(0,it==maps.end()?0:it->width-1);ty->setRange(0,it==maps.end()?0:it->height-1);
    };
    QObject::connect(kind,&QComboBox::currentIndexChanged,&dialog,[&](int){update();});
    QObject::connect(target,&QComboBox::currentIndexChanged,&dialog,[&](int){update();});
    if(c.target)target->setCurrentIndex(target->findData(static_cast<quint32>(c.target->map)));
    update();index->setValue(c.index);value->setValue(c.value);extra->setValue(c.extra);
    if(c.target){tx->setValue(c.target->cell.x);ty->setValue(c.target->cell.y);}
    form->addRow("Command",kind);form->addRow("Text",text);form->addRow("Map",target);form->addRow("X",tx);form->addRow("Y",ty);
    form->addRow("ID (troop for battle)",index);form->addRow("Value / result variable",value);form->addRow("Shop merchandise",goodsButton);form->addRow("Slot / allow KO / wait",extra);
    auto* buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel);layout->addWidget(buttons);
    QObject::connect(buttons,&QDialogButtonBox::accepted,&dialog,&QDialog::accept);
    QObject::connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
    if(dialog.exec()!=QDialog::Accepted)return false;
    if(kind->currentIndex()>=static_cast<int>(il::CommandKind::IfGameData)){
        il::EventCommand next;next.kind=static_cast<il::CommandKind>(kind->currentIndex());
        if(c.kind==next.kind)next=c;
        else next.variable={1,il::OperandSource::Constant,1,0,0};
        if(!editGameData(parent,next))return false;
        c=std::move(next);return true;
    }
    if(kind->currentIndex()>=static_cast<int>(il::CommandKind::ControlVariables)){
        il::EventCommand next;next.kind=static_cast<il::CommandKind>(kind->currentIndex());
        if(c.kind==next.kind)next=c;
        if(!editVariableOptions(parent,next))return false;
        c=std::move(next);return true;
    }
    if(kind->currentIndex()>=static_cast<int>(il::CommandKind::Loop)){
        il::EventCommand next;next.kind=static_cast<il::CommandKind>(kind->currentIndex());
        if(next.kind==il::CommandKind::Label||next.kind==il::CommandKind::JumpLabel){
            const auto name=text->toPlainText();
            next.text=name.toUtf8().toStdString();
            if(name.trimmed().isEmpty()||next.text.size()>64||
                std::any_of(next.text.begin(),next.text.end(),[](unsigned char ch){return ch<32||ch==127;})){
                QMessageBox::warning(parent,"Invalid label","Enter a single label name of 1-64 UTF-8 bytes.");return false;
            }
        }
        c=std::move(next);return true;
    }
    if(kind->currentIndex()>=50){
        il::EventCommand next;next.kind=static_cast<il::CommandKind>(kind->currentIndex());next.index=1;next.value=next.kind==il::CommandKind::NameInput?12:3;
        if(c.kind==next.kind)next=c;
        QDialog input(parent);input.setWindowTitle(commandLabel(next));auto* vertical=new QVBoxLayout(&input);auto* form=new QFormLayout;vertical->addLayout(form);
        auto* destination=new QSpinBox;destination->setRange(1,999);destination->setValue(next.index);form->addRow(next.kind==il::CommandKind::NameInput?"Actor ID":"Variable ID",destination);
        auto* limit=new QSpinBox;limit->setRange(1,next.kind==il::CommandKind::NameInput?32:9);limit->setValue(next.value);
        if(next.kind!=il::CommandKind::SelectItem)form->addRow(next.kind==il::CommandKind::NameInput?"Maximum characters":"Digits",limit);
        else{limit->hide();form->addRow(new QLabel("Select an owned item; cancel stores 0. The selected item is not consumed."));}
        auto* buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel);vertical->addWidget(buttons);
        QObject::connect(buttons,&QDialogButtonBox::accepted,&input,&QDialog::accept);QObject::connect(buttons,&QDialogButtonBox::rejected,&input,&QDialog::reject);
        if(input.exec()!=QDialog::Accepted)return false;next.index=destination->value();next.value=next.kind==il::CommandKind::SelectItem?0:limit->value();c=std::move(next);return true;
    }
    if(kind->currentIndex()==0){
        il::EventCommand next;if(c.kind==il::CommandKind::Text)next=c;
        next.text=text->toPlainText().toUtf8().toStdString();
        if(!editDialogue(parent,next))return false;c=std::move(next);return true;
    }
    if(kind->currentIndex()>=44 && kind->currentIndex()<=47){
        il::EventCommand next;next.kind=static_cast<il::CommandKind>(kind->currentIndex());next.index=0;next.value=1;
        if(c.kind==next.kind)next=c;
        if(!editMapVisual(parent,next))return false;c=std::move(next);return true;
    }
    if(kind->currentIndex()==43){
        il::EventCommand next;if(c.kind==il::CommandKind::SetMoveRoute)next=c;
        else{next.kind=il::CommandKind::SetMoveRoute;next.index=0;next.value=160;}
        if(!editForcedRoute(parent,next))return false;c=std::move(next);return true;
    }
    if(kind->currentIndex()>=38 && kind->currentIndex()<=42){
        il::EventCommand next;next.kind=static_cast<il::CommandKind>(kind->currentIndex());
        next.index=c.kind>=il::CommandKind::ShowPicture?c.index:1;
        if(c.kind==next.kind)next.picture=c.picture;
        if(!editPictureOptions(parent,static_cast<il::PictureOp>(kind->currentIndex()-38),next.index,next.picture))return false;
        c=std::move(next);return true;
    }
    c={};c.kind=static_cast<il::CommandKind>(kind->currentIndex());c.index=index->value();c.value=value->value();c.extra=extra->isEnabled()?extra->value():0;
    if(c.kind==il::CommandKind::Text || c.kind==il::CommandKind::Choice || c.kind==il::CommandKind::Script || c.kind==il::CommandKind::SetMoveRoute)c.text=text->toPlainText().toUtf8().toStdString();
    if(c.kind==il::CommandKind::Shop)c.goods=std::move(goods);
    if(c.kind==il::CommandKind::Transfer)c.target=il::PlayerStart{target->currentData().toUInt(),{tx->value(),ty->value()}};
    return true;
}
bool editPage(QWidget* parent,il::EventPage& page,const std::vector<il::MapInfo>& maps){
    auto staged=page;
    QDialog dialog(parent);dialog.setWindowTitle("Event Page");dialog.resize(680,720);
    auto* layout=new QVBoxLayout(&dialog);auto* form=new QFormLayout;layout->addLayout(form);
    auto* trigger=new QComboBox;trigger->addItems({"Action Button","Player Touch","Autorun","Parallel"});trigger->setCurrentIndex(static_cast<int>(page.trigger));
    auto* solid=new QCheckBox("Block movement");solid->setChecked(page.solid);
    auto* local=new QComboBox;local->addItems({"None","A","B","C","D"});local->setCurrentIndex(page.selfSwitch);
    auto* sw=new QSpinBox;auto* var=new QSpinBox;auto* minimum=new QSpinBox;
    sw->setRange(0,il::maxGameValues);var->setRange(0,il::maxGameValues);minimum->setRange(-il::maxGameNumber,il::maxGameNumber);
    sw->setValue(page.switchId);var->setValue(page.variableId);minimum->setValue(page.variableMin);
    form->addRow("Trigger",trigger);form->addRow("Collision",solid);form->addRow("Switch ON (0=none)",sw);
    form->addRow("Self Switch ON",local);form->addRow("Variable ID (0=none)",var);form->addRow("Variable >= ",minimum);
    auto* movement=new QComboBox;movement->addItems({"Fixed / Custom Route","Random","Approach Player"});
    movement->setCurrentIndex(static_cast<int>(page.movement));
    form->addRow("Movement type",movement);
    auto* spriteRow=new QHBoxLayout;auto* preview=new QLabel;preview->setFixedSize(48,48);
    auto* import=new QPushButton("Import NPC PNG");auto* clear=new QPushButton("Clear");
    auto* generate=new QPushButton("Generate...");
    spriteRow->addWidget(preview);spriteRow->addWidget(import);spriteRow->addWidget(generate);spriteRow->addWidget(clear);
    auto* spriteWidget=new QWidget;spriteWidget->setLayout(spriteRow);form->addRow("Graphic (3 x 4)",spriteWidget);
    auto updateSprite=[&]{
        if(staged.spritePng.empty()){preview->clear();preview->setText("None");return;}
        const auto image=QImage::fromData(reinterpret_cast<const uchar*>(staged.spritePng.data()),static_cast<qsizetype>(staged.spritePng.size()),"PNG");
        if(image.isNull()){preview->setText("Invalid");return;}
        preview->setPixmap(QPixmap::fromImage(image.copy(image.width()/3,0,image.width()/3,image.height()/4)).scaled(48,48,Qt::KeepAspectRatio,Qt::FastTransformation));
    };
    QObject::connect(import,&QPushButton::clicked,&dialog,[&]{
        const auto path=QFileDialog::getOpenFileName(&dialog,"NPC graphic",{},"PNG (*.png)");if(path.isEmpty())return;
        try{
            QFile file(path);
            if(!file.open(QIODevice::ReadOnly)||file.size()>static_cast<qint64>(il::maxNpcSpriteBytes))throw std::invalid_argument("Cannot read PNG or file too large");
            const auto bytes=file.read(static_cast<qint64>(il::maxNpcSpriteBytes)+1);
            if(!file.atEnd() || file.error()!=QFileDevice::NoError)throw std::invalid_argument("Cannot read full PNG");
            std::string png(bytes.constData(),static_cast<std::size_t>(bytes.size()));
            const auto size=il::characterSheetSize(png);
            const auto image=QImage::fromData(bytes,"PNG");
            if(image.isNull()||image.width()!=size.width||image.height()!=size.height)throw std::invalid_argument("Invalid PNG");
            staged.spritePng=std::move(png);updateSprite();
        }catch(const std::exception& ex){QMessageBox::warning(&dialog,"NPC graphic",QString::fromUtf8(ex.what()));}
    });
    QObject::connect(generate,&QPushButton::clicked,&dialog,[&]{if(il::character::edit(&dialog,staged.spritePng))updateSprite();});
    QObject::connect(clear,&QPushButton::clicked,&dialog,[&]{staged.spritePng.clear();updateSprite();});
    updateSprite();
    auto* route=new QLineEdit(str(page.route));route->setReadOnly(true);route->setMaxLength(128);
    auto* routeButton=new QPushButton("Edit Route...");auto* routeWidget=new QWidget;auto* routeLayout=new QHBoxLayout(routeWidget);routeLayout->setContentsMargins(0,0,0,0);
    routeLayout->addWidget(route,1);routeLayout->addWidget(routeButton);
    QObject::connect(routeButton,&QPushButton::clicked,&dialog,[&]{
        auto steps=route->text().toUtf8().toStdString();if(editRouteSteps(&dialog,steps,false))route->setText(str(steps));
    });
    auto* interval=new QSpinBox;interval->setRange(160,60000);interval->setValue(page.routeInterval);
    auto* repeat=new QCheckBox("Repeat");repeat->setChecked(page.repeatRoute);
    auto* skip=new QCheckBox("Skip blocked step");skip->setChecked(page.skipBlocked);
    form->addRow("Movement route",routeWidget);form->addRow("Interval (ms)",interval);
    form->addRow("Route repeat",repeat);form->addRow("Obstacles",skip);
    auto* list=new QListWidget;layout->addWidget(list,1);
    auto* row=new QHBoxLayout;layout->addLayout(row);
    auto* add=new QPushButton("Add");auto* edit=new QPushButton("Edit");auto* remove=new QPushButton("Delete");
    auto* up=new QPushButton("Up");auto* down=new QPushButton("Down");
    for(auto* button:{add,edit,remove,up,down})row->addWidget(button);
    auto rebuild=[&](int selected){list->clear();for(const auto& c:staged.commands)list->addItem(commandLabel(c));if(selected>=0 && selected<list->count())list->setCurrentRow(selected);};
    QObject::connect(add,&QPushButton::clicked,&dialog,[&]{
        if(staged.commands.size()>=il::maxEventCommands)return;
        il::EventCommand c;if(editCommand(&dialog,c,maps)){staged.commands.push_back(std::move(c));rebuild(static_cast<int>(staged.commands.size()-1));}});
    QObject::connect(edit,&QPushButton::clicked,&dialog,[&]{const int i=list->currentRow();if(i>=0 && editCommand(&dialog,staged.commands[i],maps))rebuild(i);});
    QObject::connect(remove,&QPushButton::clicked,&dialog,[&]{const int i=list->currentRow();if(i>=0){staged.commands.erase(staged.commands.begin()+i);rebuild(i);}});
    auto move=[&](int delta){const int i=list->currentRow(),j=i+delta;if(i>=0 && j>=0 && j<list->count()){std::swap(staged.commands[i],staged.commands[j]);rebuild(j);}};
    QObject::connect(up,&QPushButton::clicked,&dialog,[&]{move(-1);});
    QObject::connect(down,&QPushButton::clicked,&dialog,[&]{move(1);});
    auto* buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel);layout->addWidget(buttons);
    QObject::connect(buttons,&QDialogButtonBox::accepted,&dialog,&QDialog::accept);
    QObject::connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
    rebuild(0);if(dialog.exec()!=QDialog::Accepted)return false;
    staged.trigger=static_cast<il::EventTrigger>(trigger->currentIndex());staged.solid=solid->isChecked();
    staged.movement=static_cast<il::NpcMovement>(movement->currentIndex());
    staged.route=route->text().trimmed().toUpper().toUtf8().toStdString();
    staged.routeInterval=interval->value();staged.repeatRoute=repeat->isChecked();staged.skipBlocked=skip->isChecked();
    staged.selfSwitch=local->currentIndex();staged.switchId=sw->value();staged.variableId=var->value();staged.variableMin=minimum->value();
    page=std::move(staged);return true;
}
bool configure(QWidget* parent,il::MapEvent& event,const std::vector<il::MapInfo>& maps){
    const auto source=std::find_if(maps.begin(),maps.end(),[&](const auto& m){return m.id==event.map;});
    if(source==maps.end())return false;
    auto pages=event.pages;if(pages.empty())pages.push_back(il::legacyPage(event));
    QDialog dialog(parent);dialog.setWindowTitle("Event Properties");dialog.resize(600,440);
    auto* layout=new QVBoxLayout(&dialog);auto* form=new QFormLayout;layout->addLayout(form);
    auto* name=new QLineEdit(str(event.name));name->setMaxLength(128);
    auto* x=new QSpinBox;auto* y=new QSpinBox;
    x->setRange(0,source->width-1);y->setRange(0,source->height-1);x->setValue(event.cell.x);y->setValue(event.cell.y);
    form->addRow("Name",name);form->addRow("X",x);form->addRow("Y",y);
    layout->addWidget(new QLabel("Pages (last matching page wins)"));
    auto* list=new QListWidget;layout->addWidget(list,1);
    auto* row=new QHBoxLayout;layout->addLayout(row);
    auto* add=new QPushButton("New Page");auto* edit=new QPushButton("Edit Page");auto* remove=new QPushButton("Delete Page");
    auto* up=new QPushButton("Up");auto* down=new QPushButton("Down");
    for(auto* button:{add,edit,remove,up,down})row->addWidget(button);
    auto rebuild=[&](int selected){list->clear();for(std::size_t i=0;i<pages.size();++i){
        const auto& p=pages[i];list->addItem(QStringLiteral("Page %1 | Switch %2 | Variable %3 >= %4 | %5 commands")
            .arg(static_cast<int>(i+1)).arg(p.switchId).arg(p.variableId).arg(p.variableMin).arg(static_cast<int>(p.commands.size())));
        }if(selected>=0 && selected<list->count())list->setCurrentRow(selected);};
    QObject::connect(add,&QPushButton::clicked,&dialog,[&]{
        if(pages.size()>=il::maxEventPages)return;
        il::EventPage p;if(editPage(&dialog,p,maps)){pages.push_back(std::move(p));rebuild(static_cast<int>(pages.size()-1));}});
    QObject::connect(edit,&QPushButton::clicked,&dialog,[&]{const int i=list->currentRow();if(i>=0 && editPage(&dialog,pages[i],maps))rebuild(i);});
    QObject::connect(remove,&QPushButton::clicked,&dialog,[&]{const int i=list->currentRow();if(i>=0 && pages.size()>1){pages.erase(pages.begin()+i);rebuild(std::min(i,static_cast<int>(pages.size()-1)));}});
    auto move=[&](int delta){const int i=list->currentRow(),j=i+delta;if(i>=0 && j>=0 && j<list->count()){std::swap(pages[i],pages[j]);rebuild(j);}};
    QObject::connect(up,&QPushButton::clicked,&dialog,[&]{move(-1);});
    QObject::connect(down,&QPushButton::clicked,&dialog,[&]{move(1);});
    auto* buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel);layout->addWidget(buttons);
    QObject::connect(buttons,&QDialogButtonBox::accepted,&dialog,&QDialog::accept);
    QObject::connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
    rebuild(0);if(dialog.exec()!=QDialog::Accepted)return false;
    event.name=name->text().trimmed().toUtf8().toStdString();event.cell={x->value(),y->value()};
    event.pages=std::move(pages);event.message.clear();event.transfer.reset();
    return true;
}
}
bool editMapEvents(QWidget* parent,std::vector<il::MapEvent>& events,const std::vector<il::MapInfo>& maps,il::MapId selectedMap,const il::CommonEvents& common){
    auto staged=events;bool changed=false;
    QDialog dialog(parent);dialog.setWindowTitle("Map Events");dialog.resize(540,400);
    auto* layout=new QVBoxLayout(&dialog);auto* list=new QListWidget;layout->addWidget(list);
    auto* row=new QHBoxLayout;layout->addLayout(row);
    auto* add=new QPushButton("New");auto* edit=new QPushButton("Edit");auto* remove=new QPushButton("Delete");
    row->addWidget(add);row->addWidget(edit);row->addWidget(remove);
    auto rebuild=[&]{list->clear();for(const auto& e:staged)if(e.map==selectedMap){
        auto* item=new QListWidgetItem(QStringLiteral("%1 (%2, %3)").arg(str(e.name)).arg(e.cell.x).arg(e.cell.y),list);
        item->setData(Qt::UserRole,static_cast<quint32>(e.id));}};
    auto selected=[&]()->il::EventId{return list->currentItem()?list->currentItem()->data(Qt::UserRole).toUInt():0;};
    auto commit=[&](std::vector<il::MapEvent> next){try{il::validateEvents(next,maps,common);staged=std::move(next);changed=true;rebuild();}
        catch(const std::exception& e){QMessageBox::warning(&dialog,"Event",QString::fromUtf8(e.what()));}};
    QObject::connect(add,&QPushButton::clicked,&dialog,[&]{
        il::EventId id=0;for(const auto& e:staged)id=std::max(id,e.id);
        if(id==std::numeric_limits<il::EventId>::max()){QMessageBox::warning(&dialog,"Event","ID limit reached");return;}
        il::MapEvent e{id+1,selectedMap,{0,0},"EV"+std::to_string(id+1)};
        if(configure(&dialog,e,maps)){auto next=staged;next.push_back(std::move(e));commit(std::move(next));}});
    QObject::connect(edit,&QPushButton::clicked,&dialog,[&]{
        const auto id=selected();auto next=staged;auto it=std::find_if(next.begin(),next.end(),[&](const auto& e){return e.id==id;});
        if(it!=next.end() && configure(&dialog,*it,maps))commit(std::move(next));});
    QObject::connect(remove,&QPushButton::clicked,&dialog,[&]{
        const auto id=selected();if(!id)return;
        if(QMessageBox::question(&dialog,"Delete event","Delete this event?",QMessageBox::Yes|QMessageBox::No,QMessageBox::No)!=QMessageBox::Yes)return;
        auto next=staged;next.erase(std::remove_if(next.begin(),next.end(),[&](const auto& e){return e.id==id;}),next.end());commit(std::move(next));});
    auto* buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel);layout->addWidget(buttons);
    QObject::connect(buttons,&QDialogButtonBox::accepted,&dialog,&QDialog::accept);
    QObject::connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
    rebuild();if(dialog.exec()!=QDialog::Accepted || !changed)return false;
    events=std::move(staged);return true;
}

bool editCommonEvents(QWidget* parent,il::CommonEvents& common,const std::vector<il::MapEvent>& events,const std::vector<il::MapInfo>& maps){
    auto staged=common;bool changed=false;
    QDialog dialog(parent);dialog.setWindowTitle("Common Events");dialog.resize(620,450);
    auto* layout=new QVBoxLayout(&dialog);auto* list=new QListWidget;layout->addWidget(list,1);
    auto* row=new QHBoxLayout;layout->addLayout(row);
    auto* add=new QPushButton("New");auto* edit=new QPushButton("Edit");auto* remove=new QPushButton("Delete");
    for(auto* button:{add,edit,remove})row->addWidget(button);
    auto rebuild=[&]{list->clear();for(const auto& event:staged)list->addItem(QStringLiteral("%1: %2 (%3 commands)").arg(event.id).arg(str(event.name)).arg(static_cast<int>(event.commands.size())));};
    auto configure=[&](il::CommonEvent& event){
        QDialog form(&dialog);form.setWindowTitle("Common Event");
        auto* box=new QVBoxLayout(&form);auto* name=new QLineEdit(str(event.name));name->setMaxLength(128);
        box->addWidget(new QLabel(QStringLiteral("Common Event %1").arg(event.id)));box->addWidget(name);
        auto* cmds=new QListWidget;box->addWidget(cmds);
        auto* controls=new QHBoxLayout;box->addLayout(controls);
        auto* insert=new QPushButton("Add");auto* change=new QPushButton("Edit");auto* del=new QPushButton("Delete");
        auto* up=new QPushButton("Up");auto* down=new QPushButton("Down");
        for(auto* button:{insert,change,del,up,down})controls->addWidget(button);
        auto commands=event.commands;
        auto refresh=[&](int i){cmds->clear();for(const auto& c:commands)cmds->addItem(commandLabel(c));if(i>=0 && i<cmds->count())cmds->setCurrentRow(i);};
        QObject::connect(insert,&QPushButton::clicked,&form,[&]{if(commands.size()>=il::maxEventCommands)return;il::EventCommand c;if(editCommand(&form,c,maps)){commands.push_back(std::move(c));refresh(static_cast<int>(commands.size()-1));}});
        QObject::connect(change,&QPushButton::clicked,&form,[&]{int i=cmds->currentRow();if(i>=0 && editCommand(&form,commands[i],maps))refresh(i);});
        QObject::connect(del,&QPushButton::clicked,&form,[&]{int i=cmds->currentRow();if(i>=0){commands.erase(commands.begin()+i);refresh(i);}});
        auto move=[&](int delta){int i=cmds->currentRow(),j=i+delta;if(i>=0 && j>=0 && j<cmds->count()){std::swap(commands[i],commands[j]);refresh(j);}};
        QObject::connect(up,&QPushButton::clicked,&form,[&]{move(-1);});
        QObject::connect(down,&QPushButton::clicked,&form,[&]{move(1);});
        auto* buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel);box->addWidget(buttons);
        QObject::connect(buttons,&QDialogButtonBox::accepted,&form,&QDialog::accept);
        QObject::connect(buttons,&QDialogButtonBox::rejected,&form,&QDialog::reject);
        refresh(0);if(form.exec()!=QDialog::Accepted)return false;
        event.name=name->text().trimmed().toUtf8().toStdString();event.commands=std::move(commands);return true;
    };
    QObject::connect(add,&QPushButton::clicked,&dialog,[&]{
        if(staged.size()>=il::maxCommonEvents)return;
        int id=1;while(id<=il::maxGameValues && std::any_of(staged.begin(),staged.end(),[&](const auto& e){return e.id==id;}))++id;
        if(id>il::maxGameValues)return;
        il::CommonEvent event{id,"Common "+std::to_string(id)};
        if(configure(event)){staged.push_back(std::move(event));changed=true;rebuild();}
    });
    QObject::connect(edit,&QPushButton::clicked,&dialog,[&]{int i=list->currentRow();if(i>=0 && configure(staged[i])){changed=true;rebuild();}});
    QObject::connect(remove,&QPushButton::clicked,&dialog,[&]{int i=list->currentRow();if(i>=0 && QMessageBox::question(&dialog,"Delete","Delete common event?",QMessageBox::Yes|QMessageBox::No,QMessageBox::No)==QMessageBox::Yes){
        staged.erase(staged.begin()+i);changed=true;rebuild();}});
    auto* buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel);layout->addWidget(buttons);
    QObject::connect(buttons,&QDialogButtonBox::accepted,&dialog,[&]{
        try{il::validateEvents(events,maps,staged);dialog.accept();}
        catch(const std::exception& error){QMessageBox::warning(&dialog,"Common Events",QString::fromUtf8(error.what()));}
    });
    QObject::connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
    rebuild();if(dialog.exec()!=QDialog::Accepted || !changed)return false;
    common=std::move(staged);return true;
}

#include "database_dialog.hpp"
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
    if(!acceptDialog(dialog,layout))return false;
    a.name=utf8(name->text().trimmed());a.nickname=utf8(nick->text());a.profile=utf8(profile->toPlainText());
    a.classId=klass->currentData().toUInt();a.initialLevel=level->value();a.maxLevel=max->value();return true;
}
bool editClass(QWidget* parent,il::ClassRecord& c){
    QDialog dialog(parent);dialog.setWindowTitle("Class");dialog.resize(530,420);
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
    if(!acceptDialog(dialog,layout))return false;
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
bool editDatabase(QWidget* parent,il::Database& database){
    auto staged=database;bool changed=false;
    QDialog dialog(parent);dialog.setWindowTitle("Database");dialog.resize(860,600);
    auto* layout=new QVBoxLayout(&dialog);auto* tabs=new QTabWidget;layout->addWidget(tabs,1);
    tabs->addTab(makeTable(dialog,staged,&il::Database::actors,editActor,changed,"Actor"),"Actors");
    tabs->addTab(makeTable(dialog,staged,&il::Database::classes,[](QWidget* p,il::ClassRecord& c,const il::Database&){return editClass(p,c);},changed,"Class"),"Classes");
    tabs->addTab(makeTable(dialog,staged,&il::Database::items,[](QWidget* p,il::ItemRecord& i,const il::Database&){return editItem(p,i);},changed,"Item"),"Items");
    if(!acceptDialog(dialog,layout) || !changed)return false;
    database=std::move(staged);return true;
}

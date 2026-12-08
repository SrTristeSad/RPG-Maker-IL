#include "event_dialog.hpp"
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QVBoxLayout>
#include <QHBoxLayout>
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
namespace {
QString str(const std::string& s){return QString::fromUtf8(s.data(),static_cast<qsizetype>(s.size()));}
bool configure(QWidget* parent,il::MapEvent& event,const std::vector<il::MapInfo>& maps){
    const auto source=std::find_if(maps.begin(),maps.end(),[&](const auto& m){return m.id==event.map;});
    if(source==maps.end())return false;
    QDialog dialog(parent);dialog.setWindowTitle("Event Properties");dialog.resize(520,460);
    auto* layout=new QVBoxLayout(&dialog);auto* form=new QFormLayout;layout->addLayout(form);
    auto* name=new QLineEdit(str(event.name));name->setMaxLength(128);
    auto* x=new QSpinBox;auto* y=new QSpinBox;
    x->setRange(0,source->width-1);y->setRange(0,source->height-1);x->setValue(event.cell.x);y->setValue(event.cell.y);
    auto* trigger=new QComboBox;trigger->addItems({"Action Button","Player Touch"});trigger->setCurrentIndex(static_cast<int>(event.trigger));
    auto* solid=new QCheckBox("Block movement");solid->setChecked(event.solid);
    auto* message=new QPlainTextEdit(str(event.message));message->setPlaceholderText("Message before transfer (optional)");
    auto* target=new QComboBox;target->addItem("(No transfer)",0u);
    for(const auto& map:maps)target->addItem(str(map.name),static_cast<quint32>(map.id));
    auto* tx=new QSpinBox;auto* ty=new QSpinBox;
    auto updateTarget=[&]{
        const auto id=target->currentData().toUInt();
        const auto it=std::find_if(maps.begin(),maps.end(),[&](const auto& m){return m.id==id;});
        const bool found=it!=maps.end();tx->setEnabled(found);ty->setEnabled(found);
        tx->setRange(0,found?it->width-1:0);ty->setRange(0,found?it->height-1:0);
    };
    QObject::connect(target,&QComboBox::currentIndexChanged,&dialog,[&](int){updateTarget();});
    if(event.transfer){target->setCurrentIndex(target->findData(static_cast<quint32>(event.transfer->map)));updateTarget();tx->setValue(event.transfer->cell.x);ty->setValue(event.transfer->cell.y);}else updateTarget();
    form->addRow("Name",name);form->addRow("X",x);form->addRow("Y",y);form->addRow("Trigger",trigger);
    form->addRow("Collision",solid);form->addRow("Show Text",message);form->addRow("Transfer Map",target);
    form->addRow("Destination X",tx);form->addRow("Destination Y",ty);
    auto* buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel);layout->addWidget(buttons);
    QObject::connect(buttons,&QDialogButtonBox::accepted,&dialog,&QDialog::accept);
    QObject::connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
    if(dialog.exec()!=QDialog::Accepted)return false;
    event.name=name->text().trimmed().toUtf8().toStdString();event.cell={x->value(),y->value()};
    event.trigger=static_cast<il::EventTrigger>(trigger->currentIndex());event.solid=solid->isChecked();
    event.message=message->toPlainText().toUtf8().toStdString();event.transfer.reset();
    if(const auto id=target->currentData().toUInt())event.transfer=il::PlayerStart{id,{tx->value(),ty->value()}};
    return true;
}
}
bool editMapEvents(QWidget* parent,std::vector<il::MapEvent>& events,const std::vector<il::MapInfo>& maps,il::MapId selectedMap){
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
    auto commit=[&](std::vector<il::MapEvent> next){try{il::validateEvents(next,maps);staged=std::move(next);changed=true;rebuild();}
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

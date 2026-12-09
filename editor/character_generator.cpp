#include "character_generator.hpp"
#include "player.hpp"
#include <QBuffer>
#include <QByteArray>
#include <QColorDialog>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QMessageBox>
#include <QPainter>
#include <QPixmap>
#include <QPushButton>
#include <QRandomGenerator>
#include <QSaveFile>
#include <QStringList>
#include <QTimer>
#include <QVBoxLayout>
#include <algorithm>
#include <array>
#include <stdexcept>
namespace il::character {
namespace {
constexpr auto recipeKey="IL.CharacterDesign";
bool valid(const Design& d){
    return d.body>=0&&d.body<3&&d.hair>=0&&d.hair<5&&d.outfit>=0&&d.outfit<4&&d.accessory>=0&&d.accessory<4&&
        d.skin.isValid()&&d.hairColor.isValid()&&d.eyes.isValid()&&d.clothes.isValid();
}
QString recipe(const Design& d){
    return QStringList{"1",QString::number(d.body),QString::number(d.hair),QString::number(d.outfit),QString::number(d.accessory),
        d.skin.name(),d.hairColor.name(),d.eyes.name(),d.clothes.name()}.join(';');
}
void block(QPainter& p,int x,int y,int w,int h,const QColor& c){p.fillRect(x,y,w,h,c);}
void outlined(QPainter& p,int x,int y,int w,int h,const QColor& c){
    block(p,x,y,w,h,QColor("#322a35"));
    if(w>2&&h>2)block(p,x+1,y+1,w-2,h-2,c);
}
void frame(QPainter& p,const Design& d,int direction,int column){
    const QColor outline("#322a35"),skin=d.skin,skinShade=skin.darker(120),
        hair=d.hairColor,hairShade=hair.darker(145),cloth=d.clothes,shade=cloth.darker(145),light=cloth.lighter(128);
    const bool back=direction==3,side=direction==1||direction==2;
    // Build left-facing art and mirror it for right-facing. All other layers keep integer pixel alignment.
    if(direction==2){p.translate(frameWidth,0);p.scale(-1,1);}
    const int step=column-1,bob=step?1:0;
    const int torso=d.body==1?12:d.body==2?16:14;
    const int tx=(frameWidth-torso)/2;
    const int hx=side?8:6,hw=side?16:20,hy=3+bob;
    // Rear hair, below head and behind torso.
    if(d.hair==3){outlined(p,hx,hy+9,hw,22,hairShade);block(p,hx+2,hy+13,hw-4,15,hair);}
    if(d.hair==4){outlined(p,back?22:side?21:23,hy+7,6,19,hairShade);}
    // Feet and legs. Opposing swing for both sides; no motion in the standing frame.
    const int leftFoot=side?12-step*3:10,rightFoot=side?16+step*3:17;
    const int leftY=side?38:37+(step==1?2:0),rightY=side?38:37+(step==-1?2:0);
    const QColor pants=d.outfit==2?cloth.darker(170):QColor("#46516b");
    outlined(p,leftFoot,leftY,6,8,pants);outlined(p,rightFoot,rightY,6,8,pants);
    block(p,leftFoot,leftY+6,6,2,outline);block(p,rightFoot,rightY+6,6,2,outline);
    // Far arm, torso, near arm and clothing details.
    const int armOffset=side?step*2:step;
    outlined(p,tx-4,25+bob+armOffset,5,11,cloth);
    block(p,tx-3,32+bob+armOffset,3,3,skin);
    outlined(p,tx,23+bob,torso,16,cloth);
    block(p,tx+2,25+bob,torso-4,3,light);
    block(p,tx+1,35+bob,torso-2,3,shade);
    if(d.outfit==1){ // coat
        block(p,tx+1,35+bob,torso-2,6,cloth);block(p,15,26+bob,2,14,shade);
        if(!back)block(p,16,29+bob,1,2,QColor("#ebd197"));
    }else if(d.outfit==2){ // tunic
        block(p,tx,34+bob,torso,3,outline);block(p,15,34+bob,3,2,QColor("#e2b45e"));
    }else if(d.outfit==3){ // armor
        block(p,tx+1,25+bob,torso-2,9,QColor("#9daab6"));
        block(p,tx+3,26+bob,torso-6,3,QColor("#cdd7de"));
        block(p,tx+1,32+bob,torso-2,2,QColor("#647587"));
    }
    outlined(p,tx+torso-1,25+bob-armOffset,5,11,cloth);
    block(p,tx+torso,32+bob-armOffset,3,3,skin);
    // Head with clipped corners, ear, and shaded face.
    block(p,hx+2,hy,hw-4,2,outline);
    block(p,hx,hy+2,hw,17,outline);
    block(p,hx+2,hy+19,hw-4,2,outline);
    block(p,hx+1,hy+2,hw-2,17,skin);
    block(p,hx+3,hy+19,hw-6,1,skinShade);
    block(p,hx+hw-3,hy+5,2,13,skinShade);
    if(side){block(p,hx-1,hy+11,2,4,outline);block(p,hx,hy+11,2,3,skin);}
    if(!back){
        const int eyeX=side?hx+3:hx+4;
        block(p,eyeX,hy+11,3,3,outline);block(p,eyeX,hy+11,2,2,d.eyes);
        block(p,eyeX,hy+11,1,1,Qt::white);
        if(!side){block(p,hx+hw-7,hy+11,3,3,outline);block(p,hx+hw-7,hy+11,2,2,d.eyes);block(p,hx+hw-7,hy+11,1,1,Qt::white);}
        block(p,side?hx+2:hx+hw/2-1,hy+16,side?2:3,1,skinShade.darker(125));
    }
    // Hair is an independent layer; 0 is shaved.
    if(d.hair!=0){
        block(p,hx,hy+2,hw,back?17:7,hairShade);
        block(p,hx+2,hy,hw-4,5,hair);
        block(p,hx+2,hy+2,hw-4,2,hair.lighter(127));
        if(back){block(p,hx+2,hy+5,hw-4,11,hair);block(p,hx+3,hy+5,2,9,hairShade);}
        else{
            block(p,hx+1,hy+5,3,6,hair);
            if(d.hair==2){block(p,hx+4,hy+4,4,7,hair);block(p,hx+8,hy+5,3,4,hair);}
            if(d.hair==3||d.hair==4)block(p,hx+hw-4,hy+5,3,12,hair);
        }
    }
    // Accessories drawn after hair and outfit.
    if(d.accessory==1){ // hat
        outlined(p,hx+1,hy-2,hw-2,7,shade);block(p,hx-2,hy+4,hw+4,2,outline);
        block(p,hx+2,hy+1,hw-4,2,light);
    }else if(d.accessory==2&&!back){ // glasses
        const int x=side?hx+2:hx+3;
        p.setPen(QPen(outline,1));p.setBrush(Qt::NoBrush);p.drawRect(x,hy+10,4,4);
        if(!side){p.drawRect(hx+hw-8,hy+10,4,4);block(p,x+5,hy+12,hw-13,1,outline);}
    }else if(d.accessory==3){ // scarf
        block(p,tx,23+bob,torso,4,QColor("#a84248"));
        block(p,tx+torso-4,26+bob,3,6,QColor("#c9575a"));
    }
}
QPixmap enlarged(const QImage& image,QSize size){
    return QPixmap::fromImage(image.scaled(size,Qt::KeepAspectRatio,Qt::FastTransformation));
}
}
QImage renderSheet(const Design& d){
    if(!valid(d))throw std::invalid_argument("Invalid character design");
    QImage image(frameWidth*3,frameHeight*4,QImage::Format_ARGB32);
    image.fill(Qt::transparent);
    QPainter p(&image);p.setRenderHint(QPainter::Antialiasing,false);
    for(int row=0;row<4;++row)for(int col=0;col<3;++col){
        p.save();p.translate(col*frameWidth,row*frameHeight);p.setClipRect(0,0,frameWidth,frameHeight);
        frame(p,d,row,col);p.restore();
    }
    p.end();image.setText(recipeKey,recipe(d));return image;
}
std::string encodeSheet(const Design& d){
    auto image=renderSheet(d);QByteArray bytes;QBuffer buffer(&bytes);
    if(!buffer.open(QIODevice::WriteOnly)||!image.save(&buffer,"PNG"))throw std::runtime_error("Cannot encode character PNG");
    std::string png(bytes.constData(),static_cast<std::size_t>(bytes.size()));
    il::characterSheetSize(png);return png;
}
std::optional<Design> readDesign(const std::string& png){
    if(png.empty()||png.size()>il::maxTilesetBytes)return {};
    try{const auto size=il::characterSheetSize(png);if(size.width!=frameWidth*3||size.height!=frameHeight*4)return {};}
    catch(const std::exception&){return {};}
    const auto image=QImage::fromData(reinterpret_cast<const uchar*>(png.data()),static_cast<int>(png.size()),"PNG");
    const auto parts=image.text(recipeKey).split(';');if(parts.size()!=9||parts[0]!="1")return {};
    Design d;int* fields[]={&d.body,&d.hair,&d.outfit,&d.accessory};
    for(int i=0;i<4;++i){bool ok=false;*fields[i]=parts[i+1].toInt(&ok);if(!ok)return {};}
    d.skin=QColor(parts[5]);d.hairColor=QColor(parts[6]);d.eyes=QColor(parts[7]);d.clothes=QColor(parts[8]);
    return valid(d)?std::optional<Design>{d}:std::nullopt;
}
bool edit(QWidget* parent,std::string& png){
    const auto previous=readDesign(png);Design d=previous.value_or(Design{});if(!previous)d.hair=2;
    QDialog dialog(parent);dialog.setWindowTitle("Character Generator");dialog.resize(760,520);
    auto* root=new QVBoxLayout(&dialog);
    if(!png.empty()&&!previous)root->addWidget(new QLabel("Imported artwork will be replaced only if you choose Apply."));
    auto* columns=new QHBoxLayout;root->addLayout(columns,1);
    auto* form=new QFormLayout;columns->addLayout(form,1);
    auto* body=new QComboBox;body->addItems({"Standard","Slim","Broad"});
    auto* hair=new QComboBox;hair->addItems({"Shaved","Short","Fringe","Long","Ponytail"});
    auto* outfit=new QComboBox;outfit->addItems({"Shirt","Coat","Tunic","Armor"});
    auto* accessory=new QComboBox;accessory->addItems({"None","Hat","Glasses","Scarf"});
    form->addRow("Body",body);form->addRow("Hair",hair);form->addRow("Outfit",outfit);form->addRow("Accessory",accessory);
    auto* previewBox=new QVBoxLayout;columns->addLayout(previewBox,2);
    auto* direction=new QComboBox;direction->addItems({"Down","Left","Right","Up"});
    auto* animated=new QLabel;animated->setAlignment(Qt::AlignCenter);animated->setFixedSize(128,192);
    auto* all=new QLabel;all->setAlignment(Qt::AlignCenter);all->setMinimumSize(192,288);
    auto* images=new QHBoxLayout;images->addWidget(animated);images->addWidget(all,1);
    previewBox->addWidget(direction);previewBox->addLayout(images,1);
    previewBox->addWidget(new QLabel("Walking preview / 3 x 4 transparent PNG"));
    QImage sheet;int phase=0;
    auto showFrame=[&]{if(sheet.isNull())return;const int steps[]={0,1,2,1};animated->setPixmap(enlarged(sheet.copy(steps[phase]*frameWidth,direction->currentIndex()*frameHeight,frameWidth,frameHeight),animated->size()));};
    auto refresh=[&]{sheet=renderSheet(d);all->setPixmap(enlarged(sheet,QSize(192,384)));showFrame();};
    auto colorRow=[&](const QString& label,QColor& color){
        auto* button=new QPushButton;form->addRow(label,button);
        auto* target=&color;
        auto sync=[button,target]{button->setText(target->name());button->setStyleSheet(QStringLiteral("QPushButton { background: %1; color: %2; }").arg(target->name(),target->lightness()>128?"#202020":"#ffffff"));};
        sync();QObject::connect(button,&QPushButton::clicked,&dialog,[&,sync,target]{const auto chosen=QColorDialog::getColor(*target,&dialog);if(chosen.isValid()){*target=chosen;sync();refresh();}});
        return sync;
    };
    auto skinSync=colorRow("Skin",d.skin),hairSync=colorRow("Hair color",d.hairColor),eyeSync=colorRow("Eyes",d.eyes),clothSync=colorRow("Clothing color",d.clothes);
    auto sync=[&]{body->setCurrentIndex(d.body);hair->setCurrentIndex(d.hair);outfit->setCurrentIndex(d.outfit);accessory->setCurrentIndex(d.accessory);skinSync();hairSync();eyeSync();clothSync();refresh();};
    auto styleChanged=[&](int){d.body=body->currentIndex();d.hair=hair->currentIndex();d.outfit=outfit->currentIndex();d.accessory=accessory->currentIndex();refresh();};
    sync();
    for(auto* box:{body,hair,outfit,accessory})QObject::connect(box,&QComboBox::currentIndexChanged,&dialog,styleChanged);
    QObject::connect(direction,&QComboBox::currentIndexChanged,&dialog,[&](int){showFrame();});
    QTimer timer;QObject::connect(&timer,&QTimer::timeout,&dialog,[&]{phase=(phase+1)%4;showFrame();});timer.start(140);
    auto* random=new QPushButton("Randomize");form->addRow(random);
    QObject::connect(random,&QPushButton::clicked,&dialog,[&]{
        auto* rng=QRandomGenerator::global();
        d.body=rng->bounded(3);d.hair=rng->bounded(5);d.outfit=rng->bounded(4);d.accessory=rng->bounded(4);
        const std::array<QColor,6> skins={QColor("#f4d0ac"),QColor("#e1ae84"),QColor("#c68d64"),QColor("#a56b48"),QColor("#77492f"),QColor("#593924")};
        d.skin=skins[rng->bounded(static_cast<int>(skins.size()))];
        d.hairColor=QColor::fromHsv(rng->bounded(360),rng->bounded(60,180),rng->bounded(45,210));
        d.eyes=QColor::fromHsv(rng->bounded(360),150,145);
        d.clothes=QColor::fromHsv(rng->bounded(360),145,185);
        // Avoid intermediate signals changing other selected style values.
        const int values[]={d.body,d.hair,d.outfit,d.accessory};QComboBox* boxes[]={body,hair,outfit,accessory};
        for(int i=0;i<4;++i){const bool blocked=boxes[i]->blockSignals(true);boxes[i]->setCurrentIndex(values[i]);boxes[i]->blockSignals(blocked);}
        sync();
    });
    auto* exportButton=new QPushButton("Export PNG...");form->addRow(exportButton);
    QObject::connect(exportButton,&QPushButton::clicked,&dialog,[&]{
        auto path=QFileDialog::getSaveFileName(&dialog,"Export character",QStringLiteral("Character.png"),"PNG (*.png)");if(path.isEmpty())return;
        if(!path.endsWith(".png",Qt::CaseInsensitive))path+=".png";
        try{const auto bytes=encodeSheet(d);QSaveFile file(path);if(!file.open(QIODevice::WriteOnly)||file.write(bytes.data(),static_cast<qint64>(bytes.size()))!=static_cast<qint64>(bytes.size())||!file.commit())throw std::runtime_error("Cannot write PNG");}
        catch(const std::exception& e){QMessageBox::warning(&dialog,"Export",QString::fromUtf8(e.what()));}
    });
    auto* buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel);buttons->button(QDialogButtonBox::Ok)->setText("Apply");root->addWidget(buttons);
    QObject::connect(buttons,&QDialogButtonBox::accepted,&dialog,&QDialog::accept);
    QObject::connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
    if(dialog.exec()!=QDialog::Accepted)return false;
    try{png=encodeSheet(d);return true;}catch(const std::exception& e){QMessageBox::warning(parent,"Character Generator",QString::fromUtf8(e.what()));return false;}
}
bool smokeTest(){
    Design d;d.body=2;d.hair=3;d.outfit=2;d.accessory=1;d.skin=QColor("#77492f");
    const auto png=encodeSheet(d);const auto size=il::characterSheetSize(png);
    const auto restored=readDesign(png);
    if(size.width!=96||size.height!=192||!restored||recipe(*restored)!=recipe(d))return false;
    const auto sheet=renderSheet(d);
    for(int row=0;row<4;++row){
        const auto standing=sheet.copy(frameWidth,row*frameHeight,frameWidth,frameHeight);
        const auto moving=sheet.copy(0,row*frameHeight,frameWidth,frameHeight);
        if(standing==moving||qAlpha(standing.pixel(0,0))!=0||qAlpha(standing.pixel(15,24))==0)return false;
    }
    if(sheet.copy(frameWidth,0,frameWidth,frameHeight)==sheet.copy(frameWidth,3*frameHeight,frameWidth,frameHeight))return false;
    auto changed=d;changed.clothes=Qt::green;
    if(renderSheet(changed)==sheet||readDesign("not png"))return false;
    for(int body=0;body<3;++body)for(int hair=0;hair<5;++hair)for(int outfit=0;outfit<4;++outfit)for(int accessory=0;accessory<4;++accessory){
        d.body=body;d.hair=hair;d.outfit=outfit;d.accessory=accessory;
        if(renderSheet(d).isNull())return false;
    }
    return true;
}
}

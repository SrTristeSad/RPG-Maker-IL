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
        d.face>=0&&d.face<3&&d.eyeStyle>=0&&d.eyeStyle<3&&d.mouth>=0&&d.mouth<3&&
        d.skin.isValid()&&d.hairColor.isValid()&&d.eyes.isValid()&&d.clothes.isValid();
}
QString recipe(const Design& d){
    return QStringList{"2",QString::number(d.body),QString::number(d.hair),QString::number(d.outfit),QString::number(d.accessory),
        d.skin.name(),d.hairColor.name(),d.eyes.name(),d.clothes.name(),QString::number(d.face),
        QString::number(d.eyeStyle),QString::number(d.mouth)}.join(';');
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
    const int baseWidth=side?16:20;
    const int hw=baseWidth+(d.face==1?-2:d.face==2?2:0),hx=(frameWidth-hw)/2,hy=3+bob;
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
        auto eye=[&](int x){
            const int height=d.eyeStyle==1?2:d.eyeStyle==2?4:3;
            block(p,x,hy+11,3,height,outline);
            block(p,x,hy+11,2,height-1,d.eyes);
            block(p,x,hy+11,1,1,Qt::white);
        };
        eye(side?hx+3:hx+4);if(!side)eye(hx+hw-7);
        const int mx=side?hx+2:hx+hw/2-1;
        block(p,mx,hy+16,side?2:3,d.mouth==2?2:1,skinShade.darker(125));
        if(d.mouth==1){block(p,mx-1,hy+15,1,1,skinShade.darker(125));block(p,mx+3,hy+15,1,1,skinShade.darker(125));}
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
QImage renderPortrait(const Design& d,Expression expression){
    if(!valid(d)||static_cast<int>(expression)<0||static_cast<int>(expression)>4)throw std::invalid_argument("Invalid portrait design");
    // Original pixel-art portrait: native 72x72, doubled without interpolation.
    QImage image(72,72,QImage::Format_ARGB32);image.fill(Qt::transparent);
    QPainter p(&image);p.setRenderHint(QPainter::Antialiasing,false);
    const QColor outline("#322a35"),skin=d.skin,shadow=skin.darker(125),light=skin.lighter(112),
        hair=d.hairColor,hs=hair.darker(145),cloth=d.clothes,cs=cloth.darker(145);
    auto rect=[&](int x,int y,int w,int h,const QColor& c){block(p,x,y,w,h,c);};
    const int half=d.face==1?18:d.face==2?22:20,left=36-half,right=36+half;
    if(d.hair==3){outlined(p,left-5,16,2*half+10,45,hs);rect(left-3,20,2*half+6,38,hair);}
    if(d.hair==4){outlined(p,right-1,17,11,39,hs);rect(right+1,20,7,30,hair);}
    const int shoulder=d.body==1?24:d.body==2?32:28;
    outlined(p,36-shoulder,56,shoulder*2,16,cloth);
    rect(36-shoulder+2,58,shoulder*2-4,4,cloth.lighter(125));
    outlined(p,28,48,16,13,skin);rect(30,49,12,6,shadow);
    if(d.outfit==1){rect(22,57,8,15,cs);rect(42,57,8,15,cs);rect(35,64,2,8,QColor("#e1bd78"));}
    if(d.outfit==2){rect(36-shoulder+2,66,shoulder*2-4,4,cs);rect(33,66,6,4,QColor("#e1bd78"));}
    if(d.outfit==3){rect(36-shoulder+2,59,shoulder*2-4,12,QColor("#9daab6"));rect(24,61,24,3,QColor("#d0d9de"));rect(22,68,28,3,QColor("#657488"));}
    outlined(p,left-5,29,8,12,skin);outlined(p,right-3,29,8,12,skin);
    rect(left+4,9,2*half-8,4,outline);rect(left,13,2*half,32,outline);
    rect(left+3,45,2*half-6,7,outline);rect(left+8,52,2*half-16,4,outline);
    rect(left+1,14,2*half-2,31,skin);rect(left+4,45,2*half-8,6,skin);
    rect(left+9,51,2*half-18,3,shadow);rect(right-4,18,3,26,shadow);
    rect(left+3,21,3,16,light);
    const int ex1=left+6,ex2=right-14;
    auto eye=[&](int x,bool rightEye){
        if(expression==Expression::Happy){
            rect(x,34,2,2,outline);rect(x+2,32,4,2,outline);rect(x+6,34,2,2,outline);return;
        }
        const int h=d.eyeStyle==1?4:d.eyeStyle==2?8:6;
        const int height=expression==Expression::Surprised?9:h;
        rect(x,31,8,height,outline);rect(x+1,32,6,height-2,QColor("#f8eee7"));
        rect(x+3,32,3,height-2,d.eyes);rect(x+3,32,1,1,Qt::white);
        if(expression==Expression::Angry){rect(x,28,8,2,outline);rect(x+(rightEye?0:5),30,3,2,outline);}
        else if(expression==Expression::Sad){rect(x,28,8,2,outline);rect(x+(rightEye?5:0),30,3,2,outline);}
        else rect(x+1,27,6,2,hs);
    };
    eye(ex1,false);eye(ex2,true);
    rect(35,37,2,5,shadow);rect(35,42,4,1,shadow);
    const QColor lip=shadow.darker(140);
    if(expression==Expression::Surprised||(expression==Expression::Neutral&&d.mouth==2)){outlined(p,33,45,6,5,lip);}
    else if(expression==Expression::Happy||(expression==Expression::Neutral&&d.mouth==1)){rect(31,45,2,2,lip);rect(33,47,6,2,lip);rect(39,45,2,2,lip);}
    else if(expression==Expression::Sad||expression==Expression::Angry){rect(33,45,6,2,lip);rect(31,47,2,1,lip);rect(39,47,2,1,lip);}
    else rect(33,46,6,2,lip);
    if(d.hair){
        rect(left,13,2*half,11,hs);rect(left+3,7,2*half-6,12,hair);
        rect(left+5,9,2*half-10,3,hair.lighter(125));
        rect(left+1,19,6,12,hair);
        if(d.hair==2){rect(left+7,17,10,11,hair);rect(left+17,18,6,6,hair);}
        if(d.hair==3||d.hair==4)rect(right-6,18,5,22,hair);
    }
    if(d.accessory==1){outlined(p,left-1,3,2*half+2,13,cs);rect(left-5,14,2*half+10,4,outline);rect(left+1,7,2*half-2,3,cloth);}
    if(d.accessory==2){p.setPen(QPen(outline,2));p.setBrush(Qt::NoBrush);p.drawRect(ex1-2,29,12,12);p.drawRect(ex2-2,29,12,12);rect(ex1+10,33,ex2-ex1-12,2,outline);}
    if(d.accessory==3){rect(24,55,24,7,QColor("#a84248"));rect(43,60,5,12,QColor("#c9575a"));}
    p.end();return image.scaled(144,144,Qt::IgnoreAspectRatio,Qt::FastTransformation);
}
std::string encodePortrait(const Design& d,Expression expression){
    const auto image=renderPortrait(d,expression);QByteArray bytes;QBuffer buffer(&bytes);
    if(!buffer.open(QIODevice::WriteOnly)||!image.save(&buffer,"PNG"))throw std::runtime_error("Cannot encode portrait PNG");
    return std::string(bytes.constData(),static_cast<std::size_t>(bytes.size()));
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
    const auto parts=image.text(recipeKey).split(';');
    const bool old=parts.size()==9&&parts[0]=="1";
    if(!old&&(parts.size()!=12||parts[0]!="2"))return {};
    Design d;int* fields[]={&d.body,&d.hair,&d.outfit,&d.accessory};
    for(int i=0;i<4;++i){bool ok=false;*fields[i]=parts[i+1].toInt(&ok);if(!ok)return {};}
    d.skin=QColor(parts[5]);d.hairColor=QColor(parts[6]);d.eyes=QColor(parts[7]);d.clothes=QColor(parts[8]);
    if(!old){int* facial[]={&d.face,&d.eyeStyle,&d.mouth};
        for(int i=0;i<3;++i){bool ok=false;*facial[i]=parts[i+9].toInt(&ok);if(!ok)return {};}}
    return valid(d)?std::optional<Design>{d}:std::nullopt;
}
bool edit(QWidget* parent,std::string& png){
    const auto previous=readDesign(png);Design d=previous.value_or(Design{});if(!previous)d.hair=2;
    QDialog dialog(parent);dialog.setWindowTitle("Character Generator");dialog.resize(880,660);
    auto* root=new QVBoxLayout(&dialog);
    if(!png.empty()&&!previous)root->addWidget(new QLabel("Imported artwork will be replaced only if you choose Apply."));
    auto* columns=new QHBoxLayout;root->addLayout(columns,1);
    auto* form=new QFormLayout;columns->addLayout(form,1);
    auto* body=new QComboBox;body->addItems({"Standard","Slim","Broad"});
    auto* hair=new QComboBox;hair->addItems({"Shaved","Short","Fringe","Long","Ponytail"});
    auto* outfit=new QComboBox;outfit->addItems({"Shirt","Coat","Tunic","Armor"});
    auto* accessory=new QComboBox;accessory->addItems({"None","Hat","Glasses","Scarf"});
    form->addRow("Body",body);form->addRow("Hair",hair);form->addRow("Outfit",outfit);form->addRow("Accessory",accessory);
    auto* face=new QComboBox;face->addItems({"Standard","Narrow","Wide"});
    auto* eyes=new QComboBox;eyes->addItems({"Standard","Narrow","Large"});
    auto* mouth=new QComboBox;mouth->addItems({"Neutral","Smile","Open"});
    form->addRow("Face",face);form->addRow("Eyes",eyes);form->addRow("Mouth",mouth);
    auto* previewBox=new QVBoxLayout;columns->addLayout(previewBox,2);
    auto* direction=new QComboBox;direction->addItems({"Down","Left","Right","Up"});
    auto* animated=new QLabel;animated->setAlignment(Qt::AlignCenter);animated->setFixedSize(128,192);
    auto* all=new QLabel;all->setAlignment(Qt::AlignCenter);all->setMinimumSize(192,288);
    auto* images=new QHBoxLayout;images->addWidget(animated);images->addWidget(all,1);
    previewBox->addWidget(direction);previewBox->addLayout(images,1);
    previewBox->addWidget(new QLabel("Walking preview / 3 x 4 transparent PNG"));
    auto* portraitRow=new QHBoxLayout;previewBox->addLayout(portraitRow);
    auto* portrait=new QLabel;portrait->setFixedSize(144,144);portraitRow->addWidget(portrait);
    auto* expression=new QComboBox;expression->addItems({"Neutral","Happy","Angry","Sad","Surprised"});portraitRow->addWidget(expression,1);
    QImage sheet;int phase=0;
    auto showFrame=[&]{if(sheet.isNull())return;const int steps[]={0,1,2,1};animated->setPixmap(enlarged(sheet.copy(steps[phase]*frameWidth,direction->currentIndex()*frameHeight,frameWidth,frameHeight),animated->size()));};
    auto refreshPortrait=[&]{portrait->setPixmap(QPixmap::fromImage(renderPortrait(d,static_cast<Expression>(expression->currentIndex()))));};
    auto refresh=[&]{sheet=renderSheet(d);all->setPixmap(enlarged(sheet,QSize(192,384)));showFrame();refreshPortrait();};
    QObject::connect(expression,&QComboBox::currentIndexChanged,&dialog,[&](int){refreshPortrait();});
    auto colorRow=[&](const QString& label,QColor& color){
        auto* button=new QPushButton;form->addRow(label,button);
        auto* target=&color;
        auto sync=[button,target]{button->setText(target->name());button->setStyleSheet(QStringLiteral("QPushButton { background: %1; color: %2; }").arg(target->name(),target->lightness()>128?"#202020":"#ffffff"));};
        sync();QObject::connect(button,&QPushButton::clicked,&dialog,[&,sync,target]{const auto chosen=QColorDialog::getColor(*target,&dialog);if(chosen.isValid()){*target=chosen;sync();refresh();}});
        return sync;
    };
    auto skinSync=colorRow("Skin",d.skin),hairSync=colorRow("Hair color",d.hairColor),eyeSync=colorRow("Eyes",d.eyes),clothSync=colorRow("Clothing color",d.clothes);
    auto sync=[&]{
        const int values[]={d.body,d.hair,d.outfit,d.accessory,d.face,d.eyeStyle,d.mouth};
        QComboBox* boxes[]={body,hair,outfit,accessory,face,eyes,mouth};
        for(int i=0;i<7;++i){const bool blocked=boxes[i]->blockSignals(true);boxes[i]->setCurrentIndex(values[i]);boxes[i]->blockSignals(blocked);}
        skinSync();hairSync();eyeSync();clothSync();refresh();
    };
    auto styleChanged=[&](int){d.body=body->currentIndex();d.hair=hair->currentIndex();d.outfit=outfit->currentIndex();d.accessory=accessory->currentIndex();
        d.face=face->currentIndex();d.eyeStyle=eyes->currentIndex();d.mouth=mouth->currentIndex();refresh();};
    sync();
    for(auto* box:{body,hair,outfit,accessory,face,eyes,mouth})QObject::connect(box,&QComboBox::currentIndexChanged,&dialog,styleChanged);
    QObject::connect(direction,&QComboBox::currentIndexChanged,&dialog,[&](int){showFrame();});
    QTimer timer;QObject::connect(&timer,&QTimer::timeout,&dialog,[&]{phase=(phase+1)%4;showFrame();});timer.start(140);
    auto* random=new QPushButton("Randomize");form->addRow(random);
    QObject::connect(random,&QPushButton::clicked,&dialog,[&]{
        auto* rng=QRandomGenerator::global();
        d.body=rng->bounded(3);d.hair=rng->bounded(5);d.outfit=rng->bounded(4);d.accessory=rng->bounded(4);
        d.face=rng->bounded(3);d.eyeStyle=rng->bounded(3);d.mouth=rng->bounded(3);
        const std::array<QColor,6> skins={QColor("#f4d0ac"),QColor("#e1ae84"),QColor("#c68d64"),QColor("#a56b48"),QColor("#77492f"),QColor("#593924")};
        d.skin=skins[rng->bounded(static_cast<int>(skins.size()))];
        d.hairColor=QColor::fromHsv(rng->bounded(360),rng->bounded(60,180),rng->bounded(45,210));
        d.eyes=QColor::fromHsv(rng->bounded(360),150,145);
        d.clothes=QColor::fromHsv(rng->bounded(360),145,185);
        sync();
    });
    auto* exportButton=new QPushButton("Export Walk PNG...");form->addRow(exportButton);
    auto* exportFace=new QPushButton("Export Portrait PNG...");form->addRow(exportFace);
    auto exportImage=[&](bool faceImage){
        auto path=QFileDialog::getSaveFileName(&dialog,"Export character",faceImage?QStringLiteral("Portrait.png"):QStringLiteral("Character.png"),"PNG (*.png)");if(path.isEmpty())return;
        if(!path.endsWith(".png",Qt::CaseInsensitive))path+=".png";
        try{const auto bytes=faceImage?encodePortrait(d,static_cast<Expression>(expression->currentIndex())):encodeSheet(d);QSaveFile file(path);if(!file.open(QIODevice::WriteOnly)||file.write(bytes.data(),static_cast<qint64>(bytes.size()))!=static_cast<qint64>(bytes.size())||!file.commit())throw std::runtime_error("Cannot write PNG");}
        catch(const std::exception& e){QMessageBox::warning(&dialog,"Export",QString::fromUtf8(e.what()));}
    };
    QObject::connect(exportButton,&QPushButton::clicked,&dialog,[&]{exportImage(false);});
    QObject::connect(exportFace,&QPushButton::clicked,&dialog,[&]{exportImage(true);});
    auto* buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel);buttons->button(QDialogButtonBox::Ok)->setText("Apply");root->addWidget(buttons);
    QObject::connect(buttons,&QDialogButtonBox::accepted,&dialog,&QDialog::accept);
    QObject::connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
    if(dialog.exec()!=QDialog::Accepted)return false;
    try{png=encodeSheet(d);return true;}catch(const std::exception& e){QMessageBox::warning(parent,"Character Generator",QString::fromUtf8(e.what()));return false;}
}
bool smokeTest(){
    Design d;d.body=2;d.hair=3;d.outfit=2;d.accessory=1;d.skin=QColor("#77492f");d.face=2;d.eyeStyle=2;d.mouth=1;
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
    const auto neutral=renderPortrait(d);
    if(neutral.size()!=QSize(144,144)||qAlpha(neutral.pixel(0,0))!=0)return false;
    for(int i=1;i<5;++i)if(renderPortrait(d,static_cast<Expression>(i))==neutral)return false;
    const auto portraitBytes=encodePortrait(d,Expression::Happy);
    if(il::pngImageSize(portraitBytes).width!=144||il::pngImageSize(portraitBytes).height!=144)return false;
    // Version 1 recipes still reopen with the original default facial options.
    auto oldSheet=renderSheet(d);oldSheet.setText(recipeKey,"1;2;3;2;1;#77492f;#492d27;#3b6885;#3d779d");
    QByteArray oldBytes;QBuffer oldBuffer(&oldBytes);
    if(!oldBuffer.open(QIODevice::WriteOnly)||!oldSheet.save(&oldBuffer,"PNG"))return false;
    const auto oldDesign=readDesign(std::string(oldBytes.constData(),static_cast<std::size_t>(oldBytes.size())));
    if(!oldDesign||oldDesign->face!=0||oldDesign->eyeStyle!=0||oldDesign->mouth!=0||oldDesign->hair!=3)return false;
    auto changed=d;changed.clothes=Qt::green;
    if(renderSheet(changed)==sheet||readDesign("not png"))return false;
    for(int body=0;body<3;++body)for(int hair=0;hair<5;++hair)for(int outfit=0;outfit<4;++outfit)for(int accessory=0;accessory<4;++accessory){
        d.body=body;d.hair=hair;d.outfit=outfit;d.accessory=accessory;
        if(renderSheet(d).isNull())return false;
    }
    return true;
}
}

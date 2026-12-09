#include "character_generator.hpp"
#include "player.hpp"
#include "database.hpp"
#include <QCheckBox>
#include <QFile>
#include <QFileInfo>
#include <QListWidget>
#include <QLineEdit>
#include <QInputDialog>
#include <QSpinBox>
#include <QJsonArray>
#include <QJsonObject>
#include <QJsonDocument>
#include <QImageReader>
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
constexpr auto partsKey="IL.CharacterParts";
QSize partSize(int view){
    switch(view){
        case 0:return {96,192};
        case 1:return {576,384};
        case 2:return {144,144};
    }
    return {};
}
QImage decodePart(const QByteArray& bytes,int view){
    if(bytes.isEmpty())return {};
    if(bytes.size()>maxCustomPartBytes)throw std::invalid_argument("Custom part PNG too large");
    const auto header=il::pngImageSize(std::string_view(bytes.constData(),static_cast<std::size_t>(bytes.size())));
    const QSize size(header.width,header.height);
    if(size!=partSize(view)&&!(view==2&&size==QSize(720,144)))
        throw std::invalid_argument("Incorrect part dimensions");
    QImage result=QImage::fromData(bytes,"PNG");
    if(result.isNull()||result.size()!=size||!result.hasAlphaChannel())
        throw std::invalid_argument("Custom parts must be valid transparent PNGs");
    return result;
}
void validateParts(const std::vector<CustomPart>& parts){
    if(parts.size()>maxCustomParts)throw std::invalid_argument("Too many custom parts");
    qsizetype total=0;
    for(const auto& part:parts){
        if(part.name.trimmed().isEmpty()||part.name.size()>80||part.opacity<0||part.opacity>100)
            throw std::invalid_argument("Invalid custom part settings");
        bool nonempty=false;
        for(int view=0;view<3;++view){
            const auto& bytes=part.png[view];if(bytes.isEmpty())continue;
            nonempty=true;
            if(bytes.size()>maxCustomPartBytes-total)throw std::invalid_argument("Combined custom parts exceed 384 KiB");
            total+=bytes.size();decodePart(bytes,view);
        }
        if(!nonempty)throw std::invalid_argument("A custom part must have at least one PNG");
    }
}
QString serializeParts(const std::vector<CustomPart>& parts){
    QJsonArray result;
    for(const auto& part:parts){
        QJsonArray images;
        for(const auto& bytes:part.png)images.append(QString::fromLatin1(bytes.toBase64()));
        result.append(QJsonObject{{"name",part.name},{"behind",part.behind},{"visible",part.visible},{"opacity",part.opacity},{"png",images}});
    }
    return QString::fromUtf8(QJsonDocument(result).toJson(QJsonDocument::Compact));
}
std::vector<CustomPart> parseParts(const QString& text){
    if(text.isEmpty())return {};
    if(text.size()>maxCustomPartBytes*2+8192)throw std::invalid_argument("Custom part metadata too large");
    QJsonParseError error;
    const auto doc=QJsonDocument::fromJson(text.toUtf8(),&error);
    if(error.error!=QJsonParseError::NoError||!doc.isArray()||doc.array().size()>maxCustomParts)
        throw std::invalid_argument("Invalid custom part metadata");
    std::vector<CustomPart> parts;
    for(const auto& entry:doc.array()){
        if(!entry.isObject())throw std::invalid_argument("Invalid custom part");
        const auto obj=entry.toObject();
        const auto images=obj.value("png").toArray();
        if(!obj.value("name").isString()||!obj.value("behind").isBool()||!obj.value("visible").isBool()||
            !obj.value("opacity").isDouble()||images.size()!=3)throw std::invalid_argument("Invalid custom part fields");
        CustomPart p;p.name=obj.value("name").toString();p.behind=obj.value("behind").toBool();
        p.visible=obj.value("visible").toBool();p.opacity=obj.value("opacity").toInt(-1);
        for(int i=0;i<3;++i){
            if(!images[i].isString())throw std::invalid_argument("Invalid part image");
            const auto encoded=images[i].toString().toLatin1();
            if(encoded.size()>maxCustomPartBytes*2)throw std::invalid_argument("Custom part image too large");
            if(!encoded.isEmpty()){
                const auto decoded=QByteArray::fromBase64Encoding(encoded,QByteArray::AbortOnBase64DecodingErrors);
                if(!decoded)throw std::invalid_argument("Invalid base64 part image");
                p.png[i]=decoded.decoded;
            }
        }
        parts.push_back(std::move(p));
    }
    validateParts(parts);return parts;
}
// Draw all background parts, then the built-in sprite, then foreground parts.
// Ordering within each group is stable and the source images are never modified.
QImage compositeParts(QImage base,const Design& d,int view,int expression=0){
    if(d.parts.empty())return base;
    QImage result(base.size(),QImage::Format_ARGB32);result.fill(Qt::transparent);
    QPainter painter(&result);
    auto draw=[&](bool behind){
        for(const auto& part:d.parts){
            if(!part.visible||part.behind!=behind||part.opacity==0||part.png[view].isEmpty())continue;
            auto image=decodePart(part.png[view],view);
            if(view==2&&image.width()==720)image=image.copy(expression*144,0,144,144);
            painter.setOpacity(part.opacity/100.0);painter.drawImage(0,0,image);
        }
    };
    draw(true);painter.setOpacity(1);painter.drawImage(0,0,base);draw(false);painter.end();return result;
}
QString recipe(const Design& d);
void stampDesign(QImage& image,const Design& d){
    image.setText(recipeKey,recipe(d));
    if(!d.parts.empty())image.setText(partsKey,serializeParts(d.parts));
}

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
void frame(QPainter& p,const Design& d,int direction,int column,int handX=0,int handY=0,bool posed=false){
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
    if(!posed){
        outlined(p,tx-4,25+bob+armOffset,5,11,cloth);
        block(p,tx-3,32+bob+armOffset,3,3,skin);
    }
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
    if(posed){
        const QPoint shoulder(tx+3,28+bob),hand(handX,handY+bob);
        const QPoint elbow((shoulder.x()+hand.x())/2,(shoulder.y()+hand.y())/2+2);
        p.setPen(QPen(outline,7,Qt::SolidLine,Qt::SquareCap));p.drawLine(shoulder,elbow);p.drawLine(elbow,hand);
        p.setPen(QPen(cloth,5,Qt::SolidLine,Qt::SquareCap));p.drawLine(shoulder,elbow);p.drawLine(elbow,hand);
        outlined(p,hand.x()-2,hand.y()-2,5,5,skin);
        p.setPen(Qt::NoPen);
    }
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
    validateParts(d.parts);
    QImage image(frameWidth*3,frameHeight*4,QImage::Format_ARGB32);
    image.fill(Qt::transparent);
    QPainter p(&image);p.setRenderHint(QPainter::Antialiasing,false);
    for(int row=0;row<4;++row)for(int col=0;col<3;++col){
        p.save();p.translate(col*frameWidth,row*frameHeight);p.setClipRect(0,0,frameWidth,frameHeight);
        frame(p,d,row,col);p.restore();
    }
    p.end();image=compositeParts(std::move(image),d,0);stampDesign(image,d);return image;
}
QImage renderBattleSheet(const Design& d){
    if(!valid(d))throw std::invalid_argument("Invalid battle design");
    validateParts(d.parts);
    QImage image(battleFrameSize*9,battleFrameSize*6,QImage::Format_ARGB32);image.fill(Qt::transparent);
    QPainter p(&image);p.setRenderHint(QPainter::Antialiasing,false);
    // MZ-compatible sheet layout: six motions per column group; three frames per motion.
    // All poses face left, with independent arm, foot, lean and body-height adjustments.
    for(int motion=0;motion<18;++motion)for(int col=0;col<3;++col){
        const int step=col-1;int dx=0,dy=0,walk=1,hx=6,hy=34;double lean=0,scaleY=1;
        bool posed=true;
        switch(motion){
            case 0:walk=col;posed=false;break; // walk
            case 1:dy=col==1?-1:0;posed=false;break; // wait
            case 2:hx=0;hy=24-col*2;dy=col==1?-1:0;break; // chant
            case 3:hx=0;hy=24+col;lean=-7;break; // guard
            case 4:dx=3+col;lean=12-col*4;hx=1;hy=22;break; // damage
            case 5:dx=4+col*2;lean=12;walk=col;posed=false;break; // evade
            case 6:dx=col==1?-7:0;hx=col==1?-9:2;hy=28;lean=col==1?-10:0;break; // thrust
            case 7:dx=col==1?-6:0;hx=col==0?8:col==1?-10:0;hy=col==0?13:col==1?23:37;lean=col==1?-12:0;break; // swing
            case 8:hx=col==1?-9:0;hy=24;lean=col==1?-4:0;break; // missile
            case 9:hx=col==1?-6:1;hy=col==1?17:27;dy=col==1?-3:0;break; // skill
            case 10:hx=col==1?-5:4;hy=col==1?12:22;dy=col==1?-3:0;break; // spell
            case 11:hx=col==1?0:5;hy=col==1?15:30;break; // item
            case 12:dx=step*3;walk=col;posed=false;break; // escape, facing right
            case 13:hx=col==1?0:3;hy=col==1?8:15;dy=col==1?-4:0;break; // victory
            case 14:scaleY=0.75;lean=-10;hx=0;hy=38;break; // dying
            case 15:lean=step*9;hx=3;hy=25+step*3;break; // abnormal
            case 16:scaleY=0.85;lean=15;hx=5;hy=32;break; // sleep
            case 17:lean=90;posed=false;break; // dead
        }
        const int x=(motion/6*3+col)*battleFrameSize,y=(motion%6)*battleFrameSize;
        p.save();p.translate(x,y);p.setClipRect(0,0,battleFrameSize,battleFrameSize);
        if(motion==17){
            // Lay the sprite horizontally near the common ground baseline.
            p.translate(54,43);p.rotate(90);p.translate(-16,-22);
        }else{
            p.translate(32+dx,60+dy);p.rotate(lean);p.scale(1,scaleY);p.translate(-16,-48);
        }
        frame(p,d,motion==12?2:1,walk,hx,hy,posed);
        p.restore();
    }
    p.end();image=compositeParts(std::move(image),d,1);stampDesign(image,d);return image;
}
std::string encodeBattleSheet(const Design& d){
    const auto image=renderBattleSheet(d);QByteArray bytes;QBuffer buffer(&bytes);
    if(!buffer.open(QIODevice::WriteOnly)||!image.save(&buffer,"PNG"))throw std::runtime_error("Cannot encode battle PNG");
    std::string png(bytes.constData(),static_cast<std::size_t>(bytes.size()));
    il::sideViewFrame(png,17,2);return png;
}
QImage renderPortrait(const Design& d,Expression expression){
    if(!valid(d)||static_cast<int>(expression)<0||static_cast<int>(expression)>4)throw std::invalid_argument("Invalid portrait design");
    validateParts(d.parts);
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
    p.end();return compositeParts(image.scaled(144,144,Qt::IgnoreAspectRatio,Qt::FastTransformation),d,2,static_cast<int>(expression));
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
    try{d.parts=parseParts(image.text(partsKey));}catch(const std::exception&){return {};}
    return valid(d)?std::optional<Design>{d}:std::nullopt;
}
namespace {
bool editParts(QWidget* parent,Design& design){
    auto staged=design.parts;
    QDialog dialog(parent);dialog.setWindowTitle("Custom Character Parts");dialog.resize(720,480);
    auto* layout=new QVBoxLayout(&dialog);
    auto* note=new QLabel("Import aligned transparent PNGs. Walk 96 x 192; battle 576 x 384; portrait 144 x 144 or 720 x 144 (five expressions). No automatic resampling.");
    note->setWordWrap(true);layout->addWidget(note);
    auto* content=new QHBoxLayout;layout->addLayout(content,1);
    auto* list=new QListWidget;content->addWidget(list,1);
    auto* right=new QVBoxLayout;content->addLayout(right,1);
    auto* form=new QFormLayout;right->addLayout(form);
    auto* name=new QLineEdit;name->setMaxLength(80);form->addRow("Name",name);
    auto* behind=new QCheckBox("Behind built-in character");form->addRow(behind);
    auto* visible=new QCheckBox("Visible");form->addRow(visible);
    auto* opacity=new QSpinBox;opacity->setRange(0,100);opacity->setSuffix("%");form->addRow("Opacity",opacity);
    std::array<QPushButton*,3> imports{},clears{};
    const char* labels[]={"Walk PNG","Battle PNG","Portrait PNG"};
    for(int i=0;i<3;++i){
        auto* row=new QHBoxLayout;imports[i]=new QPushButton("Import...");clears[i]=new QPushButton("Clear");
        row->addWidget(imports[i],1);row->addWidget(clears[i]);form->addRow(labels[i],row);
    }
    auto* preview=new QLabel;preview->setAlignment(Qt::AlignCenter);preview->setMinimumHeight(125);right->addWidget(preview,1);
    bool syncing=false;
    auto current=[&]()->CustomPart*{const int i=list->currentRow();return i>=0&&static_cast<std::size_t>(i)<staged.size()?&staged[i]:nullptr;};
    auto refreshPreview=[&]{
        preview->clear();const auto* part=current();if(!part)return;
        for(int i=0;i<3;++i)if(!part->png[i].isEmpty()){
            const auto image=decodePart(part->png[i],i);
            preview->setPixmap(enlarged(image,QSize(250,125)));break;
        }
    };
    auto sync=[&]{
        syncing=true;const auto* p=current();const bool enabled=p!=nullptr;
        name->setEnabled(enabled);behind->setEnabled(enabled);visible->setEnabled(enabled);opacity->setEnabled(enabled);
        name->setText(p?p->name:QString());behind->setChecked(p&&p->behind);visible->setChecked(p&&p->visible);opacity->setValue(p?p->opacity:100);
        for(int i=0;i<3;++i){
            imports[i]->setEnabled(enabled);clears[i]->setEnabled(p&&!p->png[i].isEmpty());
            imports[i]->setText(p&&!p->png[i].isEmpty()?"Replace PNG...":"Import PNG...");
        }
        syncing=false;refreshPreview();
    };
    auto rebuild=[&](int row){
        syncing=true;list->clear();for(const auto& p:staged)list->addItem(p.name);
        if(!staged.empty())list->setCurrentRow(std::clamp(row,0,static_cast<int>(staged.size())-1));
        syncing=false;sync();
    };
    QObject::connect(list,&QListWidget::currentRowChanged,&dialog,[&](int){if(!syncing)sync();});
    QObject::connect(name,&QLineEdit::textChanged,&dialog,[&](const QString& value){if(!syncing)if(auto* p=current()){p->name=value;list->currentItem()->setText(value);}});
    QObject::connect(behind,&QCheckBox::toggled,&dialog,[&](bool value){if(!syncing)if(auto* p=current())p->behind=value;});
    QObject::connect(visible,&QCheckBox::toggled,&dialog,[&](bool value){if(!syncing)if(auto* p=current())p->visible=value;});
    QObject::connect(opacity,qOverload<int>(&QSpinBox::valueChanged),&dialog,[&](int value){if(!syncing)if(auto* p=current())p->opacity=value;});
    auto load=[&](int view)->QByteArray{
        const auto path=QFileDialog::getOpenFileName(&dialog,"Import part PNG",{},"PNG (*.png)");
        if(path.isEmpty())return {};
        QFile file(path);
        if(!file.open(QIODevice::ReadOnly)||file.size()>maxCustomPartBytes)throw std::invalid_argument("Part PNG too large or unreadable");
        const auto bytes=file.read(maxCustomPartBytes+1);decodePart(bytes,view);return bytes;
    };
    for(int i=0;i<3;++i){
        QObject::connect(imports[i],&QPushButton::clicked,&dialog,[&,i]{
            if(!current())return;
            try{
                const auto bytes=load(i);if(bytes.isEmpty())return;
                auto next=staged;next[list->currentRow()].png[i]=bytes;validateParts(next);
                staged=std::move(next);sync();
            }catch(const std::exception& e){QMessageBox::warning(&dialog,"Custom Parts",QString::fromUtf8(e.what()));}
        });
        QObject::connect(clears[i],&QPushButton::clicked,&dialog,[&,i]{
            auto* p=current();if(!p)return;
            const auto count=std::count_if(p->png.begin(),p->png.end(),[](const auto& b){return !b.isEmpty();});
            if(count<=1){QMessageBox::information(&dialog,"Custom Parts","Delete the whole part to remove its last image.");return;}
            p->png[i].clear();sync();
        });
    }
    auto* actions=new QHBoxLayout;layout->addLayout(actions);
    auto* add=new QPushButton("Add part...");auto* remove=new QPushButton("Delete");
    auto* up=new QPushButton("Move up");auto* down=new QPushButton("Move down");
    for(auto* b:{add,remove,up,down})actions->addWidget(b);
    QObject::connect(add,&QPushButton::clicked,&dialog,[&]{
        if(staged.size()>=maxCustomParts){QMessageBox::warning(&dialog,"Custom Parts","Maximum eight parts.");return;}
        const QStringList choices{"Walking sheet","Battle sheet","Portrait"};
        bool ok=false;const auto choice=QInputDialog::getItem(&dialog,"Add Part","Initial image",choices,0,false,&ok);if(!ok)return;
        try{
            const int i=choices.indexOf(choice);const auto bytes=load(i);if(bytes.isEmpty())return;
            CustomPart p;p.name=QStringLiteral("Part %1").arg(staged.size()+1);p.png[i]=bytes;
            auto next=staged;next.push_back(std::move(p));validateParts(next);staged=std::move(next);rebuild(static_cast<int>(staged.size()-1));
        }catch(const std::exception& e){QMessageBox::warning(&dialog,"Custom Parts",QString::fromUtf8(e.what()));}
    });
    QObject::connect(remove,&QPushButton::clicked,&dialog,[&]{const int i=list->currentRow();if(current()){staged.erase(staged.begin()+i);rebuild(i);}});
    auto move=[&](int delta){const int i=list->currentRow(),j=i+delta;if(current()&&j>=0&&j<static_cast<int>(staged.size())){std::swap(staged[i],staged[j]);rebuild(j);}};
    QObject::connect(up,&QPushButton::clicked,&dialog,[&]{move(-1);});
    QObject::connect(down,&QPushButton::clicked,&dialog,[&]{move(1);});
    auto* exportPack=new QPushButton("Export parts pack...");auto* importPack=new QPushButton("Import parts pack...");
    actions->addWidget(exportPack);actions->addWidget(importPack);
    QObject::connect(exportPack,&QPushButton::clicked,&dialog,[&]{
        auto path=QFileDialog::getSaveFileName(&dialog,"Export parts","Character.ilparts","IL Parts (*.ilparts)");if(path.isEmpty())return;
        if(!path.endsWith(".ilparts",Qt::CaseInsensitive))path+=".ilparts";
        try{validateParts(staged);const auto data=serializeParts(staged).toUtf8();QSaveFile file(path);
            if(!file.open(QIODevice::WriteOnly)||file.write(data)!=data.size()||!file.commit())throw std::runtime_error("Cannot write parts pack");
        }catch(const std::exception& e){QMessageBox::warning(&dialog,"Parts Pack",QString::fromUtf8(e.what()));}
    });
    QObject::connect(importPack,&QPushButton::clicked,&dialog,[&]{
        const auto path=QFileDialog::getOpenFileName(&dialog,"Import parts",{},"IL Parts (*.ilparts)");if(path.isEmpty())return;
        try{
            QFile file(path);if(!file.open(QIODevice::ReadOnly)||file.size()>maxCustomPartBytes*2+8192)throw std::invalid_argument("Parts pack too large or unreadable");
            auto incoming=parseParts(QString::fromUtf8(file.readAll()));
            auto next=staged;next.insert(next.end(),incoming.begin(),incoming.end());validateParts(next);
            staged=std::move(next);rebuild(static_cast<int>(staged.size())-1);
        }catch(const std::exception& e){QMessageBox::warning(&dialog,"Parts Pack",QString::fromUtf8(e.what()));}
    });
    auto* buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel);layout->addWidget(buttons);
    QObject::connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
    QObject::connect(buttons,&QDialogButtonBox::accepted,&dialog,[&]{
        try{validateParts(staged);dialog.accept();}catch(const std::exception& e){QMessageBox::warning(&dialog,"Custom Parts",QString::fromUtf8(e.what()));}
    });
    rebuild(0);if(dialog.exec()!=QDialog::Accepted)return false;design.parts=std::move(staged);return true;
}
}
bool edit(QWidget* parent,std::string& png,std::string* battlePng){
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
    auto* battleMode=new QCheckBox("Battle preview");
    auto* motion=new QComboBox;motion->addItems({"Walk","Wait","Chant","Guard","Damage","Evade","Thrust","Swing","Missile","Skill","Spell","Item","Escape","Victory","Dying","Abnormal","Sleep","Dead"});
    motion->setEnabled(false);motion->setCurrentIndex(1);
    auto* animated=new QLabel;animated->setAlignment(Qt::AlignCenter);animated->setFixedSize(128,192);
    auto* all=new QLabel;all->setAlignment(Qt::AlignCenter);all->setMinimumSize(192,288);
    auto* images=new QHBoxLayout;images->addWidget(animated);images->addWidget(all,1);
    auto* previewControls=new QHBoxLayout;previewControls->addWidget(direction);previewControls->addWidget(battleMode);previewControls->addWidget(motion);
    previewBox->addLayout(previewControls);previewBox->addLayout(images,1);
    auto* sheetLabel=new QLabel("Walking preview / 3 x 4 transparent PNG");previewBox->addWidget(sheetLabel);
    auto* portraitRow=new QHBoxLayout;previewBox->addLayout(portraitRow);
    auto* portrait=new QLabel;portrait->setFixedSize(144,144);portraitRow->addWidget(portrait);
    auto* expression=new QComboBox;expression->addItems({"Neutral","Happy","Angry","Sad","Surprised"});portraitRow->addWidget(expression,1);
    QImage sheet,battleSheet;int phase=0;
    auto showFrame=[&]{
        const int steps[]={0,1,2,1};
        if(battleMode->isChecked()){
            if(battleSheet.isNull())return;
            const int m=motion->currentIndex(),col=m/6*3+steps[phase];
            animated->setPixmap(enlarged(battleSheet.copy(col*battleFrameSize,(m%6)*battleFrameSize,battleFrameSize,battleFrameSize),animated->size()));
        }else if(!sheet.isNull())animated->setPixmap(enlarged(sheet.copy(steps[phase]*frameWidth,direction->currentIndex()*frameHeight,frameWidth,frameHeight),animated->size()));
    };
    auto refreshPortrait=[&]{portrait->setPixmap(QPixmap::fromImage(renderPortrait(d,static_cast<Expression>(expression->currentIndex()))));};
    auto refresh=[&]{
        sheet=renderSheet(d);
        if(battleMode->isChecked()){
            battleSheet=renderBattleSheet(d);all->setPixmap(enlarged(battleSheet,QSize(300,288)));
        }else all->setPixmap(enlarged(sheet,QSize(192,384)));
        showFrame();refreshPortrait();
    };
    QObject::connect(battleMode,&QCheckBox::toggled,&dialog,[&](bool enabled){
        direction->setEnabled(!enabled);motion->setEnabled(enabled);
        sheetLabel->setText(enabled?"Battle preview / 9 x 6 transparent PNG":"Walking preview / 3 x 4 transparent PNG");
        phase=0;refresh();
    });
    QObject::connect(motion,&QComboBox::currentIndexChanged,&dialog,[&](int){phase=0;showFrame();});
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
    auto* parts=new QPushButton(QStringLiteral("Custom Parts (%1)...").arg(d.parts.size()));form->addRow(parts);
    QObject::connect(parts,&QPushButton::clicked,&dialog,[&]{
        if(editParts(&dialog,d)){parts->setText(QStringLiteral("Custom Parts (%1)...").arg(d.parts.size()));refresh();}
    });
    auto* exportButton=new QPushButton("Export Walk PNG...");form->addRow(exportButton);
    auto* exportFace=new QPushButton("Export Portrait PNG...");form->addRow(exportFace);
    auto* exportBattle=new QPushButton("Export Battle PNG...");form->addRow(exportBattle);
    auto exportImage=[&](int type){
        auto path=QFileDialog::getSaveFileName(&dialog,"Export character",type==1?QStringLiteral("Portrait.png"):type==2?QStringLiteral("Battler.png"):QStringLiteral("Character.png"),"PNG (*.png)");if(path.isEmpty())return;
        if(!path.endsWith(".png",Qt::CaseInsensitive))path+=".png";
        try{const auto bytes=type==1?encodePortrait(d,static_cast<Expression>(expression->currentIndex())):type==2?encodeBattleSheet(d):encodeSheet(d);QSaveFile file(path);if(!file.open(QIODevice::WriteOnly)||file.write(bytes.data(),static_cast<qint64>(bytes.size()))!=static_cast<qint64>(bytes.size())||!file.commit())throw std::runtime_error("Cannot write PNG");}
        catch(const std::exception& e){QMessageBox::warning(&dialog,"Export",QString::fromUtf8(e.what()));}
    };
    QObject::connect(exportButton,&QPushButton::clicked,&dialog,[&]{exportImage(0);});
    QObject::connect(exportFace,&QPushButton::clicked,&dialog,[&]{exportImage(1);});
    QObject::connect(exportBattle,&QPushButton::clicked,&dialog,[&]{exportImage(2);});
    auto* applyBattle=new QCheckBox("Also generate actor battle sprite");
    if(battlePng){form->addRow(applyBattle);applyBattle->setChecked(battlePng->empty());}
    else{applyBattle->setParent(&dialog);applyBattle->hide();}
    auto* buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel);buttons->button(QDialogButtonBox::Ok)->setText("Apply");root->addWidget(buttons);
    QObject::connect(buttons,&QDialogButtonBox::accepted,&dialog,&QDialog::accept);
    QObject::connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
    if(dialog.exec()!=QDialog::Accepted)return false;
    try{
        auto walk=encodeSheet(d);std::string battle;
        if(battlePng&&applyBattle->isChecked())battle=encodeBattleSheet(d);
        png=std::move(walk);if(battlePng&&applyBattle->isChecked())*battlePng=std::move(battle);
        return true;
    }catch(const std::exception& e){QMessageBox::warning(parent,"Character Generator",QString::fromUtf8(e.what()));return false;}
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
    const auto battlePng=encodeBattleSheet(d);const auto battleImage=renderBattleSheet(d);
    if(battleImage.size()!=QSize(576,384))return false;
    auto getBattleFrame=[&](int motion,int col){
        const auto f=il::sideViewFrame(battlePng,motion,col);return battleImage.copy(f.x,f.y,f.width,f.height);
    };
    for(int m=0;m<18;++m)for(int col=0;col<3;++col){
        const auto frame=getBattleFrame(m,col);bool visible=false;
        for(int y=0;y<frame.height()&&!visible;++y)for(int x=0;x<frame.width();++x)if(qAlpha(frame.pixel(x,y))){visible=true;break;}
        if(!visible||qAlpha(frame.pixel(0,0))!=0)return false;
    }
    if(getBattleFrame(7,0)==getBattleFrame(7,1)||getBattleFrame(1,1)==getBattleFrame(17,1)||getBattleFrame(3,1)==getBattleFrame(13,1))return false;
    auto makePart=[](int w,int h,QColor color,int x=0){
        QImage image(w,h,QImage::Format_ARGB32);image.fill(Qt::transparent);image.setPixelColor(x,0,color);
        QByteArray bytes;QBuffer buffer(&bytes);buffer.open(QIODevice::WriteOnly);
        if(!image.save(&buffer,"PNG"))throw std::runtime_error("Test part encode failed");return bytes;
    };
    auto layered=d;CustomPart part;part.name="Test overlay";
    part.png[0]=makePart(96,192,Qt::red);part.png[1]=makePart(576,384,Qt::green);
    part.png[2]=makePart(720,144,Qt::blue,144);layered.parts.push_back(part);
    if(renderSheet(layered).pixelColor(0,0)!=QColor(Qt::red)||
       renderBattleSheet(layered).pixelColor(0,0)!=QColor(Qt::green)||
       renderPortrait(layered,Expression::Happy).pixelColor(0,0)!=QColor(Qt::blue)||
       qAlpha(renderPortrait(layered,Expression::Neutral).pixel(0,0))!=0)return false;
    const auto roundtrip=readDesign(encodeSheet(layered));
    if(!roundtrip||roundtrip->parts.size()!=1||roundtrip->parts[0].png!=part.png||
       renderSheet(*roundtrip)!=renderSheet(layered))return false;
    auto pack=parseParts(serializeParts(layered.parts));
    if(pack.size()!=1||pack[0].png!=part.png)return false;
    auto second=part;second.name="Second";second.png[0]=makePart(96,192,Qt::yellow);
    layered.parts.push_back(second);
    if(renderSheet(layered).pixelColor(0,0)!=QColor(Qt::yellow))return false;
    layered.parts[1].visible=false;
    if(renderSheet(layered).pixelColor(0,0)!=QColor(Qt::red))return false;
    layered.parts[0].opacity=50;
    if(qAlpha(renderSheet(layered).pixel(0,0))<125||qAlpha(renderSheet(layered).pixel(0,0))>129)return false;
    layered.parts[0].png[0]=makePart(10,10,Qt::red);
    bool rejected=false;try{renderSheet(layered);}catch(const std::invalid_argument&){rejected=true;}
    if(!rejected)return false;
    auto changed=d;changed.clothes=Qt::green;
    if(renderSheet(changed)==sheet||readDesign("not png"))return false;
    for(int body=0;body<3;++body)for(int hair=0;hair<5;++hair)for(int outfit=0;outfit<4;++outfit)for(int accessory=0;accessory<4;++accessory){
        d.body=body;d.hair=hair;d.outfit=outfit;d.accessory=accessory;
        if(renderSheet(d).isNull())return false;
    }
    return true;
}
}

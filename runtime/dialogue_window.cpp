#include "dialogue_window.hpp"
#include <QGuiApplication>
#include <QImage>
#include <QPainter>
#include <QFont>
#include <QFontMetrics>
#include <QTextLayout>
#include <QTextCharFormat>
#include <QTextOption>
#include <QColor>
#include <QTextBoundaryFinder>
#include <QByteArray>
#include <QStringList>
#include <algorithm>
#include <stdexcept>
#include <vector>
namespace il {
namespace {
constexpr int panelW=784,panelH=198,screenW=816,screenH=624,linesPerPage=4,lineStep=35;
QString qstr(const std::string& s){return QString::fromUtf8(s.data(),static_cast<qsizetype>(s.size()));}
struct InlineIcon {int position=0,id=0;};
struct Line {QString text;std::vector<int> ends;QList<QTextLayout::FormatRange> formats;std::vector<InlineIcon> icons;};
Line makeLine(QString s){
    Line l;l.text=std::move(s);QTextBoundaryFinder finder(QTextBoundaryFinder::Grapheme,l.text);finder.toStart();
    for(auto p=finder.toNextBoundary();p>=0;p=finder.toNextBoundary())l.ends.push_back(static_cast<int>(p));
    return l;
}
void check(bool ok){if(!ok)throw std::runtime_error(SDL_GetError());}
}
struct DialogueWindow::Impl {
    int argc=1;char name[12]="RPGMakerIL";char* argv[2]{name,nullptr};
    std::unique_ptr<QGuiApplication> app;
    QFont font;
    QImage skin,iconset;
    std::string message;
    DialogueOptions options;
    std::vector<std::string> choices;
    std::uint64_t serial=0;
    std::vector<Line> lines;
    int page=0,revealed=0,clock=0;
    bool dirty=true;
    std::unique_ptr<SDL_Texture,decltype(&SDL_DestroyTexture)> texture{nullptr,SDL_DestroyTexture};
    std::unique_ptr<SDL_Texture,decltype(&SDL_DestroyTexture)> choiceTexture{nullptr,SDL_DestroyTexture};
    Impl(const SystemSettings& settings,const PictureLibrary& pictures){
        qputenv("QT_QPA_PLATFORM",QByteArray("offscreen"));
        app=std::make_unique<QGuiApplication>(argc,argv);
        font=QFont(qstr(settings.dialogueFont));font.setPixelSize(settings.dialogueFontPx);
        auto image=[&](int id){QImage result;if(const auto* a=findPicture(pictures,id))result.loadFromData(reinterpret_cast<const uchar*>(a->png.data()),static_cast<int>(a->png.size()),"PNG");return result;};
        if(settings.windowskin)skin=image(settings.windowskin);if(settings.iconset)iconset=image(settings.iconset);
    }
    QColor color(int index)const{
        if(!skin.isNull()&&index>=0&&index<32)return skin.pixelColor(96+(index%8)*12+6,144+(index/8)*12+6);
        const QColor colors[]={QColor(248,250,255),QColor(255,220,112),QColor(255,144,145),QColor(143,202,255),QColor(154,238,175),QColor(192,196,205)};
        return colors[index>=0&&index<6?index:0];
    }
    void window(QPainter& painter,const QRect& rect)const{
        if(skin.isNull()){
            painter.setPen(QPen(QColor(150,178,214),2));painter.setBrush(QColor(16,24,38,242));
            painter.drawRoundedRect(rect.adjusted(1,1,-1,-1),7,7);return;
        }
        painter.drawImage(rect.adjusted(4,4,-4,-4),skin,QRect(0,0,96,96));
        // MZ-style 96 x 96 frame in the upper-right quadrant, preserving 24px corners.
        const int widths[]={24,rect.width()-48,24},heights[]={24,rect.height()-48,24};
        const int sx[]={96,120,168},sy[]={0,24,72},source[]={24,48,24};
        int y=rect.y();
        for(int row=0;row<3;++row){int x=rect.x();for(int col=0;col<3;++col){
            if(row!=1||col!=1)painter.drawImage(QRect(x,y,widths[col],heights[row]),skin,QRect(sx[col],sy[row],source[col],source[row]));
            x+=widths[col];}y+=heights[row];}
    }
    bool hasIcon(int id)const{return !iconset.isNull()&&id>=0&&id<16*(iconset.height()/32);}
    int total()const{
        int n=0;for(int i=page*linesPerPage;i<static_cast<int>(lines.size())&&i<(page+1)*linesPerPage;++i)n+=static_cast<int>(lines[i].ends.size());return n;
    }
    void reflow(){
        lines.clear();page=0;revealed=0;clock=0;
        const int width=options.portrait?panelW-184:panelW-32;
        QString paragraph;QList<QTextLayout::FormatRange> formats;std::vector<InlineIcon> icons;
        auto append=[&](const QString& text,int colorIndex){
            if(text.isEmpty())return;
            QTextLayout::FormatRange range;range.start=static_cast<int>(paragraph.size());range.length=static_cast<int>(text.size());
            range.format.setForeground(color(colorIndex));formats.push_back(range);paragraph+=text;
        };
        auto wrap=[&]{
            if(paragraph.isEmpty())lines.push_back(makeLine({}));
            else{
                QTextLayout layout(paragraph,font);layout.setFormats(formats);QTextOption opt;opt.setWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);layout.setTextOption(opt);
                layout.beginLayout();
                while(true){
                    auto line=layout.createLine();if(!line.isValid())break;line.setLineWidth(width);
                    const int start=line.textStart(),end=start+line.textLength();
                    auto data=makeLine(paragraph.mid(start,end-start));
                    for(auto format:formats){
                        const int left=std::max(start,format.start),right=std::min(end,format.start+format.length);
                        if(left<right){format.start=left-start;format.length=right-left;data.formats.push_back(format);}
                    }
                    for(auto icon:icons)if(icon.position>=start&&icon.position<end){icon.position-=start;data.icons.push_back(icon);}
                    lines.push_back(std::move(data));
                }
                layout.endLayout();
            }
            paragraph.clear();formats.clear();icons.clear();
        };
        for(const auto& run:formatDialogue(message,options.color)){
            if(run.icon>=0){
                if(hasIcon(run.icon)){icons.push_back({static_cast<int>(paragraph.size()),run.icon});append(QString(QChar(0x2003)),run.color);}
                else append(QString(QChar(0x25a1)),run.color);
                continue;
            }
            const auto parts=qstr(run.text).split(QChar('\n'));
            for(qsizetype i=0;i<parts.size();++i){if(i)wrap();append(parts[i],run.color);}
        }
        wrap();if(options.speed==0)revealed=total();dirty=true;
    }
    std::unique_ptr<SDL_Texture,decltype(&SDL_DestroyTexture)> upload(SDL_Renderer* renderer,QImage& image){
        std::unique_ptr<SDL_Surface,decltype(&SDL_DestroySurface)> surface(SDL_CreateSurfaceFrom(image.width(),image.height(),SDL_PIXELFORMAT_RGBA32,image.bits(),static_cast<int>(image.bytesPerLine())),SDL_DestroySurface);
        if(!surface)throw std::runtime_error(SDL_GetError());
        std::unique_ptr<SDL_Texture,decltype(&SDL_DestroyTexture)> t(SDL_CreateTextureFromSurface(renderer,surface.get()),SDL_DestroyTexture);
        if(!t)throw std::runtime_error(SDL_GetError());
        check(SDL_SetTextureBlendMode(t.get(),SDL_BLENDMODE_BLEND));return t;
    }
    void paint(SDL_Renderer* renderer){
        texture.reset();choiceTexture.reset();
        if(!message.empty()){
            QImage image(panelW,panelH,QImage::Format_RGBA8888);image.fill(Qt::transparent);QPainter painter(&image);painter.setRenderHint(QPainter::TextAntialiasing);painter.setFont(font);
            if(options.background==0)window(painter,image.rect());
            else if(options.background==1)painter.fillRect(image.rect(),QColor(5,9,15,175));
            const int x=options.portrait?164:16;
            if(!options.speaker.empty()){
                QFont nameFont=font;nameFont.setBold(true);painter.setFont(nameFont);painter.setPen(QColor(177,212,250));
                painter.drawText(x,30,QFontMetrics(nameFont).elidedText(qstr(options.speaker),Qt::ElideRight,panelW-x-16));
            }
            painter.setFont(font);painter.setPen(color(options.color));
            int left=revealed;const int start=page*linesPerPage;
            for(int i=start;i<static_cast<int>(lines.size())&&i<start+linesPerPage;++i){
                const auto& line=lines[i];const int n=std::min(left,static_cast<int>(line.ends.size()));left-=n;
                if(n>0){
                    // Preserve complete shaped line geometry while hiding unrevealed graphemes.
                    const int cutoff=line.ends[n-1];QTextLayout layout(line.text,font);auto formats=line.formats;
                    QList<QTextLayout::FormatRange> visible;
                    for(auto range:formats){if(range.start>=cutoff)continue;range.length=std::min(range.length,cutoff-range.start);visible.push_back(range);}
                    if(cutoff<line.text.size()){QTextLayout::FormatRange hidden;hidden.start=cutoff;hidden.length=static_cast<int>(line.text.size())-cutoff;hidden.format.setForeground(QColor(0,0,0,0));visible.push_back(hidden);}
                    layout.setFormats(visible);layout.beginLayout();auto textLine=layout.createLine();if(textLine.isValid())textLine.setLineWidth(panelW-x-16);layout.endLayout();
                    const QPointF origin(x,35+(i-start)*lineStep);layout.draw(&painter,origin);
                    if(textLine.isValid())for(const auto& icon:line.icons)if(icon.position<cutoff){
                        const float a=textLine.cursorToX(icon.position),b=textLine.cursorToX(icon.position+1);
                        const int size=font.pixelSize();const int sx=(icon.id%16)*32,sy=(icon.id/16)*32;
                        painter.drawImage(QRectF(origin.x()+std::min(a,b),origin.y()+2,size,size),iconset,QRectF(sx,sy,32,32));
                    }
                }
            }
            QFont hint=font;hint.setPixelSize(13);painter.setFont(hint);painter.setPen(QColor(190,207,225));
            painter.drawText(QRect(x,174,panelW-x-14,21),Qt::AlignRight|Qt::AlignVCenter,revealed<total()?"Enter: skip text":(start+linesPerPage<static_cast<int>(lines.size())?"Enter: next page":"Enter: continue"));
            painter.end();texture=upload(renderer,image);
        }
        if(!choices.empty()){
            QImage image(390,154,QImage::Format_RGBA8888);image.fill(Qt::transparent);QPainter painter(&image);painter.setRenderHint(QPainter::TextAntialiasing);
            window(painter,image.rect());
            QFont choiceFont=font;choiceFont.setPixelSize(17);painter.setFont(choiceFont);painter.setPen(QColor(248,250,255));
            for(std::size_t i=0;i<choices.size();++i){
                const auto label=QString::number(static_cast<int>(i+1))+". "+qstr(choices[i]);
                painter.drawText(15,25+static_cast<int>(i)*29,QFontMetrics(choiceFont).elidedText(label,Qt::ElideRight,360));
            }
            painter.end();choiceTexture=upload(renderer,image);
        }
        dirty=false;
    }
};
DialogueWindow::DialogueWindow(const SystemSettings& settings,const PictureLibrary& pictures):impl_(std::make_unique<Impl>(settings,pictures)){}
DialogueWindow::~DialogueWindow()=default;
void DialogueWindow::sync(const EventSequence& sequence,int elapsedMs){
    auto& p=*impl_;
    if(p.message!=sequence.message||p.serial!=sequence.messageSerial||!(p.options==sequence.dialogue)){
        p.message=sequence.message;p.options=sequence.dialogue;p.serial=sequence.messageSerial;p.reflow();
    }
    if(p.choices!=sequence.choices){p.choices=sequence.choices;p.dirty=true;}
    if(!p.message.empty()&&p.options.speed>0&&p.revealed<p.total()){
        p.clock+=std::clamp(elapsedMs,0,1000);const int count=p.clock/p.options.speed;p.clock%=p.options.speed;
        if(count){p.revealed=std::min(p.total(),p.revealed+count);p.dirty=true;}
    }
}
bool DialogueWindow::confirm(){
    auto& p=*impl_;if(p.message.empty())return false;
    if(p.revealed<p.total()){p.revealed=p.total();p.dirty=true;return true;}
    if((p.page+1)*linesPerPage<static_cast<int>(p.lines.size())){++p.page;p.revealed=p.options.speed==0?p.total():0;p.clock=0;p.dirty=true;return true;}
    return false;
}
void DialogueWindow::draw(SDL_Renderer* renderer,SDL_Texture* portrait){
    auto& p=*impl_;if(p.dirty)p.paint(renderer);
    const float y=p.options.position==0?16.f:p.options.position==1?(screenH-panelH)/2.f:screenH-panelH-16.f;
    if(p.texture){
        SDL_FRect rect{16,y,panelW,panelH};check(SDL_RenderTexture(renderer,p.texture.get(),nullptr,&rect));
        if(portrait&&p.options.portrait){
            float w=0,h=0;check(SDL_GetTextureSize(portrait,&w,&h));
            if(w>0&&h>0){const float scale=std::min(136.f/w,136.f/h);SDL_FRect face{28+(136-w*scale)/2,y+(panelH-136)/2.f+(136-h*scale)/2,w*scale,h*scale};check(SDL_RenderTexture(renderer,portrait,nullptr,&face));}
        }
    }
    if(p.choiceTexture){SDL_FRect rect{screenW-406.f,screenH-170.f,390,154};check(SDL_RenderTexture(renderer,p.choiceTexture.get(),nullptr,&rect));}
}
}

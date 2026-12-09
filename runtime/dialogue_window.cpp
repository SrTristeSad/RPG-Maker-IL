#include "dialogue_window.hpp"
#include <QGuiApplication>
#include <QImage>
#include <QPainter>
#include <QFont>
#include <QFontMetrics>
#include <QTextLayout>
#include <QTextBoundaryFinder>
#include <QByteArray>
#include <QStringList>
#include <algorithm>
#include <stdexcept>
#include <vector>
namespace il {
namespace {
constexpr int panelW=784,panelH=158,screenW=816,screenH=624,linesPerPage=4;
QString qstr(const std::string& s){return QString::fromUtf8(s.data(),static_cast<qsizetype>(s.size()));}
struct Line {QString text;std::vector<int> ends;};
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
    std::string message;
    DialogueOptions options;
    std::vector<std::string> choices;
    std::uint64_t serial=0;
    std::vector<Line> lines;
    int page=0,revealed=0,clock=0;
    bool dirty=true;
    std::unique_ptr<SDL_Texture,decltype(&SDL_DestroyTexture)> texture{nullptr,SDL_DestroyTexture};
    std::unique_ptr<SDL_Texture,decltype(&SDL_DestroyTexture)> choiceTexture{nullptr,SDL_DestroyTexture};
    Impl(){
        qputenv("QT_QPA_PLATFORM",QByteArray("offscreen"));
        app=std::make_unique<QGuiApplication>(argc,argv);
        font=QFont("Segoe UI");font.setPixelSize(20);
    }
    int total()const{
        int n=0;for(int i=page*linesPerPage;i<static_cast<int>(lines.size())&&i<(page+1)*linesPerPage;++i)n+=static_cast<int>(lines[i].ends.size());return n;
    }
    void reflow(){
        lines.clear();page=0;revealed=0;clock=0;
        const int width=options.portrait?panelW-184:panelW-32;
        for(const auto& paragraph:qstr(message).split(QChar('\n'))){
            if(paragraph.isEmpty()){lines.push_back(makeLine({}));continue;}
            QTextLayout layout(paragraph,font);QTextOption opt;opt.setWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);layout.setTextOption(opt);
            layout.beginLayout();
            while(true){auto line=layout.createLine();if(!line.isValid())break;line.setLineWidth(width);lines.push_back(makeLine(paragraph.mid(line.textStart(),line.textLength())));}
            layout.endLayout();
        }
        if(options.speed==0)revealed=total();dirty=true;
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
            if(options.background==0){painter.setPen(QPen(QColor(150,178,214),2));painter.setBrush(QColor(16,24,38,242));painter.drawRoundedRect(QRect(1,1,panelW-2,panelH-2),7,7);}
            else if(options.background==1)painter.fillRect(image.rect(),QColor(5,9,15,175));
            const int x=options.portrait?164:16;
            if(!options.speaker.empty()){
                QFont nameFont=font;nameFont.setBold(true);painter.setFont(nameFont);painter.setPen(QColor(177,212,250));
                painter.drawText(x,23,QFontMetrics(nameFont).elidedText(qstr(options.speaker),Qt::ElideRight,panelW-x-16));
            }
            painter.setFont(font);const QColor colors[]={QColor(248,250,255),QColor(255,220,112),QColor(255,144,145),QColor(143,202,255),QColor(154,238,175),QColor(192,196,205)};
            painter.setPen(colors[std::clamp(options.color,0,5)]);
            int left=revealed;const int start=page*linesPerPage;
            for(int i=start;i<static_cast<int>(lines.size())&&i<start+linesPerPage;++i){
                const auto& line=lines[i];const int n=std::min(left,static_cast<int>(line.ends.size()));left-=n;
                if(n>0){QTextLayout layout(line.text.left(line.ends[n-1]),font);layout.beginLayout();auto textLine=layout.createLine();if(textLine.isValid())textLine.setLineWidth(panelW-x-16);layout.endLayout();layout.draw(&painter,QPointF(x,30+(i-start)*25));}
            }
            QFont hint=font;hint.setPixelSize(13);painter.setFont(hint);painter.setPen(QColor(190,207,225));
            painter.drawText(QRect(x,132,panelW-x-14,21),Qt::AlignRight|Qt::AlignVCenter,revealed<total()?"Enter: skip text":(start+linesPerPage<static_cast<int>(lines.size())?"Enter: next page":"Enter: continue"));
            painter.end();texture=upload(renderer,image);
        }
        if(!choices.empty()){
            QImage image(390,154,QImage::Format_RGBA8888);image.fill(Qt::transparent);QPainter painter(&image);painter.setRenderHint(QPainter::TextAntialiasing);
            painter.setPen(QPen(QColor(150,178,214),2));painter.setBrush(QColor(16,24,38,245));painter.drawRoundedRect(QRect(1,1,388,152),7,7);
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
DialogueWindow::DialogueWindow():impl_(std::make_unique<Impl>()){}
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
            if(w>0&&h>0){const float scale=std::min(136.f/w,136.f/h);SDL_FRect face{28+(136-w*scale)/2,y+11+(136-h*scale)/2,w*scale,h*scale};check(SDL_RenderTexture(renderer,portrait,nullptr,&face));}
        }
    }
    if(p.choiceTexture){SDL_FRect rect{screenW-406.f,screenH-170.f,390,154};check(SDL_RenderTexture(renderer,p.choiceTexture.get(),nullptr,&rect));}
}
}

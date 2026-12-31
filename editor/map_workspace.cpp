#include "map_workspace.hpp"
#include "autotile.hpp"
#include "tile_properties_dialog.hpp"
#include <QAction>
#include <QActionGroup>
#include <QColor>
#include <QImage>
#include <QByteArray>
#include <stdexcept>
#include <QVariant>
#include <QPoint>
#include <QChar>
#include <QKeyEvent>
#include <QEvent>
#include <QSignalBlocker>
#include <QHBoxLayout>
#include <QIcon>
#include <QLabel>
#include <QTableWidget>
#include <QHeaderView>
#include <QAbstractItemView>
#include <QItemSelectionModel>
#include <map>
#include <optional>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QPaintEvent>
#include <QTimer>
#include <QStringList>
#include <QPixmap>
#include <QScrollArea>
#include <QSplitter>
#include <QTabWidget>
#include <QToolBar>
#include <QTreeWidget>
#include <QTreeWidgetItemIterator>
#include <QString>
#include <QVBoxLayout>
#include <algorithm>
#include <cmath>
#include <set>
#include <utility>
#include <vector>

namespace {
QColor tileColor(il::TileId id) {
    return QColor::fromHsv(static_cast<int>((static_cast<unsigned long long>(id)*47)%360),110,195);
}
void drawTile(QPainter& p,const QRect& rect,il::TileId id) {
    if (!id) return;
    p.fillRect(rect,tileColor(id));
    p.setPen(tileColor(id).darker(120));
    p.drawRect(rect.adjusted(0,0,-1,-1));
}
bool drawImported(QPainter& p,const QRect& rect,il::TileId id,const MapWorkspace::SheetImages& sheets) {
    if (il::isA5Tile(id)) {
        const auto& image=sheets[il::a5SheetSlot];
        if (image.isNull()) return false;
        const int k=static_cast<int>(id-il::a5TileBase);
        p.drawImage(rect,image,QRect((k%8)*48,(k/8)*48,48,48));
        return true;
    }
    if (id<il::importedTileBase || id>=il::importedTileBase+4*il::importedTilesPerSheet) return false;
    const auto offset=id-il::importedTileBase;
    const auto& image=sheets[offset/il::importedTilesPerSheet];
    const auto index=offset%il::importedTilesPerSheet;
    if (image.isNull()) return false;
    // Fixed 16-column stride preserves tile coordinates when a sheet is resized.
    const int x=static_cast<int>(index%16)*il::tilesetTileSize;
    const int y=static_cast<int>(index/16)*il::tilesetTileSize;
    if (x>=image.width() || y>=image.height()) return false;
    p.drawImage(rect,image,QRect(x,y,il::tilesetTileSize,il::tilesetTileSize));
    return true;
}
bool drawAutotile(QPainter& p,const QRect& dest,il::TileId id,std::uint8_t mask,const MapWorkspace::SheetImages& sheets,std::uint32_t tick=0) {
    if (!il::isAutotile(id)) return false;
    const auto& image=sheets[il::isA1Tile(id)?il::a1SheetSlot:il::isA2Tile(id)?il::a2SheetSlot:il::isA3Tile(id)?il::a3SheetSlot:il::a4SheetSlot];
    if (image.isNull()) return false;
    const auto quarters=il::isA1Tile(id)?il::a1SourceRects(id,mask,tick):il::isA2Tile(id)?il::a2SourceRects(id,mask):il::isA3Tile(id)?il::a3SourceRects(id,mask):il::a4SourceRects(id,mask);
    const int halfW=dest.width()/2,halfH=dest.height()/2;
    for (int i=0;i<4;++i) {
        const auto& src=quarters[i];
        const int col=i%2,row=i/2;
        p.drawImage(QRect(dest.x()+col*halfW,dest.y()+row*halfH,
                         col?dest.width()-halfW:halfW,row?dest.height()-halfH:halfH),
                    image,QRect(src.x,src.y,src.width,src.height));
    }
    return true;
}
// Use complete block bounds, not one representative frame: a valid
// decoration may be transparent in its center or first animation frame.
bool hasVisiblePixels(const QImage& img,const il::PixelRect& b) {
    if(img.isNull())return false;
    if(!img.hasAlphaChannel())return true;
    for(int y=b.y;y<b.y+b.height;++y)
        for(int x=b.x;x<b.x+b.width;++x)
            if(img.pixelColor(x,y).alpha()!=0)return true;
    return false;
}
enum class Tool { Pencil, Rectangle, Ellipse, Fill, Shadow };
}

class MapCanvas final : public QWidget {
public:
    explicit MapCanvas(QWidget* parent=nullptr):QWidget(parent) {
        setMouseTracking(true);
        setFocusPolicy(Qt::StrongFocus);
        setFixedSize(1,1);
        auto* timer=new QTimer(this);
        timer->setInterval(250);
        connect(timer,&QTimer::timeout,this,[this]{ if (editor && sheets && !(*sheets)[il::a1SheetSlot].isNull() && isVisible()) { ++tick; update(); } });
        timer->start();
    }
    void setEditor(il::MapEdit* e) { cancelStroke(); editor=e; resizeGrid(); update(); }
    void cancelStroke() { dragging=false; stroke.clear(); update(); }
    void resizeGrid() {
        setFixedSize(editor ? editor->grid().width()*pixels : 1,
                     editor ? editor->grid().height()*pixels : 1);
    }
    il::MapEdit* editor=nullptr;
    const MapWorkspace::SheetImages* sheets=nullptr;
    int pixels=48;
    std::uint32_t tick=0;
    int layer=il::automaticLayer;
    il::TileBrush brush{1};
    Tool tool=Tool::Pencil;
    bool regionMode=false,collisionOverlay=false;
    il::TileProperties collisionProperties;
    std::vector<il::MapEvent> events;
    il::TileBrush regionBrush{1};
    std::function<void(il::TileId)> regionPicked;
    std::function<void()> changed;
    std::function<void(QPoint)> hovered;
    std::function<void(il::TileId)> picked;
protected:
    void paintEvent(QPaintEvent* event) override {
        QPainter p(this);
        if (!editor) return;
        const auto& grid=editor->grid();
        const QRect visible=event->rect();
        const int x0=std::max(0,visible.left()/pixels), y0=std::max(0,visible.top()/pixels);
        const int x1=std::min(grid.width()-1,visible.right()/pixels);
        const int y1=std::min(grid.height()-1,visible.bottom()/pixels);
        for (int y=y0;y<=y1;++y) for (int x=x0;x<=x1;++x) {
            QRect r(x*pixels,y*pixels,pixels,pixels);
            p.fillRect(r,((x+y)%2) ? QColor(218,218,218) : QColor(238,238,238));
            auto stack=visibleStack(x,y);
            for (int z=0;z<il::MapGrid::layerCount;++z) {
                const auto id=stack[z];
                p.setOpacity(regionMode || layer==il::automaticLayer || z==layer ? 1.0 : 0.45);
                bool drawn=false;
                if (sheets && il::isAutotile(id)) {
                    std::array<il::TileId,8> neighbors{};
                    for (std::size_t i=0;i<neighbors.size();++i) {
                        const int nx=x+il::neighborDx[i],ny=y+il::neighborDy[i];
                        if (grid.contains(nx,ny,z)) neighbors[i]=visibleStack(nx,ny)[z];
                    }
                    // Deep water and static water decorations have a sea underlay.
                    if (il::isA1Tile(id) && id>il::a1TileBase && id<il::a1TileBase+4)
                        drawAutotile(p,r,il::a1TileBase,255,*sheets,tick);
                    drawn=drawAutotile(p,r,id,il::floorMaskFrom(id,neighbors),*sheets,tick);
                }
                if (!drawn && sheets) drawn=drawImported(p,r,id,*sheets);
                if (!drawn) drawTile(p,r,id);
                if (z==1) paintShadow(p,r,x,y);
            }
            p.setOpacity(1.0);
            if (regionMode) {
                auto region=grid.region(x,y);
                if (const auto value=preview(x,y)) region=*value;
                if (region) {
                    QColor color=QColor::fromHsv(static_cast<int>((region*47)%360),180,230,140);
                    p.fillRect(r.adjusted(1,1,-1,-1),color);
                    p.setPen(Qt::white);
                    p.drawText(r,Qt::AlignCenter,QString::number(region));
                }
            }
            if(collisionOverlay&&!regionMode) {
                const auto surface=il::navigationSurface(grid,collisionProperties,x,y);
                QColor tint;
                QString marker;
                if(surface==il::Navigation::Shallow){tint=QColor(20,170,220,105);marker="B+S";}
                else if(surface==il::Navigation::Deep){tint=QColor(30,75,210,125);marker="S";}
                else if(surface==il::Navigation::Waterfall){tint=QColor(135,55,190,125);marker="X";}
                else if(surface==il::Navigation::Legacy){tint=QColor(35,35,35,100);}
                else {
                    bool pass=false;
                    for(auto d:{il::Direction::Down,il::Direction::Left,il::Direction::Right,il::Direction::Up})
                        pass|=il::tilePassable(grid,collisionProperties,x,y,d);
                    tint=pass?QColor(30,210,90,70):QColor(220,45,50,115);
                    if(!pass)marker="X";else if(surface==il::Navigation::NoLanding)marker="A-";
                }
                p.fillRect(r.adjusted(1,1,-1,-1),tint);
                if(!marker.isEmpty()&&pixels>=36){
                    p.setPen(Qt::white);p.drawText(r,Qt::AlignCenter,marker);
                }
                p.setPen(QPen(QColor(225,45,45,215),2));
                if(!il::canStep(grid,collisionProperties,x,y,il::Direction::Up))p.drawLine(r.topLeft(),r.topRight());
                if(!il::canStep(grid,collisionProperties,x,y,il::Direction::Down))p.drawLine(r.bottomLeft(),r.bottomRight());
                if(!il::canStep(grid,collisionProperties,x,y,il::Direction::Left))p.drawLine(r.topLeft(),r.bottomLeft());
                if(!il::canStep(grid,collisionProperties,x,y,il::Direction::Right))p.drawLine(r.topRight(),r.bottomRight());
            }
            if(!regionMode)if(const auto* event=il::eventAt(events,events.empty()?0:events.front().map,{x,y})){
                p.setPen(QPen(Qt::white,1));p.setBrush(QColor(60,110,175,210));
                p.drawRoundedRect(r.adjusted(3,3,-3,-3),3,3);p.setBrush(Qt::NoBrush);
                p.drawText(r,Qt::AlignCenter,QStringLiteral("E%1").arg(event->id));
            }
            p.setPen(QColor(0,0,0,45));
            p.drawRect(r.adjusted(0,0,-1,-1));
        }
    }
    void mousePressEvent(QMouseEvent* event) override {
        if (!editor) return;
        QPoint cell=cellAt(event->position());
        if (!inside(cell)) return;
        if (event->button()==Qt::RightButton) {
            cancelStroke();
            if (regionMode) {if (regionPicked) regionPicked(editor->grid().region(cell.x(),cell.y()));return;}
            if (tool==Tool::Shadow) {
                if (editor->apply({{cell.x(),cell.y(),il::MapGrid::shadowChannel,il::MapGrid::autoShadow}})) fireChanged();
                return;
            }
            if (picked) {
                if (layer==il::automaticLayer) {
                    const auto stack=il::readTileStack(editor->grid(),cell.x(),cell.y());
                    il::TileId id=0;
                    for (auto value:stack) if(value) id=value;
                    picked(id);
                } else picked(editor->grid().tile(cell.x(),cell.y(),layer));
            }
            return;
        }
        if (event->button()!=Qt::LeftButton) return;
        setFocus(Qt::MouseFocusReason);
        if (!regionMode && tool==Tool::Shadow) {
            const auto pos=event->position();
            const int q=(pos.x()-cell.x()*pixels>=pixels/2?1:0)+(pos.y()-cell.y()*pixels>=pixels/2?2:0);
            const auto mask=il::effectiveShadow(editor->grid(),cell.x(),cell.y())^(1u<<q);
            if (editor->apply({{cell.x(),cell.y(),il::MapGrid::shadowChannel,mask}})) fireChanged();
            return;
        }
        if (activeTool()==Tool::Fill) {
            if (editor->flood(cell.x(),cell.y(),activeChannel(),activeBrush())) fireChanged();
            return;
        }
        dragging=true; start=last=cell; stroke.clear();
        if (activeTool()==Tool::Pencil) { last=QPoint(0,0); addStamp(last); }
        update();
    }
    void mouseMoveEvent(QMouseEvent* event) override {
        if (!editor) return;
        QPoint cell=cellAt(event->position());
        if (hovered) hovered(inside(cell) ? cell : QPoint(-1,-1));
        if (!dragging || !(event->buttons() & Qt::LeftButton)) return;
        cell.setX(std::clamp(cell.x(),0,editor->grid().width()-1));
        cell.setY(std::clamp(cell.y(),0,editor->grid().height()-1));
        if (activeTool()==Tool::Pencil) {
            const auto next=anchorAt(cell);
            addLine(last,next); last=next;
        } else last=cell;
        update();
    }
    void mouseReleaseEvent(QMouseEvent* event) override {
        if (!editor || !dragging || event->button()!=Qt::LeftButton) return;
        QPoint cell=cellAt(event->position());
        cell.setX(std::clamp(cell.x(),0,editor->grid().width()-1));
        cell.setY(std::clamp(cell.y(),0,editor->grid().height()-1));
        if (activeTool()==Tool::Pencil) {
            const auto next=anchorAt(cell);
            addLine(last,next); last=next;
        } else last=cell; dragging=false;
        bool edited=false;
        if (activeTool()==Tool::Rectangle) edited=editor->rectangle(start.x(),start.y(),last.x(),last.y(),activeChannel(),activeBrush());
        else if (activeTool()==Tool::Ellipse) edited=editor->ellipse(start.x(),start.y(),last.x(),last.y(),activeChannel(),activeBrush());
        else {
            std::vector<il::TileEdit> batch;
            batch.reserve(stroke.size());
            for (const auto& c:stroke) batch.push_back({c.first.first,c.first.second,activeChannel(),c.second});
            edited=editor->apply(batch);
        }
        stroke.clear();
        if (edited) fireChanged(); else update();
    }
    void keyPressEvent(QKeyEvent* event) override {
        if (event->key()==Qt::Key_Escape && dragging) { cancelStroke(); event->accept(); return; }
        QWidget::keyPressEvent(event);
    }
    bool event(QEvent* event) override {
        if (event->type()==QEvent::UngrabMouse && dragging) cancelStroke();
        return QWidget::event(event);
    }
private:
    Tool activeTool() const {return regionMode && tool==Tool::Shadow?Tool::Pencil:tool;}
    int activeChannel() const {return regionMode?il::MapGrid::regionChannel:layer;}
    const il::TileBrush& activeBrush() const {return regionMode?regionBrush:brush;}
    void paintShadow(QPainter& p,const QRect& r,int x,int y) const {
        const auto& grid=editor->grid();
        auto mask=grid.shadowOverride(x,y);
        if (mask==il::MapGrid::autoShadow) {
            mask=0;
            if (x>0 && y>0) mask=il::automaticShadow(visibleStack(x,y)[0],visibleStack(x-1,y)[0],visibleStack(x-1,y-1)[0]);
        }
        p.setOpacity(1.0);
        for(int i=0;i<4;++i) if(mask&(1u<<i)) {
            const int w=r.width()/2,h=r.height()/2;
            p.fillRect(QRect(r.x()+(i%2)*w,r.y()+(i/2)*h,w,h),QColor(0,0,0,96));
        }
    }
    bool dragging=false;
    QPoint start,last;
    std::map<std::pair<int,int>,il::TileId> stroke;
    QPoint cellAt(QPointF pos) const { return QPoint(static_cast<int>(std::floor(pos.x()/pixels)),static_cast<int>(std::floor(pos.y()/pixels))); }
    bool inside(QPoint c) const { return editor && editor->grid().contains(c.x(),c.y(),layer==il::automaticLayer?0:layer); }
    il::TileStack visibleStack(int x,int y) const {
        auto stack=il::readTileStack(editor->grid(),x,y);
        if (!regionMode) if (const auto value=preview(x,y)) {
            if (layer==il::automaticLayer) stack=il::automaticPlacement(stack,*value);
            else stack[layer]=*value;
        }
        return stack;
    }
    std::optional<il::TileId> preview(int x,int y) const {
        if (!dragging) return {};
        if (activeTool()==Tool::Pencil) {
            const auto found=stroke.find({x,y});
            return found==stroke.end() ? std::optional<il::TileId>{} : std::optional<il::TileId>{found->second};
        }
        const int left=std::min(start.x(),last.x()), top=std::min(start.y(),last.y());
        if (x<left || x>std::max(start.x(),last.x()) || y<top || y>std::max(start.y(),last.y())) return {};
        if (activeTool()==Tool::Ellipse && !il::ellipseContains(x,y,start.x(),start.y(),last.x(),last.y())) return {};
        return activeBrush().repeated(x-left,y-top);
    }
    QPoint anchorAt(QPoint cell) const {
        return QPoint(static_cast<int>(std::floor(static_cast<double>(cell.x()-start.x())/activeBrush().width())),
                      static_cast<int>(std::floor(static_cast<double>(cell.y()-start.y())/activeBrush().height())));
    }
    void addStamp(QPoint anchor) {
        const int x=start.x()+anchor.x()*activeBrush().width(), y=start.y()+anchor.y()*activeBrush().height();
        // Clip stamps on every map edge, including origins left/above the map.
        for (int dy=0;dy<activeBrush().height();++dy) for (int dx=0;dx<activeBrush().width();++dx)
            if (editor->grid().contains(x+dx,y+dy,layer==il::automaticLayer?0:layer)) stroke[{x+dx,y+dy}]=activeBrush().at(dx,dy);
    }
    void addLine(QPoint a,QPoint b) {
        int x=a.x(),y=a.y(), dx=std::abs(b.x()-x),dy=-std::abs(b.y()-y);
        int sx=x<b.x()?1:-1,sy=y<b.y()?1:-1,err=dx+dy;
        for (;;) {
            addStamp(QPoint(x,y));
            if (x==b.x() && y==b.y()) break;
            const int e=2*err;
            if (e>=dy) {err+=dy;x+=sx;}
            if (e<=dx) {err+=dx;y+=sy;}
        }
    }
    void fireChanged() { update(); if (changed) changed(); }
};

MapWorkspace::MapWorkspace(QWidget* parent):QWidget(parent) {
    auto* layout=new QVBoxLayout(this);
    layout->setContentsMargins(0,0,0,0);
    auto* split=new QSplitter(Qt::Horizontal,this);
    auto* left=new QSplitter(Qt::Vertical,split);
    tabs_=new QTabWidget(left);
    tabs_->setTabPosition(QTabWidget::South);
    for (int t=0;t<5;++t) {
        auto* palette=new QTableWidget;
        if(t==0)palette->setObjectName("groundPalette");
        palette->setSelectionMode(QAbstractItemView::ContiguousSelection);
        palette->setSelectionBehavior(QAbstractItemView::SelectItems);
        palette->setEditTriggers(QAbstractItemView::NoEditTriggers);
        palette->setIconSize(QSize(36,36));
        palette->horizontalHeader()->hide(); palette->verticalHeader()->hide();
        palette->horizontalHeader()->setSectionResizeMode(QHeaderView::Fixed);
        palette->verticalHeader()->setSectionResizeMode(QHeaderView::Fixed);
        palette->horizontalHeader()->setDefaultSectionSize(40);
        palette->verticalHeader()->setDefaultSectionSize(40);
        tabs_->addTab(palette,QString(QChar(static_cast<char16_t>('A'+t))));
        rebuildPalette(t);
        connect(palette,&QTableWidget::itemSelectionChanged,this,[this,t]{ if(tabs_->currentIndex()==t) paletteSelection(t); });
    }
    auto* regions=new QTableWidget(32,8);
    regions->setEditTriggers(QAbstractItemView::NoEditTriggers);
    regions->setSelectionMode(QAbstractItemView::SingleSelection);
    regions->horizontalHeader()->hide();regions->verticalHeader()->hide();
    regions->horizontalHeader()->setDefaultSectionSize(40);
    regions->verticalHeader()->setDefaultSectionSize(32);
    for(int id=0;id<256;++id) {
        auto* item=new QTableWidgetItem(QString::number(id));
        item->setTextAlignment(Qt::AlignCenter);
        item->setBackground(id?QColor::fromHsv((id*47)%360,150,210):QColor(230,230,230));
        item->setForeground(Qt::black);
        regions->setItem(id/8,id%8,item);
    }
    tabs_->addTab(regions,"R");
    regions->setCurrentCell(0,1);
    connect(regions,&QTableWidget::currentCellChanged,this,[this](int row,int col,int,int){
        if (canvas_ && row>=0 && col>=0) {canvas_->cancelStroke();canvas_->regionBrush=il::TileBrush(static_cast<il::TileId>(row*8+col));}
    });
    connect(tabs_,&QTabWidget::currentChanged,this,[this](int index){
        if(canvas_) {canvas_->cancelStroke();canvas_->regionMode=index==5;canvas_->update();}
        if(index>=0 && index<5) paletteSelection(index);
    });
    selectBrush(1);
    maps_=new QTreeWidget(left);
    maps_->setHeaderHidden(true);
    connect(maps_,&QTreeWidget::currentItemChanged,this,[this](QTreeWidgetItem* item,QTreeWidgetItem*){
        if(item && mapSelected) mapSelected(item->data(0,Qt::UserRole).toUInt());
    });
    left->setStretchFactor(0,3); left->setStretchFactor(1,1);
    left->setMinimumWidth(190);
    scroll_=new QScrollArea(split);
    canvas_=new MapCanvas;
    canvas_->sheets=&sheets_;
    scroll_->setWidget(canvas_);
    scroll_->setWidgetResizable(false);
    scroll_->setAlignment(Qt::AlignTop|Qt::AlignLeft);
    split->setStretchFactor(0,0); split->setStretchFactor(1,1);
    split->setSizes({250,850});
    layout->addWidget(split,1);
    coordinates_=new QLabel(QStringLiteral("No map"));
    layout->addWidget(coordinates_);
    canvas_->brush=brush_;
    canvas_->changed=[this]{notifyChange();};
    canvas_->picked=[this](il::TileId id){pickBrush(id);};
    canvas_->regionPicked=[regions](il::TileId id){regions->setCurrentCell(static_cast<int>(id/8),static_cast<int>(id%8));};
    canvas_->hovered=[this](QPoint pos){
        coordinates_->setText(pos.x()<0 ? QStringLiteral("Map") :
            QStringLiteral("%1  (%2, %3)  %4  %5").arg(mapName_).arg(pos.x()).arg(pos.y()).arg(canvas_->regionMode ? QStringLiteral("Region") : layer_==il::automaticLayer ? QStringLiteral("Auto") : QStringLiteral("Layer %1").arg(layer_+1)).arg(canvas_->regionMode?canvas_->regionBrush.at(0,0):brush_.at(0,0)));
    };
    setProjectOpen(false);
}
MapWorkspace::SheetImages MapWorkspace::decodeSheets(const il::TilesetSheets& sheets) {
    il::validateSheets(sheets);
    SheetImages images{};
    for (std::size_t i=0;i<sheets.size();++i) {
        if (sheets[i].empty()) continue;
        const auto dimensions=il::pngSheetSize(sheets[i]);
        images[i]=QImage::fromData(reinterpret_cast<const uchar*>(sheets[i].data()),
            static_cast<int>(sheets[i].size()),"PNG");
        if (images[i].isNull() || images[i].width()!=dimensions.width || images[i].height()!=dimensions.height)
            throw std::invalid_argument("Cannot decode tileset PNG");
    }
    return images;
}
void MapWorkspace::setSheets(SheetImages images) {
    canvas_->cancelStroke();
    sheets_=std::move(images);
    for (int t=0;t<5;++t) rebuildPalette(t);
    auto* ground=qobject_cast<QTableWidget*>(tabs_->widget(0));
    const auto* first=ground->item(0,0);
    pickBrush(first?first->data(Qt::UserRole).toUInt():0);
    canvas_->update();
}
void MapWorkspace::rebuildPalette(int tab) {
    auto* palette=qobject_cast<QTableWidget*>(tabs_->widget(tab));
    const QSignalBlocker blocker(palette);
    palette->clear();
    const QImage image=tab>0 ? sheets_[tab-1] : sheets_[il::a2SheetSlot];
    std::vector<il::TileId> ground;
    bool customGround=false;
    if (tab==0) {
        const auto append=[&](std::size_t slot,il::TileId base,int count) {
            if(sheets_[slot].isNull())return;
            customGround=true;
            for(int i=0;i<count;++i) {
                const il::TileId id=base+i;
                const auto bounds=il::isA5Tile(id)?il::PixelRect{(i%8)*48,(i/8)*48,48,48}:il::autotileBlockBounds(id);
                if(hasVisiblePixels(sheets_[slot],bounds))ground.push_back(id);
            }
        };
        append(il::a1SheetSlot,il::a1TileBase,il::a1TileCount);
        append(il::a2SheetSlot,il::a2TileBase,il::a2TileCount);
        append(il::a3SheetSlot,il::a3TileBase,il::a3TileCount);
        append(il::a4SheetSlot,il::a4TileBase,il::a4TileCount);
        append(il::a5SheetSlot,il::a5TileBase,il::a5TileCount);
    }
    const int cols=customGround?8:image.isNull()?4:image.width()/48;
    const int rows=customGround?std::max(1,static_cast<int>((ground.size()+7)/8)):image.isNull()?6:image.height()/48;
    const int offset=tab>0?1:0;
    palette->setColumnCount(cols);
    palette->setRowCount(rows+offset);
    const auto add=[&](int row,int col,il::TileId id) {
        QPixmap pix(36,36); pix.fill(QColor(240,240,240));
        QPainter p(&pix);
        if (!id) {p.setPen(Qt::darkGray);p.drawLine(0,0,35,35);p.drawLine(0,35,35,0);}
        else if (!drawAutotile(p,pix.rect(),id,255,sheets_) && !drawImported(p,pix.rect(),id,sheets_)) drawTile(p,pix.rect(),id);
        p.end();
        auto* item=new QTableWidgetItem(QIcon(pix),QString());
        item->setToolTip(QString::number(id));
        item->setData(Qt::UserRole,static_cast<quint32>(id));
        palette->setItem(row,col,item);
    };
    if (offset) add(0,0,0);
    for (int y=0;y<rows;++y) for (int x=0;x<cols;++x) {
        if(customGround&&static_cast<std::size_t>(y*8+x)>=ground.size())continue;
        const auto id=customGround?ground[y*8+x]:image.isNull()?static_cast<il::TileId>(tab*24+y*cols+x+1):
            il::importedTileBase+(tab-1)*il::importedTilesPerSheet+y*16+x;
        if (image.isNull() && tab==1 && y==0 && x==0) continue; // preserve old placeholder ID mapping
        add(y+offset,x,id);
    }
    palette->setCurrentCell(0,0);
}
void MapWorkspace::selectBrush(il::TileId id) { selectPattern(il::TileBrush(id)); }
void MapWorkspace::selectPattern(il::TileBrush brush) {
    brush_=std::move(brush);
    if (canvas_) { canvas_->cancelStroke(); canvas_->brush=brush_; }
}
void MapWorkspace::paletteSelection(int tab) {
    if (tab<0 || tab>=5) return;
    auto* table=qobject_cast<QTableWidget*>(tabs_->widget(tab));
    if (!table) return;
    const auto ranges=table->selectedRanges();
    if (ranges.isEmpty()) return;
    const auto r=ranges.first();
    const auto single=[&] {
        auto* item=table->currentItem();
        if (item) selectBrush(item->data(Qt::UserRole).toUInt());
    };
    if (ranges.size()!=1 || r.rowCount()>16 || r.columnCount()>16 || (tab>0 && r.topRow()==0)) { single(); return; }
    std::vector<il::TileId> ids;
    for (int y=r.topRow();y<=r.bottomRow();++y)
        for (int x=r.leftColumn();x<=r.rightColumn();++x) {
            auto* item=table->item(y,x);
            if (!item) {single();return;}
            ids.push_back(item->data(Qt::UserRole).toUInt());
        }
    selectPattern(il::TileBrush(r.columnCount(),r.rowCount(),std::move(ids)));
}
void MapWorkspace::pickBrush(il::TileId id) {
    for (int t=0;t<5;++t) {
        auto* table=qobject_cast<QTableWidget*>(tabs_->widget(t));
        if (!table) continue;
        for (int y=0;y<table->rowCount();++y) for (int x=0;x<table->columnCount();++x) {
            auto* item=table->item(y,x);
            if (!item || item->data(Qt::UserRole).toUInt()!=id) continue;
            const QSignalBlocker blockTabs(tabs_);
            const QSignalBlocker blockTable(table);
            tabs_->setCurrentIndex(t);
            if(canvas_) canvas_->regionMode=false;
            table->clearSelection();
            table->setCurrentCell(y,x,QItemSelectionModel::ClearAndSelect);
            table->scrollToItem(item);
            selectBrush(id);
            return;
        }
    }
    auto* table=qobject_cast<QTableWidget*>(tabs_->currentWidget());
    if (table) { const QSignalBlocker blocker(table); table->clearSelection(); }
    selectBrush(id);
}
void MapWorkspace::setEditor(il::MapEdit* editor) { editor_=editor; canvas_->setEditor(editor); }
void MapWorkspace::setProjectOpen(bool open) { tabs_->setEnabled(open); maps_->setEnabled(open); scroll_->setEnabled(open); }
void MapWorkspace::selectMapItem(il::MapId selected) {
    const QSignalBlocker blocker(maps_);
    for(QTreeWidgetItemIterator it(maps_);*it;++it) {
        if((*it)->data(0,Qt::UserRole).toUInt()!=selected) continue;
        maps_->setCurrentItem(*it);
        mapName_=(*it)->text(0);
        coordinates_->setText(mapName_);
        return;
    }
}
void MapWorkspace::setMapTree(const std::vector<il::MapInfo>& maps,il::MapId selected) {
    const QSignalBlocker blocker(maps_);
    maps_->clear();
    mapName_.clear();
    std::map<il::MapId,QTreeWidgetItem*> items;
    for(const auto& map:maps) {
        auto* item=new QTreeWidgetItem(QStringList{QString::fromUtf8(map.name.data(),static_cast<qsizetype>(map.name.size()))});
        item->setData(0,Qt::UserRole,static_cast<quint32>(map.id));
        item->setToolTip(0,QStringLiteral("ID %1 | %2 x %3").arg(map.id).arg(map.width).arg(map.height));
        items.emplace(map.id,item);
    }
    for(const auto& map:maps) {
        if(map.parent) items.at(map.parent)->addChild(items.at(map.id));
        else maps_->addTopLevelItem(items.at(map.id));
    }
    maps_->expandAll();
    if(items.count(selected)) {
        maps_->setCurrentItem(items.at(selected));
        mapName_=items.at(selected)->text(0);
    }
    coordinates_->setText(mapName_.isEmpty()?QStringLiteral("No map"):mapName_);
}
bool MapWorkspace::editProperties(il::TileProperties& properties,QWidget* parent) {
    canvas_->cancelStroke();
    std::vector<TileChoice> choices;
    for(int t=0;t<5;++t) {
        auto* table=qobject_cast<QTableWidget*>(tabs_->widget(t));
        if(!table) continue;
        for(int y=0;y<table->rowCount();++y) for(int x=0;x<table->columnCount();++x) {
            auto* item=table->item(y,x);
            if(!item) continue;
            const auto id=item->data(Qt::UserRole).toUInt();
            if(id) choices.push_back({id,item->icon(),QStringLiteral("%1 - Tile %2").arg(tabs_->tabText(t)).arg(id)});
        }
    }
    return editTileProperties(parent?parent:this,choices,brush_.at(0,0),properties);
}
void MapWorkspace::setEvents(const std::vector<il::MapEvent>& events,il::MapId map) {
    canvas_->events.clear();
    for(const auto& e:events)if(e.map==map)canvas_->events.push_back(e);
    canvas_->update();
}
void MapWorkspace::notifyChange() { canvas_->update(); if (changed) changed(); }
void MapWorkspace::setCollisionProperties(const il::TileProperties& p) {
    canvas_->collisionProperties=p;
    if(canvas_->collisionOverlay)canvas_->update();
}
void MapWorkspace::installActions(QMenu* draw,QMenu* layer,QMenu* scale,QMenu* view,QToolBar* toolbar) {
    auto* collision=view->addAction("Collision and navigation overlay");
    collision->setCheckable(true);
    collision->setToolTip("Green: walkable; red: blocked; cyan B+S: boat/ship; blue S: ship; purple X: waterfall; A-: no landing. Red edges: blocked walking direction.");
    connect(collision,&QAction::toggled,this,[this](bool enabled){canvas_->collisionOverlay=enabled;canvas_->update();});
    toolbar->addSeparator();
    auto* tools=new QActionGroup(this);
    tools->setExclusive(true);
    const std::pair<const char*,Tool> choices[]={{"Pencil",Tool::Pencil},{"Rectangle",Tool::Rectangle},{"Ellipse",Tool::Ellipse},{"Flood Fill",Tool::Fill},{"Shadow Pen",Tool::Shadow}};
    for (const auto& choice:choices) {
        auto* action=draw->addAction(QString::fromLatin1(choice.first));
        action->setCheckable(true); tools->addAction(action); toolbar->addAction(action);
        action->setChecked(choice.second==Tool::Pencil);
        connect(action,&QAction::triggered,this,[this,choice]{canvas_->cancelStroke();canvas_->tool=choice.second; if(choice.second==Tool::Shadow && tabs_->currentIndex()==5) tabs_->setCurrentIndex(0);});
    }
    toolbar->addSeparator();
    auto* layers=new QActionGroup(this);
    layers->setExclusive(true);
    for (int z=il::automaticLayer;z<4;++z) {
        auto* action=layer->addAction(z==il::automaticLayer ? QStringLiteral("Auto") : QStringLiteral("Layer %1").arg(z+1));
        action->setCheckable(true); layers->addAction(action); toolbar->addAction(action);
        action->setChecked(z==il::automaticLayer);
        connect(action,&QAction::triggered,this,[this,z]{canvas_->cancelStroke();layer_=z;canvas_->layer=z;canvas_->update();});
    }
    toolbar->addSeparator();
    auto zoom=[this](int p){canvas_->cancelStroke();canvas_->pixels=std::clamp(p,12,96);canvas_->resizeGrid();canvas_->update();};
    auto* in=scale->addAction("Zoom In");
    auto* out=scale->addAction("Zoom Out");
    auto* actual=scale->addAction("Actual Size");
    connect(in,&QAction::triggered,this,[this,zoom]{zoom(canvas_->pixels+12);});
    connect(out,&QAction::triggered,this,[this,zoom]{zoom(canvas_->pixels-12);});
    connect(actual,&QAction::triggered,this,[zoom]{zoom(48);});
    toolbar->addAction(in);toolbar->addAction(out);toolbar->addAction(actual);
}


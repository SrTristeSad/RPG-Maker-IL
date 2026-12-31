#include "project_io.hpp"
#include "game_export.hpp"
#include "autotile.hpp"
#include "map_workspace.hpp"
#include "event_dialog.hpp"
#include "database_dialog.hpp"
#include "character_generator.hpp"
#include "asset_library_dialog.hpp"
#include <QApplication>
#include <QTableWidget>
#include <QPainter>
#include <QMainWindow>
#include <QMenuBar>
#include <QToolBar>
#include <QMenu>
#include <QAction>
#include <QLabel>
#include <QStatusBar>
#include <QProcess>
#include <QMessageBox>
#include <QDir>
#include <QCoreApplication>
#include <QTimer>
#include <QKeySequence>
#include <QCloseEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QInputDialog>
#include <QLineEdit>
#include <QTemporaryDir>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QComboBox>
#include <QSpinBox>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QListWidget>
#include <QPushButton>
#include <map>
#include <algorithm>
#include <QFile>
#include <QBuffer>
#include <QImage>
#include <QPixmap>
#include <QStringList>
#include <filesystem>
#include <optional>
#include <utility>
#include <exception>
#include <stdexcept>
#include <string>

namespace {
std::filesystem::path nativePath(const QString& path) {
#ifdef Q_OS_WIN
    return std::filesystem::path(path.toStdWString());
#else
    const auto bytes = path.toUtf8();
    return std::filesystem::u8path(bytes.constData(), bytes.constData()+bytes.size());
#endif
}
QString fromUtf8(const std::string& value) {
    return QString::fromUtf8(value.data(), static_cast<qsizetype>(value.size()));
}

class EditorWindow final : public QMainWindow {
public:
    EditorWindow() {
        resize(1100,720);
        workspace_ = new MapWorkspace(this);
        setCentralWidget(workspace_);
        workspace_->changed = [this]{ dirty_=true; refresh(); };
        workspace_->mapSelected=[this](il::MapId id){selectMap(id);};
        auto* file = menuBar()->addMenu("&File");
        auto* create = file->addAction("&New Project...");
        create->setShortcut(QKeySequence::New);
        connect(create,&QAction::triggered,this,[this]{ newProject(); });
        auto* open = file->addAction("&Open Project...");
        open->setShortcut(QKeySequence::Open);
        connect(open,&QAction::triggered,this,[this]{ openProject(); });
        auto* example = file->addAction("Open Alpha Example...");
        example->setEnabled(QFileInfo::exists(alphaExamplePath()));
        connect(example,&QAction::triggered,this,[this]{
            if(!confirmDiscard())return;
            try {openAlphaExample();}
            catch(const std::exception& error){showError("Open example failed",error);}
        });
        close_ = file->addAction("&Close Project");
        connect(close_,&QAction::triggered,this,[this]{
            if (confirmDiscard()) { workspace_->setEditor(nullptr); workspace_->setSheets({}); edits_=nullptr; histories_.clear(); document_.reset(); workspace_->setMapTree({},0); path_.clear(); dirty_=false; refresh(); }
        });
        file->addSeparator();
        save_ = file->addAction("&Save Project");
        save_->setShortcut(QKeySequence::Save);
        connect(save_,&QAction::triggered,this,[this]{ saveProject(false); });
        saveAs_ = file->addAction("Save Project &As...");
        saveAs_->setShortcut(QKeySequence::SaveAs);
        connect(saveAs_,&QAction::triggered,this,[this]{ saveProject(true); });
        export_=file->addAction("Export Windows Game...");
        connect(export_,&QAction::triggered,this,[this]{exportGameDialog();});
        file->addSeparator();
        auto* quit = file->addAction("E&xit");
        quit->setShortcut(QKeySequence::Quit);
        connect(quit,&QAction::triggered,this,&QWidget::close);
        auto* edit = menuBar()->addMenu("&Edit");
        undo_ = edit->addAction("&Undo");
        undo_->setShortcut(QKeySequence::Undo);
        connect(undo_,&QAction::triggered,this,[this]{ if (edits_ && edits_->undo()) workspace_->notifyChange(); });
        redo_ = edit->addAction("&Redo");
        redo_->setShortcut(QKeySequence::Redo);
        connect(redo_,&QAction::triggered,this,[this]{ if (edits_ && edits_->redo()) workspace_->notifyChange(); });
        auto* maps=menuBar()->addMenu("&Map");
        mapNew_=maps->addAction("New Map...");
        mapEdit_=maps->addAction("Map Properties...");
        mapCopy_=maps->addAction("Duplicate Map...");
        mapDelete_=maps->addAction("Delete Map");
        connect(mapNew_,&QAction::triggered,this,[this]{mapDialog(false,false);});
        connect(mapEdit_,&QAction::triggered,this,[this]{mapDialog(true,false);});
        connect(mapCopy_,&QAction::triggered,this,[this]{mapDialog(false,true);});
        connect(mapDelete_,&QAction::triggered,this,[this]{deleteMap();});
        auto* draw=menuBar()->addMenu("&Draw");
        auto* layer=menuBar()->addMenu("&Layer");
        auto* scale=menuBar()->addMenu("&Scale");
        auto* view=menuBar()->addMenu("&View");
        auto* tools=addToolBar("Map tools");
        tools->setMovable(false);
        tools->addAction(create); tools->addAction(open); tools->addAction(save_);
        tools->addSeparator(); tools->addAction(undo_); tools->addAction(redo_);
        workspace_->installActions(draw,layer,scale,view,tools);
        auto* resource=menuBar()->addMenu("&Tools");
        database_=resource->addAction("Database...");
        database_->setShortcut(QKeySequence(Qt::Key_F9));
        connect(database_,&QAction::triggered,this,[this]{
            if(!document_)return;
            if(editDatabase(this,*document_,[this](QWidget* parent,il::TileProperties& properties){
                return workspace_->editProperties(properties,parent);
            },il::mapTilesetId(*document_,selectedMap_))){dirty_=true;refresh();}
        });
        import_=resource->addAction("Import Tileset PNG...");
        connect(import_,&QAction::triggered,this,[this]{ importTileset(); });
        tilesetProfiles_=resource->addAction("Tileset Profiles...");
        connect(tilesetProfiles_,&QAction::triggered,this,[this]{editTilesetProfiles();});
        artLibraries_=resource->addAction("Art Libraries...");
        connect(artLibraries_,&QAction::triggered,this,[this]{
            if(!document_)return;
            try {
                auto staged=*document_;
                staged.map=histories_.at(il::initialMapId).grid();
                for(auto& m:staged.maps)m.grid=histories_.at(m.id).grid();
                if(!il::editArtLibraries(this,staged,il::mapTilesetId(staged,selectedMap_)))return;
                auto images=MapWorkspace::decodeSheets(il::mapSheets(staged,selectedMap_));
                *document_=std::move(staged);workspace_->setSheets(std::move(images));dirty_=true;refresh();
            }catch(const std::exception& e){showError("Art libraries",e);}
        });
        properties_=resource->addAction("Tileset Properties...");
        connect(properties_,&QAction::triggered,this,[this]{
            if (!document_) return;
            try { if(workspace_->editProperties(il::mapProperties(*document_,selectedMap_))) {dirty_=true;refresh();} }
            catch(const std::exception& error) {showError("Tileset properties",error);}
        });
        auto* events=menuBar()->addMenu("&Events");
        events_=events->addAction("Map Events...");
        connect(events_,&QAction::triggered,this,[this]{
            if(!document_)return;
            auto next=document_->events;
            if(editMapEvents(this,next,il::mapInfos(*document_),selectedMap_,document_->commonEvents)){
                auto old=std::move(document_->events);document_->events=std::move(next);
                try{il::validateRpgReferences(*document_);dirty_=true;refresh();}
                catch(const std::exception& e){document_->events=std::move(old);QMessageBox::warning(this,"Events",QString::fromUtf8(e.what()));}
            }
        });
        commonEvents_=events->addAction("Common Events...");
        connect(commonEvents_,&QAction::triggered,this,[this]{
            if(!document_)return;
            auto next=document_->commonEvents;
            if(editCommonEvents(this,next,document_->events,il::mapInfos(*document_))){
                auto old=std::move(document_->commonEvents);document_->commonEvents=std::move(next);
                try{il::validateRpgReferences(*document_);dirty_=true;refresh();}
                catch(const std::exception& e){document_->commonEvents=std::move(old);QMessageBox::warning(this,"Common Events",QString::fromUtf8(e.what()));}
            }
        });
        auto* game = menuBar()->addMenu("&Game");
        startPosition_=game->addAction("Set Player Start...");
        character_=game->addAction("Import Player Sprite...");
        generator_=game->addAction("Character Generator...");
        connect(generator_,&QAction::triggered,this,[this]{
            if(document_&&il::character::edit(this,document_->characterPng)){dirty_=true;refresh();}
        });
        party_=game->addAction("Starting Party...");
        encounters_=game->addAction("Map Encounters...");
        audio_=game->addAction("Audio Library...");connect(audio_,&QAction::triggered,this,[this]{editAudio();});
        pictures_=game->addAction("Picture Library...");connect(pictures_,&QAction::triggered,this,[this]{editPictures();});
        vehicles_=game->addAction("Vehicles...");connect(vehicles_,&QAction::triggered,this,[this]{editVehicles();});
        connect(encounters_,&QAction::triggered,this,[this]{editEncounters();});
        connect(party_,&QAction::triggered,this,[this]{editStartingParty();});
        connect(startPosition_,&QAction::triggered,this,[this]{setPlayerStart();});
        connect(character_,&QAction::triggered,this,[this]{importPlayerSprite();});
        auto* test = game->addAction("Test runtime");
        test->setShortcut(QKeySequence(Qt::Key_F12));
        connect(test,&QAction::triggered,this,[this]{ startRuntime(); });
        refresh();
    }

    // Noninteractive test of the same model and persistence methods used by menus.
    bool smokeTest() {
        QTemporaryDir temp;
        if (!temp.isValid() || !isVisible() || !centralWidget() || !il::character::smokeTest()) return false;
        const auto target = QDir(temp.path()).filePath(QStringLiteral("test.ilproject"));
        try {
            createDocument(QStringLiteral("Smoke test"));
            if (!dirty_ || !save_->isEnabled() || !saveAs_->isEnabled()) return false;
            QImage sheet(96,48,QImage::Format_ARGB32);
            sheet.fill(Qt::green);
            QByteArray png;
            QBuffer buffer(&png);
            if (!buffer.open(QIODevice::WriteOnly) || !sheet.save(&buffer,"PNG")) return false;
            buffer.close();
            document_->sheets[0]=std::string(png.constData(),static_cast<std::size_t>(png.size()));
            QImage a2(768,576,QImage::Format_ARGB32);
            a2.fill(Qt::blue);
            QByteArray a2png;
            QBuffer a2buffer(&a2png);
            if (!a2buffer.open(QIODevice::WriteOnly) || !a2.save(&a2buffer,"PNG")) return false;
            a2buffer.close();
            document_->sheets[il::a2SheetSlot]=std::string(a2png.constData(),static_cast<std::size_t>(a2png.size()));
            document_->sheets[il::a1SheetSlot]=document_->sheets[il::a2SheetSlot];
            const auto makeSheet=[](int width,int height) {
                QImage image(width,height,QImage::Format_ARGB32);
                image.fill(Qt::red);
                QByteArray data;
                QBuffer output(&data);
                if (!output.open(QIODevice::WriteOnly)||!image.save(&output,"PNG"))
                    throw std::runtime_error("Cannot generate test sheet");
                return std::string(data.constData(),static_cast<std::size_t>(data.size()));
            };
            document_->sheets[il::a3SheetSlot]=makeSheet(768,384);
            document_->sheets[il::a4SheetSlot]=makeSheet(768,720);
            document_->sheets[il::a5SheetSlot]=makeSheet(384,768);
            // Sparse A1/A3/A4 assets must preserve IDs and hide empty blocks.
            MapWorkspace::SheetImages partial{};
            for(const auto& entry:std::array<std::pair<std::size_t,il::TileId>,3>{{
                {il::a1SheetSlot,il::a1TileBase+5},{il::a3SheetSlot,il::a3TileBase+3},{il::a4SheetSlot,il::a4TileBase+10}}}) {
                auto& img=partial[entry.first];
                img=QImage(768,entry.first==il::a1SheetSlot?576:entry.first==il::a3SheetSlot?384:720,QImage::Format_ARGB32);
                img.fill(Qt::transparent);
                const auto b=il::autotileBlockBounds(entry.second);
                // Pixel only in the last frame/block region, not center preview.
                img.setPixelColor(b.x+b.width-1,b.y+b.height-1,QColor(0,180,255));
            }
            workspace_->setSheets(std::move(partial));
            const auto* palette=workspace_->findChild<QTableWidget*>("groundPalette");
            if(!palette||palette->rowCount()!=1||!palette->item(0,0)||!palette->item(0,1)||!palette->item(0,2)||
               palette->item(0,3)||palette->item(0,0)->data(Qt::UserRole).toUInt()!=il::a1TileBase+5||
               palette->item(0,1)->data(Qt::UserRole).toUInt()!=il::a3TileBase+3||
               palette->item(0,2)->data(Qt::UserRole).toUInt()!=il::a4TileBase+10)return false;
            workspace_->setSheets(MapWorkspace::decodeSheets(document_->sheets));
            if (!edits_->apply({{10,2,il::automaticLayer,il::a3TileBase},
                {11,2,il::automaticLayer,il::a4TileBase},{12,2,il::automaticLayer,il::a5TileBase}})) return false;
            if (edits_->grid().tile(12,2,0)!=il::a5TileBase) return false;
            if (!edits_->rectangle(6,2,8,4,il::automaticLayer,il::a1TileBase)) return false;
            if (il::floorMask(edits_->grid(),7,3,0)!=255) return false;
            if (!edits_->rectangle(2,2,4,4,il::automaticLayer,il::a2TileBase)) return false;
            if (il::floorMask(edits_->grid(),3,3,0)!=255) return false;
            if (!edits_->apply({{0,0,il::MapGrid::regionChannel,255},{0,0,il::MapGrid::shadowChannel,3}})) return false;
            if (!edits_->apply({{1,1,3,il::importedTileBase+1}})) return false;
            workspace_->notifyChange();
            if (!undo_->isEnabled()) return false;
            undo_->trigger();
            if (edits_->grid().tile(1,1,3)!=0 || !redo_->isEnabled()) return false;
            redo_->trigger();
            document_->properties.set(il::importedTileBase+1,il::blockAll|il::damageFlag);
            addMap("Interior",il::initialMapId,5,5,false);
            const auto interior=selectedMap_;
            const auto innerTileset=il::createTilesetProfile(*document_,"Interior tiles");
            il::tilesetSheets(*document_,innerTileset)[0]=makeSheet(48,48);
            il::tilesetProperties(*document_,innerTileset).set(23,il::damageFlag);
            il::assignMapTileset(*document_,interior,innerTileset);
            selectMap(interior);
            if (!edits_->apply({{1,1,0,23}})) return false;
            selectMap(il::initialMapId);
            if (!edits_->canUndo() || edits_->grid().tile(1,1,3)!=il::importedTileBase+1) return false;
            selectMap(interior);
            if(!edits_->canUndo() || edits_->grid().tile(1,1,0)!=23) return false;
            changeMap("Interior resized",il::initialMapId,6,6);
            if(edits_->grid().tile(1,1,0)!=23 || edits_->canUndo()) return false;
            addMap("Copy",interior,6,6,true);
            const auto copy=selectedMap_;
            if(il::mapTilesetId(*document_,copy)!=innerTileset)return false;
            if(edits_->grid().tile(1,1,0)!=23) return false;
            removeLeafMap(copy);
            if(selectedMap_!=interior) return false;
            document_->events.push_back({1,interior,{2,1},"Door",il::EventTrigger::Action,true,"Hello",il::PlayerStart{1,{3,3}}});
            document_->playerStart=il::PlayerStart{interior,{1,1}};
            il::character::Design design;design.hair=3;design.clothes=QColor("#357d86");
            design.face=1;design.eyeStyle=2;
            document_->characterPng=il::character::encodeSheet(design);
            document_->pictures.push_back({1,"Generated portrait",il::character::encodePortrait(design,il::character::Expression::Happy)});
            writeDocument(target);
            if (dirty_ || path_ != target) return false;
            readDocument(target);
            if(document_->events.size()!=1 || document_->events[0].message!="Hello" || !document_->events[0].transfer)return false;
            if(!document_->playerStart || document_->playerStart->map!=interior || document_->playerStart->cell.x!=1 || document_->characterPng.empty())return false;
            const auto designReloaded=il::character::readDesign(document_->characterPng);
            if(!designReloaded||designReloaded->hair!=3||designReloaded->clothes!=QColor("#357d86")||designReloaded->face!=1||designReloaded->eyeStyle!=2)return false;
            const auto* face=il::findPicture(document_->pictures,1);
            if(!face||face->png!=il::character::encodePortrait(*designReloaded,il::character::Expression::Happy))return false;
            if(il::mapTilesetId(*document_,interior)!=innerTileset||il::mapTilesetId(*document_,il::initialMapId)!=0||il::mapProperties(*document_,interior).flags(23)!=il::damageFlag||document_->mapTilesets.count(copy))return false;
            if(document_->maps.size()!=1 || document_->maps[0].id!=interior || document_->maps[0].parent!=il::initialMapId || document_->maps[0].grid.width()!=6 || document_->maps[0].grid.tile(1,1,0)!=23 || document_->nextMapId!=copy+1) return false;
            if (dirty_ || document_->project.title != "Smoke test" ||
                document_->map.tile(1,1,3)!=il::importedTileBase+1 || document_->sheets[0].empty() || document_->sheets[il::a2SheetSlot].empty() || document_->map.tile(3,3,0)!=il::a2TileBase || document_->sheets[il::a1SheetSlot].empty() || document_->map.tile(7,3,0)!=il::a1TileBase || document_->map.tile(10,2,0)!=il::a3TileBase || document_->map.tile(11,2,0)!=il::a4TileBase || document_->map.tile(12,2,0)!=il::a5TileBase || document_->sheets[il::a5SheetSlot].empty() || document_->map.region(0,0)!=255 || document_->map.shadowOverride(0,0)!=3 || document_->properties.flags(il::importedTileBase+1)!=(il::blockAll|il::damageFlag)) return false;
            try {
                readDocument(QDir(temp.path()).filePath(QStringLiteral("missing.ilproject")));
                return false;
            } catch (const std::exception&) {
                return document_ && path_ == target && document_->map.tile(1,1,3)==il::importedTileBase+1 && !document_->sheets[0].empty();
            }
        } catch (const std::exception&) { return false; }
    }

    bool alphaExampleSmokeTest() {
        try {
            QTemporaryDir temp;
            if(!temp.isValid())return false;
            openAlphaExample();
            if(!document_||!path_.isEmpty()||!dirty_||document_->maps.size()!=2)return false;
            const auto credits=document_->artCredits;
            for(const auto& map:il::mapInfos(*document_)){
                selectMap(map.id);
                if(selectedMap_!=map.id)return false;
            }
            const auto copy=QDir(temp.path()).filePath("alpha-copy.ilproject");
            writeDocument(copy);
            readDocument(copy);
            return document_->artCredits==credits&&document_->maps.size()==2&&document_->events.size()==10;
        }catch(const std::exception&){return false;}
    }

    bool exportExampleSmokeTest(const QString& destination) {
        try {
            openAlphaExample();
            if(!document_||!path_.isEmpty()||!dirty_)return false;
            // Export the working map history, not the original example on disk.
            const auto before=histories_.at(il::initialMapId).grid().region(0,0);
            const auto after=(before+1)%256;
            if(!histories_.at(il::initialMapId).apply({{0,0,il::MapGrid::regionChannel,after}}))return false;
            const auto report=exportGame(destination);
            const auto exported=il::loadProject(nativePath(QDir(destination).filePath(il::exportedProject)));
            const auto original=il::loadProject(nativePath(alphaExamplePath()));
            return dirty_&&path_.isEmpty()&&report.artLicenseFiles==8&&
                   exported.map.region(0,0)==after&&original.map.region(0,0)==before&&
                   exported.artCredits==original.artCredits&&exported.maps.size()==2;
        }catch(const std::exception&){return false;}
    }

protected:
    void closeEvent(QCloseEvent* event) override {
        if (confirmDiscard()) event->accept();
        else event->ignore();
    }

private:
    std::optional<il::ProjectDocument> document_;
    QString path_;
    bool dirty_ = false;
    MapWorkspace* workspace_ = nullptr;
    std::map<il::MapId,il::MapEdit> histories_;
    il::MapId selectedMap_=il::initialMapId;
    il::MapEdit* edits_=nullptr;
    QAction *events_=nullptr,*commonEvents_=nullptr,*database_=nullptr;
    QAction *startPosition_=nullptr,*character_=nullptr,*generator_=nullptr,*party_=nullptr,*encounters_=nullptr,*audio_=nullptr,*pictures_=nullptr,*vehicles_=nullptr;
    QAction *mapNew_=nullptr,*mapEdit_=nullptr,*mapCopy_=nullptr,*mapDelete_=nullptr;
    QAction *undo_ = nullptr, *redo_ = nullptr, *import_ = nullptr, *properties_ = nullptr, *artLibraries_ = nullptr, *tilesetProfiles_ = nullptr;
    QAction *save_ = nullptr, *saveAs_ = nullptr, *close_ = nullptr, *export_=nullptr;

    void refresh() {
        const bool open = document_.has_value();
        save_->setEnabled(open);
        saveAs_->setEnabled(open);
#ifdef Q_OS_WIN
        export_->setEnabled(open);
#else
        export_->setEnabled(false);
        export_->setToolTip("Windows export requires a staged Windows editor build.");
#endif
        close_->setEnabled(open);
        import_->setEnabled(open);
        artLibraries_->setEnabled(open);
        tilesetProfiles_->setEnabled(open);
        properties_->setEnabled(open);
        database_->setEnabled(open);
        events_->setEnabled(open);
        commonEvents_->setEnabled(open);
        workspace_->setEvents(open?document_->events:std::vector<il::MapEvent>{},selectedMap_);
        workspace_->setCollisionProperties(open?il::mapProperties(*document_,selectedMap_):il::TileProperties{});
        startPosition_->setEnabled(open);
        character_->setEnabled(open);
        generator_->setEnabled(open);
        party_->setEnabled(open);
        encounters_->setEnabled(open);
        audio_->setEnabled(open);
        pictures_->setEnabled(open);
        vehicles_->setEnabled(open);
        mapNew_->setEnabled(open);
        mapEdit_->setEnabled(open);
        mapCopy_->setEnabled(open);
        mapDelete_->setEnabled(open && selectedMap_!=il::initialMapId);
        undo_->setEnabled(edits_ && edits_->canUndo());
        redo_->setEnabled(edits_ && edits_->canRedo());
        workspace_->setProjectOpen(open);
        const auto title = open ? fromUtf8(document_->project.title) : QStringLiteral("No project");
        setWindowTitle(title + QStringLiteral("[*] - RPG Maker IL"));
        setWindowModified(dirty_);
        if (open) {
            statusBar()->showMessage((path_.isEmpty()?QStringLiteral("Unsaved project"):path_)+QStringLiteral(" | Tileset: ")+fromUtf8(il::tilesetName(*document_,il::mapTilesetId(*document_,selectedMap_))));
        } else {
            statusBar()->showMessage(QStringLiteral("Foundation build"));
        }
    }

    void adoptDocument(il::ProjectDocument next) {
        std::map<il::MapId,il::MapEdit> histories;
        histories.emplace(il::initialMapId,il::MapEdit(next.map));
        for(const auto& map:next.maps) histories.emplace(map.id,il::MapEdit(map.grid));
        workspace_->setEditor(nullptr);
        document_=std::move(next);
        histories_=std::move(histories);
        selectedMap_=il::initialMapId;
        edits_=&histories_.at(selectedMap_);
        workspace_->setEditor(edits_);
        rebuildMapTree();
    }
    void rebuildMapTree() {
        workspace_->setMapTree(document_?il::mapInfos(*document_):std::vector<il::MapInfo>{},selectedMap_);
    }
    void selectMap(il::MapId id) {
        const auto it=histories_.find(id);
        if(it==histories_.end()||!document_) return;
        try {
            auto images=MapWorkspace::decodeSheets(il::mapSheets(*document_,id));
            selectedMap_=id;edits_=&it->second;
            workspace_->setEditor(edits_);workspace_->setSheets(std::move(images));
            workspace_->selectMapItem(id);refresh();
        }catch(const std::exception& e){workspace_->selectMapItem(selectedMap_);showError("Cannot select map",e);}
    }
    void createDocument(const QString& title) {
        const auto bytes = title.toUtf8();
        il::Project p{std::string(bytes.constData(),static_cast<std::size_t>(bytes.size()))};
        auto error = il::validate(p);
        if (!error.empty()) throw std::invalid_argument(error);
        il::ProjectDocument next{p,il::MapGrid(p.width,p.height)};
        auto images=MapWorkspace::decodeSheets(il::mapSheets(next,il::initialMapId));
        adoptDocument(std::move(next));
        workspace_->setSheets(std::move(images));
        path_.clear();
        dirty_=true;
        refresh();
    }

    void readDocument(const QString& path) {
        auto next = il::loadProject(nativePath(path));
        MapWorkspace::decodeSheets(next.sheets);
        for(const auto& p:next.tilesetProfiles)MapWorkspace::decodeSheets(p.sheets);
        auto images=MapWorkspace::decodeSheets(il::mapSheets(next,il::initialMapId));
        adoptDocument(std::move(next));
        workspace_->setSheets(std::move(images));
        path_=path;
        dirty_=false;
        refresh();
    }

    il::ProjectDocument currentSnapshot() const {
        if (!document_) throw std::logic_error("No project open");
        auto snapshot=*document_;
        snapshot.map=histories_.at(il::initialMapId).grid();
        for(auto& map:snapshot.maps) map.grid=histories_.at(map.id).grid();
        return snapshot;
    }
    void writeDocument(const QString& path) {
        auto snapshot=currentSnapshot();
        il::saveProject(nativePath(path),snapshot);
        *document_=std::move(snapshot);
        path_=path;
        dirty_=false;
        refresh();
    }

    void mapDialog(bool editing,bool duplicate) {
        if(!document_ || !edits_) return;
        const auto infos=il::mapInfos(*document_);
        const auto current=std::find_if(infos.begin(),infos.end(),[&](const auto& info){return info.id==selectedMap_;});
        if(current==infos.end()) return;
        QDialog dialog(this);
        dialog.setWindowTitle(editing?"Map Properties":duplicate?"Duplicate Map":"New Map");
        auto* layout=new QVBoxLayout(&dialog);
        auto* form=new QFormLayout;
        layout->addLayout(form);
        auto* name=new QLineEdit(editing?fromUtf8(current->name):duplicate?fromUtf8(current->name)+" Copy":QStringLiteral("MAP%1").arg(document_->nextMapId,3,10,QChar('0')));
        name->setMaxLength(128);
        auto* width=new QSpinBox;auto* height=new QSpinBox;
        width->setRange(1,il::MapGrid::maxDimension);height->setRange(1,il::MapGrid::maxDimension);
        width->setValue(editing||duplicate?current->width:17);height->setValue(editing||duplicate?current->height:13);
        auto* parent=new QComboBox;
        parent->addItem("(Root)",static_cast<quint32>(0));
        for(const auto& info:infos) {
            if(editing && info.id==selectedMap_) continue;
            parent->addItem(fromUtf8(info.name),static_cast<quint32>(info.id));
        }
        const auto defaultParent=editing||duplicate?current->parent:selectedMap_;
        parent->setCurrentIndex(parent->findData(static_cast<quint32>(defaultParent)));
        parent->setEnabled(!(editing && selectedMap_==il::initialMapId));
        form->addRow("Name",name);form->addRow("Width",width);form->addRow("Height",height);form->addRow("Parent",parent);
        auto* buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel);
        layout->addWidget(buttons);
        connect(buttons,&QDialogButtonBox::accepted,&dialog,&QDialog::accept);
        connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
        if(dialog.exec()!=QDialog::Accepted) return;
        try {
            const auto label=name->text().trimmed().toUtf8().toStdString();
            const auto parentId=static_cast<il::MapId>(parent->currentData().toUInt());
            if(editing && (width->value()<current->width || height->value()<current->height) &&
                QMessageBox::question(this,"Crop map","Tiles outside the new dimensions will be removed. Continue?",
                    QMessageBox::Yes|QMessageBox::No,QMessageBox::No)!=QMessageBox::Yes) return;
            if(editing) changeMap(label,parentId,width->value(),height->value());
            else addMap(label,parentId,width->value(),height->value(),duplicate);
        } catch(const std::exception& error) {showError("Map operation failed",error);}
    }
    void addMap(const std::string& name,il::MapId parent,int width,int height,bool duplicate) {
        const auto id=document_->nextMapId;
        auto infos=il::mapInfos(*document_);
        infos.push_back({id,parent,name,width,height});
        il::validateMapCatalog(infos,id+1);
        auto grid=duplicate?il::resizeMap(edits_->grid(),width,height):il::MapGrid(width,height);
        auto record=il::MapRecord{id,parent,name,grid};
        histories_.emplace(id,il::MapEdit(grid));
        const auto inherited=il::mapTilesetId(*document_,selectedMap_);
        try {
            document_->maps.push_back(std::move(record));
            il::assignMapTileset(*document_,id,inherited);
        }catch(...) {
            if(!document_->maps.empty()&&document_->maps.back().id==id)document_->maps.pop_back();
            document_->mapTilesets.erase(id);histories_.erase(id);throw;
        }
        document_->nextMapId=id+1;
        dirty_=true;
        selectedMap_=id;
        rebuildMapTree();
        selectMap(id);
    }
    void changeMap(const std::string& name,il::MapId parent,int width,int height) {
        auto infos=il::mapInfos(*document_);
        for(auto& info:infos) if(info.id==selectedMap_) {info.name=name;info.parent=parent;info.width=width;info.height=height;}
        il::validateMapCatalog(infos,document_->nextMapId);
        il::validateEvents(document_->events,infos,document_->commonEvents);
        if(document_->playerStart && document_->playerStart->map==selectedMap_ &&
           (document_->playerStart->cell.x>=width || document_->playerStart->cell.y>=height))
            throw std::invalid_argument("Move the player start before cropping this map");
        const bool resized=width!=edits_->grid().width() || height!=edits_->grid().height();
        auto grid=il::resizeMap(edits_->grid(),width,height);
        if(selectedMap_==il::initialMapId) {
            document_->initialMapName=name;
            document_->project.width=width;document_->project.height=height;
            document_->map=grid;
        } else {
            for(auto& map:document_->maps) if(map.id==selectedMap_) {map.name=name;map.parent=parent;map.grid=grid;break;}
        }
        if(resized) {workspace_->setEditor(nullptr);*edits_=il::MapEdit(std::move(grid));workspace_->setEditor(edits_);}
        dirty_=true;
        rebuildMapTree();refresh();
    }
    void deleteMap() {
        if(!document_ || selectedMap_==il::initialMapId) return;
        if(document_->playerStart && document_->playerStart->map==selectedMap_) {
            QMessageBox::warning(this,"Delete map","Move the player start to another map first.");return;
        }
        for(const auto& v:document_->vehicles)if(v.start.map==selectedMap_){QMessageBox::warning(this,"Delete map","Move vehicle starts to another map first.");return;}
        if(il::commonReferencesMap(document_->commonEvents,selectedMap_)){
            QMessageBox::warning(this,"Delete map","Remove incoming common event transfers first.");return;
        }
        for(const auto& event:document_->events)if(il::eventReferencesMap(event,selectedMap_)){
            QMessageBox::warning(this,"Delete map","Remove events and incoming transfers first.");return;
        }
        for(const auto& map:document_->maps) if(map.parent==selectedMap_) {
            QMessageBox::warning(this,"Delete map","Move or delete child maps first.");return;
        }
        if(QMessageBox::question(this,"Delete map","Delete the selected map permanently?",
            QMessageBox::Yes|QMessageBox::No,QMessageBox::No)!=QMessageBox::Yes) return;
        removeLeafMap(selectedMap_);
    }
    void removeLeafMap(il::MapId id) {
        if(!document_ || id==il::initialMapId) throw std::invalid_argument("Cannot remove initial map");
        if(document_->playerStart && document_->playerStart->map==id) throw std::invalid_argument("Map contains player start");
        for(const auto& v:document_->vehicles)if(v.start.map==id)throw std::invalid_argument("Map contains vehicle start");
        if(il::commonReferencesMap(document_->commonEvents,id))throw std::invalid_argument("Map referenced by common events");
        for(const auto& e:document_->events)if(il::eventReferencesMap(e,id))throw std::invalid_argument("Map is referenced by events");
        for(const auto& map:document_->maps) if(map.parent==id) throw std::invalid_argument("Map has children");
        const auto it=std::find_if(document_->maps.begin(),document_->maps.end(),[&](const auto& map){return map.id==id;});
        if(it==document_->maps.end()) throw std::invalid_argument("Unknown map");
        const auto parent=it->parent;
        workspace_->setEditor(nullptr);
        document_->encounters.erase(std::remove_if(document_->encounters.begin(),document_->encounters.end(),[&](const auto& t){return t.map==id;}),document_->encounters.end());
        document_->mapTilesets.erase(id);document_->maps.erase(it);histories_.erase(id);
        dirty_=true;
        selectedMap_=parent?parent:il::initialMapId;
        rebuildMapTree();
        selectMap(selectedMap_);
    }

    void showError(const QString& caption,const std::exception& error) {
        QMessageBox::critical(this,caption,QString::fromUtf8(error.what()));
    }

    bool saveProject(bool choosePath) {
        if (!document_) return false;
        auto target=path_;
        if (choosePath || target.isEmpty()) {
            target=QFileDialog::getSaveFileName(this,QStringLiteral("Save Project"),
                target,QStringLiteral("RPG Maker IL Project (*.ilproject)"),
                nullptr,QFileDialog::DontConfirmOverwrite);
            if (target.isEmpty()) return false;
            if (!target.endsWith(QStringLiteral(".ilproject"),Qt::CaseInsensitive))
                target += QStringLiteral(".ilproject");
            if (QFileInfo::exists(target) &&
                QMessageBox::question(this,QStringLiteral("Replace file"),
                    QStringLiteral("The project file already exists. Replace it?"),
                    QMessageBox::Yes | QMessageBox::No,QMessageBox::No)!=QMessageBox::Yes)
                return false;
        }
        try { writeDocument(target); return true; }
        catch (const std::exception& error) { showError(QStringLiteral("Save failed"),error); return false; }
    }

    bool confirmDiscard() {
        if (!dirty_) return true;
        const auto answer=QMessageBox::warning(this,QStringLiteral("Unsaved changes"),
            QStringLiteral("Save the current project before continuing?"),
            QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel,QMessageBox::Save);
        if (answer==QMessageBox::Save) return saveProject(false);
        return answer==QMessageBox::Discard;
    }

    void newProject() {
        bool ok=false;
        auto title=QInputDialog::getText(this,QStringLiteral("New Project"),QStringLiteral("Game title:"),
            QLineEdit::Normal,QStringLiteral("New Game"),&ok).trimmed();
        if (!ok || title.isEmpty() || !confirmDiscard()) return;
        try { createDocument(title); }
        catch (const std::exception& error) { showError(QStringLiteral("New project failed"),error); }
    }

    static QString alphaExamplePath() {
        return QDir(QCoreApplication::applicationDirPath()).filePath("examples/vale-das-aguas.ilproject");
    }
    void openAlphaExample() {
        readDocument(alphaExamplePath());
        // The bundled template is read-only in normal use: edits and F12
        // require saving a separate copy, protecting the original example.
        path_.clear();
        dirty_=true;
        refresh();
    }
    void openProject() {
        const auto target=QFileDialog::getOpenFileName(this,QStringLiteral("Open Project"),
            path_,QStringLiteral("RPG Maker IL Project (*.ilproject)"));
        if (target.isEmpty() || !confirmDiscard()) return;
        try { readDocument(target); }
        catch (const std::exception& error) { showError(QStringLiteral("Open failed"),error); }
    }

    void editTilesetProfiles() {
        if(!document_)return;
        try {
            auto staged=*document_;
            const auto currentMap=selectedMap_;
            QDialog dialog(this);dialog.setWindowTitle("Tileset Profiles");dialog.resize(560,420);
            auto* layout=new QVBoxLayout(&dialog);
            auto* info=new QLabel(&dialog);info->setTextFormat(Qt::PlainText);info->setWordWrap(true);layout->addWidget(info);
            auto* list=new QListWidget(&dialog);layout->addWidget(list,1);
            auto* actions=new QHBoxLayout();
            auto* create=new QPushButton("New empty");auto* duplicate=new QPushButton("Duplicate");
            auto* rename=new QPushButton("Rename");auto* remove=new QPushButton("Delete");
            for(auto* b:{create,duplicate,rename,remove})actions->addWidget(b);layout->addLayout(actions);
            auto* assign=new QPushButton("Assign selected profile to current map",&dialog);layout->addWidget(assign);
            auto* note=new QLabel("Each profile has its own sheets and tile properties. Assigning a different profile preserves map tile IDs, but may change graphics and passage.",&dialog);
            note->setWordWrap(true);layout->addWidget(note);
            auto* buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel,&dialog);layout->addWidget(buttons);
            buttons->button(QDialogButtonBox::Ok)->setText("Apply changes");buttons->button(QDialogButtonBox::Ok)->setEnabled(false);
            bool changed=false;
            auto selected=[&]()->il::TilesetId{
                auto* item=list->currentItem();return item?static_cast<il::TilesetId>(item->data(Qt::UserRole).toUInt()):il::defaultTilesetId;
            };
            auto rebuild=[&](il::TilesetId focus){
                list->clear();
                const auto active=il::mapTilesetId(staged,currentMap);
                info->setText(QString("Map %1 — assigned: %2").arg(currentMap).arg(fromUtf8(il::tilesetName(staged,active))));
                auto add=[&](il::TilesetId id,const std::string& name){
                    std::size_t count=0;
                    for(const auto& m:il::mapInfos(staged))if(il::mapTilesetId(staged,m.id)==id)++count;
                    auto* item=new QListWidgetItem(QString("%1: %2 (%3 maps)%4").arg(id).arg(fromUtf8(name)).arg(static_cast<int>(count)).arg(id==active?" [assigned]":""),list);
                    item->setData(Qt::UserRole,static_cast<quint32>(id));if(id==focus)list->setCurrentItem(item);
                };
                add(il::defaultTilesetId,"Default");
                for(const auto& p:staged.tilesetProfiles)add(p.id,p.name);
                if(!list->currentItem())list->setCurrentRow(0);
            };
            auto edit=[&](auto operation){
                try{
                    const auto focus=operation();il::validateMapTilesets(staged);
                    changed=true;buttons->button(QDialogButtonBox::Ok)->setEnabled(true);rebuild(focus);
                }catch(const std::exception& e){QMessageBox::warning(&dialog,"Tileset Profiles",QString::fromUtf8(e.what()));}
            };
            auto nameFor=[&](const QString& initial)->std::optional<std::string>{
                bool ok=false;const auto choice=QInputDialog::getText(&dialog,"Profile name","Name",QLineEdit::Normal,initial,&ok).trimmed();
                if(!ok||choice.isEmpty())return {};return choice.toUtf8().toStdString();
            };
            connect(create,&QPushButton::clicked,&dialog,[&]{
                if(auto name=nameFor("New tileset"))edit([&]{return il::createTilesetProfile(staged,*name);});
            });
            connect(duplicate,&QPushButton::clicked,&dialog,[&]{
                const auto id=selected();if(auto name=nameFor(fromUtf8(il::tilesetName(staged,id))+" Copy"))
                    edit([&]{return il::createTilesetProfile(staged,*name,true,id);});
            });
            connect(rename,&QPushButton::clicked,&dialog,[&]{
                const auto id=selected();if(!id)return;if(auto name=nameFor(fromUtf8(il::tilesetName(staged,id))))
                    edit([&]{il::renameTilesetProfile(staged,id,*name);return id;});
            });
            connect(remove,&QPushButton::clicked,&dialog,[&]{
                const auto id=selected();if(!id)return;
                if(QMessageBox::question(&dialog,"Delete profile","Delete this unused profile and its sheets?",QMessageBox::Yes|QMessageBox::No,QMessageBox::No)!=QMessageBox::Yes)return;
                edit([&]{il::removeTilesetProfile(staged,id);return il::mapTilesetId(staged,currentMap);});
            });
            connect(assign,&QPushButton::clicked,&dialog,[&]{
                const auto id=selected();if(id==il::mapTilesetId(staged,currentMap))return;
                if(QMessageBox::question(&dialog,"Assign profile","The map's tile IDs stay unchanged. Graphics and collisions may change. Continue?",QMessageBox::Yes|QMessageBox::No,QMessageBox::No)!=QMessageBox::Yes)return;
                edit([&]{il::assignMapTileset(staged,currentMap,id);return id;});
            });
            connect(buttons,&QDialogButtonBox::accepted,&dialog,&QDialog::accept);
            connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
            rebuild(il::mapTilesetId(staged,currentMap));
            if(dialog.exec()!=QDialog::Accepted||!changed)return;
            auto images=MapWorkspace::decodeSheets(il::mapSheets(staged,currentMap));
            auto snapshot=staged;snapshot.map=histories_.at(il::initialMapId).grid();
            for(auto& m:snapshot.maps)m.grid=histories_.at(m.id).grid();
            il::encodeProject(snapshot);
            *document_=std::move(snapshot);workspace_->setSheets(std::move(images));dirty_=true;refresh();
        }catch(const std::exception& e){showError("Tileset Profiles",e);}
    }

    void importTileset() {
        if (!document_) return;
        bool ok=false;
        const QStringList slotsList{"B","C","D","E","A2 (Ground)","A1 (Animation)","A3 (Buildings)","A4 (Walls)","A5 (Normal)"};
        const auto selected=QInputDialog::getItem(this,"Import Tileset","Tileset tab:",slotsList,0,false,&ok);
        if (!ok) return;
        const int slot=slotsList.indexOf(selected);
        if (slot<0 || slot>=static_cast<int>(il::TilesetSheets{}.size())) return;
        const auto path=QFileDialog::getOpenFileName(this,"Import Tileset PNG",{}, "PNG image (*.png)");
        if (path.isEmpty()) return;
        try {
            QFile file(path);
            if (!file.open(QIODevice::ReadOnly) || file.size()>static_cast<qint64>(il::maxTilesetBytes))
                throw std::runtime_error("Cannot read PNG or file exceeds 2 MiB");
            const auto bytes=file.read(static_cast<qint64>(il::maxTilesetBytes)+1);
            if (bytes.isEmpty() || file.error()!=QFileDevice::NoError || !file.atEnd())
                throw std::runtime_error("Cannot read complete PNG");
            const auto profile=il::mapTilesetId(*document_,selectedMap_);
            auto staged=*document_;
            staged.map=histories_.at(il::initialMapId).grid();
            for(auto& m:staged.maps)m.grid=histories_.at(m.id).grid();
            auto& next=il::tilesetSheets(staged,profile);
            next[slot]=std::string(bytes.constData(),static_cast<std::size_t>(bytes.size()));
            il::encodeProject(staged);
            auto images=MapWorkspace::decodeSheets(next);
            if (!il::tilesetSheets(*document_,profile)[slot].empty() &&
                QMessageBox::question(this,"Replace tileset",
                    "Existing tiles using this sheet will use the replacement image. Continue?",
                    QMessageBox::Yes|QMessageBox::No,QMessageBox::No)!=QMessageBox::Yes) return;
            il::tilesetSheets(*document_,profile)=std::move(next);
            workspace_->setSheets(std::move(images));
            dirty_=true;
            refresh();
        } catch (const std::exception& error) { showError("Tileset import failed",error); }
    }

    void editVehicles(){
        if(!document_)return;
        QDialog dialog(this);dialog.setWindowTitle("Vehicles");dialog.resize(660,480);
        auto* layout=new QVBoxLayout(&dialog);auto* form=new QFormLayout;layout->addLayout(form);
        const auto infos=il::mapInfos(*document_);
        std::array<QComboBox*,3> maps{};std::array<QSpinBox*,3> xs{},ys{},speed{};
        std::array<std::string,3> pngs{};const char* labels[]={"Boat","Ship","Airship"};
        for(int i=0;i<3;++i){
            auto* widget=new QWidget;auto* box=new QFormLayout(widget);
            maps[i]=new QComboBox;maps[i]->addItem("(Disabled)",0u);
            for(const auto& map:infos)maps[i]->addItem(fromUtf8(map.name),static_cast<quint32>(map.id));
            xs[i]=new QSpinBox;ys[i]=new QSpinBox;speed[i]=new QSpinBox;speed[i]->setRange(80,2000);speed[i]->setValue(i==0?160:i==1?120:80);
            auto update=[&,i]{
                const auto id=maps[i]->currentData().toUInt();const auto it=std::find_if(infos.begin(),infos.end(),[&](const auto& m){return m.id==id;});
                xs[i]->setRange(0,it==infos.end()?0:it->width-1);ys[i]->setRange(0,it==infos.end()?0:it->height-1);
            };
            connect(maps[i],&QComboBox::currentIndexChanged,&dialog,[update](int){update();});update();
            for(const auto& v:document_->vehicles)if(static_cast<int>(v.kind)==i){
                maps[i]->setCurrentIndex(maps[i]->findData(static_cast<quint32>(v.start.map)));xs[i]->setValue(v.start.cell.x);ys[i]->setValue(v.start.cell.y);speed[i]->setValue(v.motionMs);pngs[i]=v.png;
            }
            auto* row=new QWidget;auto* horizontal=new QHBoxLayout(row);horizontal->setContentsMargins(0,0,0,0);
            horizontal->addWidget(xs[i]);horizontal->addWidget(ys[i]);horizontal->addWidget(speed[i]);
            auto* image=new QPushButton(pngs[i].empty()?"Import 3x4 PNG":"Replace PNG");auto* clear=new QPushButton("Clear");
            auto* images=new QWidget;auto* imageRow=new QHBoxLayout(images);imageRow->setContentsMargins(0,0,0,0);imageRow->addWidget(image);imageRow->addWidget(clear);
            connect(image,&QPushButton::clicked,&dialog,[&,i,image]{
                const auto path=QFileDialog::getOpenFileName(&dialog,"Vehicle Sprite",{},"PNG (*.png)");if(path.isEmpty())return;
                try{QFile file(path);if(!file.open(QIODevice::ReadOnly)||file.size()>static_cast<qint64>(il::maxTilesetBytes))throw std::invalid_argument("Invalid file size");
                    const auto bytes=file.readAll();std::string png(bytes.constData(),static_cast<std::size_t>(bytes.size()));il::characterSheetSize(png);
                    if(QImage::fromData(bytes,"PNG").isNull())throw std::invalid_argument("Invalid PNG");
                    pngs[i]=std::move(png);image->setText("Replace PNG");
                }catch(const std::exception& error){QMessageBox::warning(&dialog,"Vehicle",QString::fromUtf8(error.what()));}
            });
            connect(clear,&QPushButton::clicked,&dialog,[&,i,image]{pngs[i].clear();image->setText("Import 3x4 PNG");});
            box->addRow("Start map",maps[i]);box->addRow("X / Y / motion ms",row);box->addRow("Sprite",images);form->addRow(labels[i],widget);
        }
        auto* note=new QLabel("Configure Navigation surface in Tileset Properties. Boat: shallow water. Ship: shallow or deep. Waterfalls block vessels. Airship lands on walkable land unless landing is disabled. Legacy tags 1/2 still work.");note->setWordWrap(true);layout->addWidget(note);
        auto* buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel);layout->addWidget(buttons);
        connect(buttons,&QDialogButtonBox::accepted,&dialog,&QDialog::accept);connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
        if(dialog.exec()!=QDialog::Accepted)return;
        std::vector<il::VehicleDefinition> next;
        for(int i=0;i<3;++i)if(const auto map=maps[i]->currentData().toUInt())next.push_back({static_cast<il::VehicleKind>(i),{map,{xs[i]->value(),ys[i]->value()}},std::move(pngs[i]),speed[i]->value()});
        try{
            il::validateVehicles(next,infos);
            for(const auto& v:next){
                const auto& grid=histories_.at(v.start.map).grid();
                const auto& props=il::mapProperties(*document_,v.start.map);
                const bool valid=v.kind==il::VehicleKind::Airship?
                    il::landTerrain(grid,props,v.start.cell)&&il::navigationSurface(grid,props,v.start.cell.x,v.start.cell.y)!=il::Navigation::NoLanding:
                    il::vehicleTerrain(v.kind,grid,props,v.start.cell);
                if(!valid)throw std::invalid_argument(std::string(labels[static_cast<int>(v.kind)])+" start is not on a suitable navigation surface.");
            }
            document_->vehicles=std::move(next);dirty_=true;refresh();
        }catch(const std::exception& error){QMessageBox::warning(this,"Vehicles",QString::fromUtf8(error.what()));}
    }
    void editPictures(){
        if(!document_)return;auto staged=document_->pictures;
        QDialog dialog(this);dialog.setWindowTitle("Picture Library");dialog.resize(700,480);
        auto* layout=new QVBoxLayout(&dialog);auto* content=new QHBoxLayout;layout->addLayout(content,1);
        auto* list=new QListWidget;content->addWidget(list,1);auto* preview=new QLabel;preview->setFixedSize(300,260);preview->setAlignment(Qt::AlignCenter);content->addWidget(preview);
        auto refreshPreview=[&]{
            const int index=list->currentRow();preview->clear();
            if(index<0 || static_cast<std::size_t>(index)>=staged.size())return;
            const auto& png=staged[index].png;
            auto image=QImage::fromData(reinterpret_cast<const uchar*>(png.data()),static_cast<qsizetype>(png.size()),"PNG");
            if(!image.isNull())preview->setPixmap(QPixmap::fromImage(image).scaled(preview->size(),Qt::KeepAspectRatio,Qt::SmoothTransformation));
        };
        auto rebuild=[&]{list->clear();for(const auto& p:staged)list->addItem(QStringLiteral("%1: %2").arg(p.id).arg(fromUtf8(p.name)));if(!staged.empty())list->setCurrentRow(0);refreshPreview();};
        connect(list,&QListWidget::currentRowChanged,&dialog,[&](int){refreshPreview();});
        auto* row=new QHBoxLayout;layout->addLayout(row);auto* import=new QPushButton("Import PNG");auto* remove=new QPushButton("Delete");row->addWidget(import);row->addWidget(remove);
        connect(import,&QPushButton::clicked,&dialog,[&]{
            const auto path=QFileDialog::getOpenFileName(&dialog,"Import Picture",{},"PNG (*.png)");if(path.isEmpty())return;
            try{
                QFile file(path);if(!file.open(QIODevice::ReadOnly)||file.size()>static_cast<qint64>(il::maxPictureAssetBytes))throw std::invalid_argument("PNG too large or unreadable");
                const auto bytes=file.read(static_cast<qint64>(il::maxPictureAssetBytes)+1);
                int id=1;while(il::findPicture(staged,id))++id;
                auto next=staged;next.push_back({id,QFileInfo(path).completeBaseName().toUtf8().toStdString(),std::string(bytes.constData(),static_cast<std::size_t>(bytes.size()))});
                il::validatePictures(next);
                if(QImage::fromData(bytes,"PNG").isNull())throw std::invalid_argument("Invalid PNG pixels");
                staged=std::move(next);rebuild();list->setCurrentRow(static_cast<int>(staged.size()-1));
            }catch(const std::exception& e){QMessageBox::warning(&dialog,"Pictures",QString::fromUtf8(e.what()));}
        });
        auto* portrait=new QPushButton("Generate Portrait...");row->insertWidget(1,portrait);
        connect(portrait,&QPushButton::clicked,&dialog,[&]{
            std::vector<il::character::Design> designs;QStringList names;
            auto add=[&](const QString& name,const std::string& png){
                if(const auto design=il::character::readDesign(png)){names.push_back(name);designs.push_back(*design);}
            };
            add("Player",document_->characterPng);
            for(const auto& actor:document_->database.actors)add(QStringLiteral("Actor %1: %2").arg(actor.id).arg(fromUtf8(actor.name)),actor.characterPng);
            for(const auto& event:document_->events)for(std::size_t i=0;i<event.pages.size();++i)
                add(QStringLiteral("Event %1: %2 / page %3").arg(event.id).arg(fromUtf8(event.name)).arg(static_cast<int>(i+1)),event.pages[i].spritePng);
            if(names.isEmpty()){QMessageBox::information(&dialog,"Portrait","Create a character with the generator first.");return;}
            bool ok=false;const auto selected=QInputDialog::getItem(&dialog,"Portrait","Character",names,0,false,&ok);if(!ok)return;
            const QStringList expressions{"Neutral","Happy","Angry","Sad","Surprised"};
            const auto face=QInputDialog::getItem(&dialog,"Portrait","Expression",expressions,0,false,&ok);if(!ok)return;
            const auto name=QInputDialog::getText(&dialog,"Portrait","Picture name",QLineEdit::Normal,selected+" - "+face,&ok).trimmed();
            if(!ok||name.isEmpty())return;
            try{
                const auto png=il::character::encodePortrait(designs.at(static_cast<std::size_t>(names.indexOf(selected))),static_cast<il::character::Expression>(expressions.indexOf(face)));
                int id=1;while(il::findPicture(staged,id))++id;
                auto next=staged;next.push_back({id,name.toUtf8().toStdString(),png});il::validatePictures(next);
                staged=std::move(next);rebuild();list->setCurrentRow(static_cast<int>(staged.size()-1));
            }catch(const std::exception& e){QMessageBox::warning(&dialog,"Portrait",QString::fromUtf8(e.what()));}
        });
        connect(remove,&QPushButton::clicked,&dialog,[&]{const int i=list->currentRow();if(i>=0){staged.erase(staged.begin()+i);rebuild();}});
        layout->addWidget(new QLabel("PNG up to 2048 x 2048; 2 MiB per image and 4 MiB combined."));
        auto* buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel);layout->addWidget(buttons);
        connect(buttons,&QDialogButtonBox::accepted,&dialog,&QDialog::accept);connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
        rebuild();if(dialog.exec()!=QDialog::Accepted)return;
        auto old=std::move(document_->pictures);document_->pictures=std::move(staged);
        try{il::validateRpgReferences(*document_);dirty_=true;refresh();}
        catch(const std::exception& e){document_->pictures=std::move(old);QMessageBox::warning(this,"Pictures",QString::fromUtf8(e.what()));}
    }
    void editAudio(){
        if(!document_)return;
        auto staged=document_->audio;
        QDialog dialog(this);dialog.setWindowTitle("Audio Library");dialog.resize(600,500);
        auto* layout=new QVBoxLayout(&dialog);auto* list=new QListWidget;layout->addWidget(list,1);
        auto* row=new QHBoxLayout;layout->addLayout(row);
        auto* import=new QPushButton("Import WAV");auto* remove=new QPushButton("Delete");
        row->addWidget(import);row->addWidget(remove);
        auto* form=new QFormLayout;layout->addLayout(form);
        std::array<QComboBox*,4> music{};
        const char* labels[]={"Title BGM","Map BGM","Battle BGM","Game Over BGM"};
        for(std::size_t i=0;i<4;++i){music[i]=new QComboBox;form->addRow(labels[i],music[i]);}
        auto sync=[&]{for(std::size_t i=0;i<4;++i)staged.sceneMusic[i]=music[i]->currentData().toInt();};
        auto rebuild=[&]{
            list->clear();
            for(const auto& clip:staged.clips)list->addItem(QStringLiteral("%1: %2 (%3 KiB)").arg(clip.id).arg(fromUtf8(clip.name)).arg(static_cast<int>(clip.wav.size()/1024)));
            for(std::size_t i=0;i<4;++i){
                music[i]->clear();music[i]->addItem("(None)",0);
                for(const auto& clip:staged.clips)music[i]->addItem(fromUtf8(clip.name),clip.id);
                music[i]->setCurrentIndex(music[i]->findData(staged.sceneMusic[i]));
            }
        };
        connect(import,&QPushButton::clicked,&dialog,[&]{
            const auto path=QFileDialog::getOpenFileName(&dialog,"Import WAV",{},"WAV (*.wav)");if(path.isEmpty())return;
            try{
                sync();QFile file(path);
                if(!file.open(QIODevice::ReadOnly)||file.size()>static_cast<qint64>(il::maxAudioClipBytes))throw std::invalid_argument("WAV too large or unreadable");
                const auto bytes=file.read(static_cast<qint64>(il::maxAudioClipBytes)+1);
                int id=1;while(il::findAudio(staged,id))++id;
                auto next=staged;next.clips.push_back({id,QFileInfo(path).completeBaseName().toUtf8().toStdString(),std::string(bytes.constData(),static_cast<std::size_t>(bytes.size()))});
                il::validateAudio(next);staged=std::move(next);rebuild();
            }catch(const std::exception& e){QMessageBox::warning(&dialog,"Audio",QString::fromUtf8(e.what()));}
        });
        connect(remove,&QPushButton::clicked,&dialog,[&]{
            const int i=list->currentRow();if(i<0)return;sync();
            const int id=staged.clips[i].id;
            for(auto& musicId:staged.sceneMusic)if(musicId==id)musicId=0;
            staged.clips.erase(staged.clips.begin()+i);rebuild();
        });
        layout->addWidget(new QLabel("PCM 16-bit WAV, mono/stereo, 8-48 kHz. 2 MiB per clip; 4 MiB total."));
        auto* buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel);layout->addWidget(buttons);
        connect(buttons,&QDialogButtonBox::accepted,&dialog,&QDialog::accept);
        connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
        rebuild();if(dialog.exec()!=QDialog::Accepted)return;sync();
        auto old=std::move(document_->audio);document_->audio=std::move(staged);
        try{il::validateRpgReferences(*document_);dirty_=true;refresh();}
        catch(const std::exception& e){document_->audio=std::move(old);QMessageBox::warning(this,"Audio",QString::fromUtf8(e.what()));}
    }
    void editEncounters(){
        if(!document_)return;
        auto next=document_->encounters;
        auto it=std::find_if(next.begin(),next.end(),[&](const auto& t){return t.map==selectedMap_;});
        il::EncounterTable table=it==next.end()?il::EncounterTable{selectedMap_,30,{}}:*it;
        QDialog dialog(this);dialog.setWindowTitle("Map Encounters");dialog.resize(620,480);
        auto* layout=new QVBoxLayout(&dialog);auto* form=new QFormLayout;layout->addLayout(form);
        auto* steps=new QSpinBox;steps->setRange(1,999);steps->setValue(table.steps);form->addRow("Average steps",steps);
        std::array<QComboBox*,il::maxEncounterEntries> troops{};
        std::array<QSpinBox*,il::maxEncounterEntries> regions{},weights{};
        for(std::size_t i=0;i<troops.size();++i){
            auto* row=new QWidget;auto* rowLayout=new QHBoxLayout(row);rowLayout->setContentsMargins(0,0,0,0);
            troops[i]=new QComboBox;troops[i]->addItem("(None)",0u);
            for(const auto& troop:document_->database.troops)troops[i]->addItem(fromUtf8(troop.name),static_cast<quint32>(troop.id));
            regions[i]=new QSpinBox;regions[i]->setRange(0,255);regions[i]->setPrefix("Region ");
            weights[i]=new QSpinBox;weights[i]->setRange(1,999);weights[i]->setValue(10);weights[i]->setPrefix("Weight ");
            if(i<table.entries.size()){troops[i]->setCurrentIndex(troops[i]->findData(static_cast<quint32>(table.entries[i].troopId)));regions[i]->setValue(table.entries[i].region);weights[i]->setValue(table.entries[i].weight);}
            rowLayout->addWidget(troops[i]);rowLayout->addWidget(regions[i]);rowLayout->addWidget(weights[i]);form->addRow(QString::number(i+1),row);
        }
        layout->addWidget(new QLabel("Region 0 = any region. Empty rows are ignored."));
        auto* buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel);layout->addWidget(buttons);
        connect(buttons,&QDialogButtonBox::accepted,&dialog,&QDialog::accept);
        connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
        if(dialog.exec()!=QDialog::Accepted)return;
        table.steps=steps->value();table.entries.clear();
        for(std::size_t i=0;i<troops.size();++i)if(const auto id=troops[i]->currentData().toUInt())table.entries.push_back({id,regions[i]->value(),weights[i]->value()});
        if(it!=next.end())next.erase(it);
        if(!table.entries.empty())next.push_back(std::move(table));
        try{il::validateEncounters(next,il::mapInfos(*document_),document_->database);document_->encounters=std::move(next);dirty_=true;refresh();}
        catch(const std::exception& e){QMessageBox::warning(this,"Encounters",QString::fromUtf8(e.what()));}
    }
    void editStartingParty(){
        if(!document_)return;
        QDialog dialog(this);dialog.setWindowTitle("Starting Party");
        auto* layout=new QVBoxLayout(&dialog);auto* form=new QFormLayout;layout->addLayout(form);
        const auto ids=il::initialParty(*document_);
        std::array<QComboBox*,4> partySlots{};
        for(std::size_t i=0;i<partySlots.size();++i){
            auto* box=new QComboBox;partySlots[i]=box;box->addItem("(Empty)",0u);
            for(const auto& actor:document_->database.actors)
                box->addItem(fromUtf8(actor.name),static_cast<quint32>(actor.id));
            if(i<ids.size())box->setCurrentIndex(box->findData(static_cast<quint32>(ids[i])));
            form->addRow(QStringLiteral("Member %1").arg(static_cast<int>(i+1)),box);
        }
        auto* buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel);layout->addWidget(buttons);
        connect(buttons,&QDialogButtonBox::accepted,&dialog,&QDialog::accept);
        connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
        if(dialog.exec()!=QDialog::Accepted)return;
        std::vector<il::RecordId> next;
        for(auto* box:partySlots)if(const auto id=box->currentData().toUInt()){
            if(std::find(next.begin(),next.end(),id)!=next.end()){
                QMessageBox::warning(this,"Starting Party","An actor cannot appear twice.");return;
            }
            next.push_back(id);
        }
        document_->startingParty=std::move(next);dirty_=true;refresh();
    }
    void setPlayerStart() {
        if(!document_ || !edits_) return;
        QDialog dialog(this);dialog.setWindowTitle("Player Start");
        auto* layout=new QVBoxLayout(&dialog);
        auto* form=new QFormLayout;layout->addLayout(form);
        auto* x=new QSpinBox;auto* y=new QSpinBox;
        x->setRange(0,edits_->grid().width()-1);y->setRange(0,edits_->grid().height()-1);
        if(document_->playerStart && document_->playerStart->map==selectedMap_) {
            x->setValue(document_->playerStart->cell.x);y->setValue(document_->playerStart->cell.y);
        } else if(auto spawn=il::findSpawn(edits_->grid(),il::mapProperties(*document_,selectedMap_))) {x->setValue(spawn->x);y->setValue(spawn->y);}
        form->addRow("Map",new QLabel(QString::number(selectedMap_)));
        form->addRow("X",x);form->addRow("Y",y);
        auto* buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel);
        layout->addWidget(buttons);
        connect(buttons,&QDialogButtonBox::accepted,&dialog,&QDialog::accept);
        connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
        if(dialog.exec()!=QDialog::Accepted)return;
        bool passable=false;
        for(auto dir:{il::Direction::Down,il::Direction::Left,il::Direction::Right,il::Direction::Up})
            if(il::tilePassable(edits_->grid(),il::mapProperties(*document_,selectedMap_),x->value(),y->value(),dir))passable=true;
        if(!passable){QMessageBox::warning(this,"Player Start","Choose a passable tile.");return;}
        document_->playerStart=il::PlayerStart{selectedMap_,{x->value(),y->value()}};
        dirty_=true;refresh();
    }
    void importPlayerSprite() {
        if(!document_)return;
        const auto path=QFileDialog::getOpenFileName(this,"Import Player Sprite (3 x 4)",{}, "PNG image (*.png)");
        if(path.isEmpty())return;
        try {
            QFile file(path);
            if(!file.open(QIODevice::ReadOnly) || file.size()>static_cast<qint64>(il::maxTilesetBytes))
                throw std::runtime_error("Cannot read PNG or file exceeds 2 MiB");
            const auto bytes=file.read(static_cast<qint64>(il::maxTilesetBytes)+1);
            if(bytes.isEmpty() || file.error()!=QFileDevice::NoError || !file.atEnd())
                throw std::runtime_error("Cannot read complete PNG");
            const std::string png(bytes.constData(),static_cast<std::size_t>(bytes.size()));
            const auto size=il::characterSheetSize(png);
            const auto image=QImage::fromData(bytes,"PNG");
            if(image.isNull() || image.width()!=size.width || image.height()!=size.height)
                throw std::invalid_argument("Cannot decode player PNG");
            document_->characterPng=png;dirty_=true;refresh();
        } catch(const std::exception& error){showError("Player sprite import failed",error);}
    }
    il::GameExportResult exportGame(const QString& destination) const {
        const auto source=QDir(QCoreApplication::applicationDirPath()).filePath("runtime-template");
        return il::exportWindowsGame(currentSnapshot(),nativePath(source),nativePath(destination));
    }
    void exportGameDialog() {
        if(!document_)return;
        const auto parent=QFileDialog::getExistingDirectory(this,"Choose parent folder for exported game");
        if(parent.isEmpty())return;
        bool ok=false;
        const auto name=QInputDialog::getText(this,"Export Windows Game","Name of new game folder:",
                       QLineEdit::Normal,"Game",&ok).trimmed();
        if(!ok)return;
        const auto invalid=QStringLiteral("<>:\"/\\|?*");
        const auto base=name.section('.',0,0).toUpper();
        const bool reserved=base=="CON"||base=="PRN"||base=="AUX"||base=="NUL"||
             ((base.startsWith("COM")||base.startsWith("LPT"))&&base.size()==4&&base.back().unicode()>='1'&&base.back().unicode()<='9');
        if(name.isEmpty()||name.size()>100||name.endsWith('.')||reserved||
           std::any_of(name.begin(),name.end(),[&](QChar c){return c.unicode()<32||invalid.contains(c);})){
            QMessageBox::warning(this,"Export Windows Game","Choose a valid new Windows folder name.");
            return;
        }
        const auto destination=QDir(parent).filePath(name);
        try{
            const auto report=exportGame(destination);
            QMessageBox::information(this,"Game exported",
                QString("Exported to:\n%1\n\nRun Game.exe in that folder.\n%2 runtime files and %3 art license documents preserved.\n"
                        "This is an Alpha test export; review dependency licenses before public distribution.")
                    .arg(destination).arg(static_cast<qulonglong>(report.runtimeFiles)).arg(static_cast<qulonglong>(report.artLicenseFiles)));
        }catch(const std::exception& error){showError("Windows game export failed",error);}
    }
    void startRuntime() {
        if(!document_) return;
        if(document_->playerStart) {
            const auto& start=*document_->playerStart;
            const auto& map=histories_.at(start.map).grid();
            bool passable=false;
            for(auto dir:{il::Direction::Down,il::Direction::Left,il::Direction::Right,il::Direction::Up})
                if(il::tilePassable(map,il::mapProperties(*document_,start.map),start.cell.x,start.cell.y,dir))passable=true;
            if(!passable){QMessageBox::warning(this,"Player Start","The configured start is no longer passable.");return;}
        }
        if(!saveProject(false))return;
#ifdef Q_OS_WIN
        const QString name=QStringLiteral("il_runtime.exe");
#else
        const QString name=QStringLiteral("il_runtime");
#endif
        const auto path=QDir(QCoreApplication::applicationDirPath()).filePath(name);
        if (!QProcess::startDetached(path,QStringList{path_,QString::number(document_->playerStart?document_->playerStart->map:selectedMap_)}))
            QMessageBox::critical(this,QStringLiteral("Runtime"),QStringLiteral("Unable to start the independent runtime."));
    }
};
}

int main(int argc,char** argv) {
    QApplication app(argc,argv);
    QCoreApplication::setApplicationName("RPG Maker IL");
    QCoreApplication::setApplicationVersion("0.0.1");
    EditorWindow window;
    window.show();
    if (app.arguments().contains("--smoke-export-example")) {
        const auto args=app.arguments();
        if(args.size()!=3||args.at(1)!="--smoke-export-example")return 1;
        QTimer::singleShot(0,&app,[&app,&window,destination=args.at(2)]{
            app.exit(window.exportExampleSmokeTest(destination) ? 0 : 1);
        });
    } else if (app.arguments().contains("--smoke-example")) {
        QTimer::singleShot(0,&app,[&app,&window]{ app.exit(window.alphaExampleSmokeTest() ? 0 : 1); });
    } else if (app.arguments().contains("--smoke-test")) {
        QTimer::singleShot(0,&app,[&app,&window]{ app.exit(window.smokeTest() ? 0 : 1); });
    }
    return app.exec();
}


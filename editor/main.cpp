#include "project_io.hpp"
#include "autotile.hpp"
#include "map_workspace.hpp"
#include <QApplication>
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
#include <QFile>
#include <QBuffer>
#include <QImage>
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
        auto* file = menuBar()->addMenu("&File");
        auto* create = file->addAction("&New Project...");
        create->setShortcut(QKeySequence::New);
        connect(create,&QAction::triggered,this,[this]{ newProject(); });
        auto* open = file->addAction("&Open Project...");
        open->setShortcut(QKeySequence::Open);
        connect(open,&QAction::triggered,this,[this]{ openProject(); });
        close_ = file->addAction("&Close Project");
        connect(close_,&QAction::triggered,this,[this]{
            if (confirmDiscard()) { workspace_->setEditor(nullptr); workspace_->setSheets({}); edits_.reset(); document_.reset(); path_.clear(); dirty_=false; refresh(); }
        });
        file->addSeparator();
        save_ = file->addAction("&Save Project");
        save_->setShortcut(QKeySequence::Save);
        connect(save_,&QAction::triggered,this,[this]{ saveProject(false); });
        saveAs_ = file->addAction("Save Project &As...");
        saveAs_->setShortcut(QKeySequence::SaveAs);
        connect(saveAs_,&QAction::triggered,this,[this]{ saveProject(true); });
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
        auto* draw=menuBar()->addMenu("&Draw");
        auto* layer=menuBar()->addMenu("&Layer");
        auto* scale=menuBar()->addMenu("&Scale");
        auto* tools=addToolBar("Map tools");
        tools->setMovable(false);
        tools->addAction(create); tools->addAction(open); tools->addAction(save_);
        tools->addSeparator(); tools->addAction(undo_); tools->addAction(redo_);
        workspace_->installActions(draw,layer,scale,tools);
        auto* resource=menuBar()->addMenu("&Tools");
        import_=resource->addAction("Import Tileset PNG...");
        connect(import_,&QAction::triggered,this,[this]{ importTileset(); });
        properties_=resource->addAction("Tileset Properties...");
        connect(properties_,&QAction::triggered,this,[this]{
            if (!document_) return;
            try { if(workspace_->editProperties(document_->properties)) {dirty_=true;refresh();} }
            catch(const std::exception& error) {showError("Tileset properties",error);}
        });
        auto* game = menuBar()->addMenu("&Game");
        auto* test = game->addAction("Test runtime");
        test->setShortcut(QKeySequence(Qt::Key_F12));
        connect(test,&QAction::triggered,this,[this]{ startRuntime(); });
        refresh();
    }

    // Noninteractive test of the same model and persistence methods used by menus.
    bool smokeTest() {
        QTemporaryDir temp;
        if (!temp.isValid() || !isVisible() || !centralWidget()) return false;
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
            writeDocument(target);
            if (dirty_ || path_ != target) return false;
            readDocument(target);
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
    std::optional<il::MapEdit> edits_;
    QAction *undo_ = nullptr, *redo_ = nullptr, *import_ = nullptr, *properties_ = nullptr;
    QAction *save_ = nullptr, *saveAs_ = nullptr, *close_ = nullptr;

    void refresh() {
        const bool open = document_.has_value();
        save_->setEnabled(open);
        saveAs_->setEnabled(open);
        close_->setEnabled(open);
        import_->setEnabled(open);
        properties_->setEnabled(open);
        undo_->setEnabled(edits_ && edits_->canUndo());
        redo_->setEnabled(edits_ && edits_->canRedo());
        workspace_->setProjectOpen(open);
        const auto title = open ? fromUtf8(document_->project.title) : QStringLiteral("No project");
        setWindowTitle(title + QStringLiteral("[*] - RPG Maker IL"));
        setWindowModified(dirty_);
        if (open) {
            workspace_->setMapName(QStringLiteral("MAP001"));
            statusBar()->showMessage(path_.isEmpty() ? QStringLiteral("Unsaved project") : path_);
        } else {
            workspace_->setMapName(QString());
            statusBar()->showMessage(QStringLiteral("Foundation build"));
        }
    }

    void createDocument(const QString& title) {
        const auto bytes = title.toUtf8();
        il::Project p{std::string(bytes.constData(),static_cast<std::size_t>(bytes.size()))};
        auto error = il::validate(p);
        if (!error.empty()) throw std::invalid_argument(error);
        il::ProjectDocument next{p,il::MapGrid(p.width,p.height)};
        auto images=MapWorkspace::decodeSheets(next.sheets);
        il::MapEdit nextEdit(next.map);
        workspace_->setEditor(nullptr);
        document_ = std::move(next);
        edits_ = std::move(nextEdit);
        workspace_->setEditor(&*edits_);
        workspace_->setSheets(std::move(images));
        path_.clear();
        dirty_=true;
        refresh();
    }

    void readDocument(const QString& path) {
        auto next = il::loadProject(nativePath(path));
        auto images=MapWorkspace::decodeSheets(next.sheets);
        il::MapEdit nextEdit(next.map);
        workspace_->setEditor(nullptr);
        document_ = std::move(next);
        edits_ = std::move(nextEdit);
        workspace_->setEditor(&*edits_);
        workspace_->setSheets(std::move(images));
        path_=path;
        dirty_=false;
        refresh();
    }

    void writeDocument(const QString& path) {
        if (!document_) throw std::logic_error("No project open");
        il::ProjectDocument snapshot{document_->project,edits_->grid(),document_->sheets,document_->properties};
        il::saveProject(nativePath(path),snapshot);
        document_->map = std::move(snapshot.map);
        path_=path;
        dirty_=false;
        refresh();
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

    void openProject() {
        const auto target=QFileDialog::getOpenFileName(this,QStringLiteral("Open Project"),
            path_,QStringLiteral("RPG Maker IL Project (*.ilproject)"));
        if (target.isEmpty() || !confirmDiscard()) return;
        try { readDocument(target); }
        catch (const std::exception& error) { showError(QStringLiteral("Open failed"),error); }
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
            auto next=document_->sheets;
            next[slot]=std::string(bytes.constData(),static_cast<std::size_t>(bytes.size()));
            auto images=MapWorkspace::decodeSheets(next);
            if (!document_->sheets[slot].empty() &&
                QMessageBox::question(this,"Replace tileset",
                    "Existing tiles using this sheet will use the replacement image. Continue?",
                    QMessageBox::Yes|QMessageBox::No,QMessageBox::No)!=QMessageBox::Yes) return;
            document_->sheets=std::move(next);
            workspace_->setSheets(std::move(images));
            dirty_=true;
            refresh();
        } catch (const std::exception& error) { showError("Tileset import failed",error); }
    }

    void startRuntime() {
#ifdef Q_OS_WIN
        const QString name=QStringLiteral("il_runtime.exe");
#else
        const QString name=QStringLiteral("il_runtime");
#endif
        const auto path=QDir(QCoreApplication::applicationDirPath()).filePath(name);
        if (!QProcess::startDetached(path,QStringList{}))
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
    if (app.arguments().contains("--smoke-test")) {
        QTimer::singleShot(0,&app,[&app,&window]{ app.exit(window.smokeTest() ? 0 : 1); });
    }
    return app.exec();
}

#include "project_io.hpp"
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
            if (confirmDiscard()) { workspace_->setEditor(nullptr); edits_.reset(); document_.reset(); path_.clear(); dirty_=false; refresh(); }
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
            if (!edits_->apply({{1,1,3,123}})) return false;
            workspace_->notifyChange();
            if (!undo_->isEnabled()) return false;
            undo_->trigger();
            if (edits_->grid().tile(1,1,3)!=0 || !redo_->isEnabled()) return false;
            redo_->trigger();
            writeDocument(target);
            if (dirty_ || path_ != target) return false;
            readDocument(target);
            if (dirty_ || document_->project.title != "Smoke test" ||
                document_->map.tile(1,1,3)!=123) return false;
            try {
                readDocument(QDir(temp.path()).filePath(QStringLiteral("missing.ilproject")));
                return false;
            } catch (const std::exception&) {
                return document_ && path_ == target && document_->map.tile(1,1,3)==123;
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
    QAction *undo_ = nullptr, *redo_ = nullptr;
    QAction *save_ = nullptr, *saveAs_ = nullptr, *close_ = nullptr;

    void refresh() {
        const bool open = document_.has_value();
        save_->setEnabled(open);
        saveAs_->setEnabled(open);
        close_->setEnabled(open);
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
        il::MapEdit nextEdit(next.map);
        workspace_->setEditor(nullptr);
        document_ = std::move(next);
        edits_ = std::move(nextEdit);
        workspace_->setEditor(&*edits_);
        path_.clear();
        dirty_=true;
        refresh();
    }

    void readDocument(const QString& path) {
        auto next = il::loadProject(nativePath(path));
        il::MapEdit nextEdit(next.map);
        workspace_->setEditor(nullptr);
        document_ = std::move(next);
        edits_ = std::move(nextEdit);
        workspace_->setEditor(&*edits_);
        path_=path;
        dirty_=false;
        refresh();
    }

    void writeDocument(const QString& path) {
        if (!document_) throw std::logic_error("No project open");
        il::ProjectDocument snapshot{document_->project,edits_->grid()};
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

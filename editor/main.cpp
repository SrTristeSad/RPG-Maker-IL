#include <QApplication>
#include <QMainWindow>
#include <QMenuBar>
#include <QMenu>
#include <QAction>
#include <QLabel>
#include <QStatusBar>
#include <QProcess>
#include <QMessageBox>
#include <QDir>
#include <QFileInfo>
#include <QCoreApplication>
int main(int argc, char** argv) {
    QApplication app(argc, argv);
    QMainWindow window;
    window.setWindowTitle("RPG Maker IL - v0.01");
    window.resize(1100, 720);
    auto* label = new QLabel("RPG Maker IL\nFoundation build - no project open");
    label->setAlignment(Qt::AlignCenter);
    window.setCentralWidget(label);
    auto* file = window.menuBar()->addMenu("&File");
    auto* quit = file->addAction("Exit");
    QObject::connect(quit, &QAction::triggered, &window, &QWidget::close);
    auto* game = window.menuBar()->addMenu("&Game");
    auto* test = game->addAction("Test runtime");
    QObject::connect(test, &QAction::triggered, &window, [&window] {
#ifdef Q_OS_WIN
        const QString name = "il_runtime.exe";
#else
        const QString name = "il_runtime";
#endif
        const auto path = QDir(QCoreApplication::applicationDirPath()).filePath(name);
        if (!QProcess::startDetached(path, QStringList{}))
            QMessageBox::critical(&window, "Runtime", "Unable to start the independent runtime.");
    });
    window.statusBar()->showMessage("Foundation - map editor not implemented");
    window.show();
    return app.exec();
}

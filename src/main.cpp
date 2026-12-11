#include <QApplication>
#include <QLabel>
#include <QMainWindow>

#include <DockManager.h>
#include <DockWidget.h>

int main(int argc, char* argv[]) {
    QApplication app(argc, argv);
    QMainWindow window;
    window.setWindowTitle(QStringLiteral("MTEngine"));
    window.resize(960, 600);

    auto* dock_manager = new ads::CDockManager(&window);
    auto* viewport = new ads::CDockWidget(dock_manager, QStringLiteral("Viewport"));
    viewport->setWidget(new QLabel(QStringLiteral("MTEngine")));
    dock_manager->setCentralWidget(viewport);
    window.setCentralWidget(dock_manager);

    window.show();
    return app.exec();
}

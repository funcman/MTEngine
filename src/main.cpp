#include "viewport.h"

#include <QApplication>
#include <QDoubleSpinBox>
#include <QGridLayout>
#include <QLabel>
#include <QMainWindow>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QPainter>
#include <QPlainTextEdit>
#include <QSignalBlocker>
#include <QTimer>
#include <QTreeWidget>

#include <exception>
#include <utility>

#include <DockManager.h>
#include <DockWidget.h>

class Viewport : public QWidget {
public:
    void set_frame(QImage image) {
        frame = std::move(image);
        update();
    }

protected:
    void paintEvent(QPaintEvent*) override {
        QPainter painter(this);
        painter.fillRect(rect(), QColor(26, 31, 38));
        if (!frame.isNull()) {
            const QSize size = frame.size().scaled(this->size(), Qt::KeepAspectRatio);
            QRect destination(QPoint(), size);
            destination.moveCenter(rect().center());
            painter.setRenderHint(QPainter::SmoothPixmapTransform);
            painter.drawImage(destination, frame);
        }
    }

private:
    QImage frame;
};

int main(int argc, char* argv[]) {
    QApplication app(argc, argv);
    SceneTransforms transforms;
    transforms[0].position.setX(-1.1f);
    transforms[0].rotation.setY(28.0f);
    transforms[1].position.setX(1.1f);
    int selected_node = -1;

    QMainWindow window;
    window.setWindowTitle(QStringLiteral("MTEngine"));
    auto* help_menu = window.menuBar()->addMenu(QStringLiteral("帮助"));
    help_menu->addAction(QStringLiteral("关于"), &window, [&window] {
        QMessageBox::about(&window, QStringLiteral("关于 MTEngine"),
                           QStringLiteral("MTEngine 是基于 Qt Widgets 和 mgfx 的 3D 场景编辑器。"));
    });
    const QSize initial_size(1200, 760);
    window.resize(initial_size);

    auto* manager = new ads::CDockManager(&window);
    window.setCentralWidget(manager);
    auto* viewport = new Viewport;
    auto* viewport_dock = new ads::CDockWidget(manager, QStringLiteral("3D 视口"));
    viewport_dock->setWidget(viewport);
    auto* viewport_area = manager->setCentralWidget(viewport_dock);

    auto* tree = new QTreeWidget;
    tree->setHeaderHidden(true);
    tree->setRootIsDecorated(false);
    auto* cube = new QTreeWidgetItem(tree, {QStringLiteral("立方体")});
    auto* sphere = new QTreeWidgetItem(tree, {QStringLiteral("圆球")});
    cube->setData(0, Qt::UserRole, 0);
    sphere->setData(0, Qt::UserRole, 1);

    auto* scene_dock = new ads::CDockWidget(manager, QStringLiteral("场景结构"));
    scene_dock->setWidget(tree);
    manager->addDockWidget(ads::LeftDockWidgetArea, scene_dock, viewport_area);

    auto* log = new QPlainTextEdit;
    log->setReadOnly(true);
    log->setMaximumBlockCount(1000);
    auto* log_dock = new ads::CDockWidget(manager, QStringLiteral("日志"));
    log_dock->setWidget(log);
    auto* log_area = manager->addDockWidget(ads::BottomDockWidgetArea, log_dock);

    auto* properties = new QWidget;
    auto* form = new QGridLayout(properties);
    const QString groups[] = {QStringLiteral("位置"), QStringLiteral("旋转 (°)"), QStringLiteral("缩放")};
    const QString axes[] = {QStringLiteral("X"), QStringLiteral("Y"), QStringLiteral("Z")};
    const std::array<QVector3D Transform::*, 3> fields{&Transform::position, &Transform::rotation, &Transform::scale};
    std::array<std::array<QDoubleSpinBox*, 3>, 3> editors{};

    auto* render_timer = new QTimer(&window);
    render_timer->setSingleShot(true);
    QObject::connect(render_timer, &QTimer::timeout, &window, [&] {
        try {
            viewport->set_frame(render_viewport(transforms));
        } catch (std::exception const& error) {
            log->appendPlainText(QStringLiteral("mgfx 渲染失败：%1").arg(QString::fromUtf8(error.what())));
            qWarning("%s", error.what());
        }
    });

    for (int group = 0; group < 3; ++group) {
        form->addWidget(new QLabel(groups[group]), group * 4, 0, 1, 2);
        for (int axis = 0; axis < 3; ++axis) {
            auto* editor = new QDoubleSpinBox;
            editors[group][axis] = editor;
            editor->setAccessibleName(groups[group] + QLatin1Char(' ') + axes[axis]);
            editor->setDecimals(3);
            editor->setRange(group == 2 ? 0.001 : -1000.0, 1000.0);
            editor->setSingleStep(group == 1 ? 5.0 : 0.1);
            editor->setKeyboardTracking(false);
            form->addWidget(new QLabel(axes[axis]), group * 4 + axis + 1, 0);
            form->addWidget(editor, group * 4 + axis + 1, 1);
            QObject::connect(editor, &QDoubleSpinBox::valueChanged, &window, [&, group, axis](double value) {
                if (selected_node >= 0) {
                    (transforms[selected_node].*fields[group])[axis] = static_cast<float>(value);
                    render_timer->start(50);
                }
            });
        }
    }
    form->setRowStretch(12, 1);

    auto* properties_dock = new ads::CDockWidget(manager, QStringLiteral("属性"));
    properties_dock->setWidget(properties);
    auto* properties_area = manager->addDockWidget(ads::RightDockWidgetArea, properties_dock);

    QObject::connect(tree, &QTreeWidget::currentItemChanged, &window, [&](QTreeWidgetItem* current) {
        selected_node = current ? current->data(0, Qt::UserRole).toInt() : -1;
        properties->setEnabled(selected_node >= 0);
        if (!current) {
            return;
        }
        for (int group = 0; group < 3; ++group) {
            for (int axis = 0; axis < 3; ++axis) {
                const QSignalBlocker blocker(editors[group][axis]);
                editors[group][axis]->setValue((transforms[selected_node].*fields[group])[axis]);
            }
        }
    });
    tree->setCurrentItem(cube);

    window.show();
    manager->setSplitterSizes(properties_area, {initial_size.width() * 81 / 100, initial_size.width() * 19 / 100});
    manager->setSplitterSizes(log_area, {initial_size.height() * 76 / 100, initial_size.height() * 24 / 100});
    manager->setSplitterSizes(viewport_area, {initial_size.width() * 21 / 100, initial_size.width() * 60 / 100});
    log->appendPlainText(QStringLiteral("已加载默认场景：立方体、圆球。"));
    render_timer->start(0);
    return app.exec();
}

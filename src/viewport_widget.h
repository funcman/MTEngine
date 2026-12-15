#pragma once

#include "viewport.h"

#include <QPointF>
#include <QWidget>

#include <functional>
#include <optional>

class Viewport : public QWidget {
public:
    explicit Viewport(QWidget* parent = nullptr);

    void set_frame(QImage image);
    void set_selection(Transform const* transform);
    void set_mode(GizmoMode mode);
    void refresh_transform();
    GizmoDrawData gizmo_draw_data() const;

    std::function<void()> gizmo_changed;
    std::function<void(Transform const&)> transform_changed;

protected:
    void paintEvent(QPaintEvent*) override;
    void resizeEvent(QResizeEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;
    void leaveEvent(QEvent* event) override;
    void focusOutEvent(QFocusEvent* event) override;

private:
    struct Hit {
        int axis;
        QPointF direction;
    };

    struct Drag {
        int axis;
        QPointF mouse_start;
        QPointF direction;
        Transform initial;
        float axis_length;
        float depth_ratio;
    };

    QRect image_rect() const;
    float gizmo_length(QRect const& area) const;
    std::vector<GizmoHandle> handles(QRect const& area) const;
    std::optional<Hit> hit_test(QPointF const& position) const;
    void set_hovered_axis(int axis);
    void update_drag(QPointF const& position);
    void finish_drag();

    QImage frame;
    Transform const* selection = nullptr;
    GizmoMode mode = GizmoMode::Move;
    std::optional<Drag> drag;
    int hovered_axis = -1;
};

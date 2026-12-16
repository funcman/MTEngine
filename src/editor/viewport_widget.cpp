#include "viewport_widget.h"

#include <QCursor>
#include <QFocusEvent>
#include <QKeyEvent>
#include <QPainter>

#include <algorithm>
#include <cmath>
#include <utility>

namespace {

constexpr float handle_radius = 64.0f;
constexpr int ring_segments = 64;
constexpr double pi = 3.14159265358979323846;
constexpr double hit_radius = 9.0;

const std::array<QVector3D, 3> world_axes{QVector3D(1, 0, 0), QVector3D(0, 1, 0), QVector3D(0, 0, 1)};

std::array<QVector3D, 3> gizmo_axes(Transform const& transform, GizmoMode mode) {
    if (mode == GizmoMode::Move) {
        return world_axes;
    }

    QMatrix4x4 rotation;
    rotation.rotate(transform.rotation.z(), world_axes[2]);
    const auto y = rotation.mapVector(world_axes[1]);
    rotation.rotate(transform.rotation.y(), world_axes[1]);
    const auto x = rotation.mapVector(world_axes[0]);
    if (mode == GizmoMode::Rotate) {
        return {x, y, world_axes[2]};
    }

    rotation.rotate(transform.rotation.x(), world_axes[0]);
    return {rotation.mapVector(world_axes[0]), rotation.mapVector(world_axes[1]),
            rotation.mapVector(world_axes[2])};
}

QPointF project(QVector3D const& view_position, QRect const& area) {
    const auto& factors = viewport_projection();
    const float depth = -view_position.z();
    return {area.x() + (1.0 + view_position.x() * factors[0] / depth) * area.width() * 0.5,
            area.y() + (1.0 - view_position.y() * factors[1] / depth) * area.height() * 0.5};
}

double length(QPointF const& vector) {
    return std::hypot(vector.x(), vector.y());
}

}

Viewport::Viewport(QWidget* parent) : QWidget(parent) {
    setMouseTracking(true);
    setFocusPolicy(Qt::ClickFocus);
}

void Viewport::set_frame(QImage image) {
    frame = std::move(image);
    update();
}

void Viewport::set_selection(Transform const* transform) {
    selection = transform;
    finish_drag();
    refresh_transform();
}

void Viewport::set_mode(GizmoMode new_mode) {
    mode = new_mode;
    finish_drag();
    refresh_transform();
}

void Viewport::refresh_transform() {
    if (!drag) {
        const auto hit = underMouse() ? hit_test(mapFromGlobal(QCursor::pos())) : std::nullopt;
        hovered_axis = hit ? hit->axis : -1;
        setCursor(hit ? Qt::OpenHandCursor : Qt::ArrowCursor);
    }
    if (gizmo_changed) {
        gizmo_changed();
    }
}

GizmoDrawData Viewport::gizmo_draw_data() const {
    const QRect area(QPoint(), image_rect().size());
    return {area.size(), mode, drag ? drag->axis : hovered_axis, handles(area)};
}

QRect Viewport::image_rect() const {
    QRect area(QPoint(), QSize(viewport_width, viewport_height).scaled(size(), Qt::KeepAspectRatio));
    area.moveCenter(rect().center());
    return area;
}

float Viewport::gizmo_length(QRect const& area) const {
    const auto center = viewport_camera().map(selection->position);
    return 2.0f * handle_radius * -center.z() / (area.height() * viewport_projection()[1]);
}

std::vector<GizmoHandle> Viewport::handles(QRect const& area) const {
    if (!selection || area.isEmpty()) {
        return {};
    }
    const auto& camera = viewport_camera();
    const auto center = camera.map(selection->position);
    if (-center.z() <= viewport_near_plane || -center.z() >= viewport_far_plane) {
        return {};
    }
    const float radius = gizmo_length(area);
    const auto axes = gizmo_axes(*selection, mode);
    const auto origin = project(center, area);
    std::vector<GizmoHandle> result;

    for (int axis = 0; axis < 3; ++axis) {
        if (mode == GizmoMode::Rotate) {
            const QVector3D normal = axes[axis];
            const auto reference = std::abs(normal.y()) < 0.9f ? world_axes[1] : world_axes[0];
            const auto u = QVector3D::crossProduct(reference, normal).normalized() * radius;
            const auto v = QVector3D::crossProduct(normal, u);
            std::vector<QPointF> ring;
            ring.reserve(ring_segments + 1);
            for (int i = 0; i <= ring_segments; ++i) {
                const double angle = i * 2.0 * pi / ring_segments;
                const auto point = center + camera.mapVector(u * std::cos(angle) + v * std::sin(angle));
                if (-point.z() <= viewport_near_plane) {
                    break;
                }
                ring.push_back(project(point, area));
            }
            if (ring.size() == ring_segments + 1) {
                result.push_back({axis, std::move(ring)});
            }
        } else {
            const auto end = center + camera.mapVector(axes[axis] * radius);
            if (-end.z() <= viewport_near_plane) {
                continue;
            }
            const auto tip = project(end, area);
            if (length(tip - origin) >= 14.0) {
                result.push_back({axis, {origin, tip}});
            }
        }
    }
    return result;
}

std::optional<Viewport::Hit> Viewport::hit_test(QPointF const& position) const {
    const auto area = image_rect();
    if (frame.isNull() || !QRectF(area).contains(position)) {
        return std::nullopt;
    }
    double closest = hit_radius;
    std::optional<Hit> hit;
    for (auto const& handle : handles(area)) {
        for (size_t i = 1; i < handle.points.size(); ++i) {
            auto start = handle.points[i - 1];
            const auto end = handle.points[i];
            const auto segment = end - start;
            const auto span = length(segment);
            if (span < 0.5) {
                continue;
            }
            const auto direction = segment / span;
            if (mode != GizmoMode::Rotate) {
                start += direction * std::min(12.0, span * 0.4);
            }
            const auto offset = std::clamp(QPointF::dotProduct(position - start, direction), 0.0, length(end - start));
            const auto distance = length(position - (start + direction * offset));
            if (distance < closest) {
                closest = distance;
                hit = Hit{handle.axis, mode == GizmoMode::Rotate ? direction : segment};
            }
        }
    }
    return hit;
}

void Viewport::paintEvent(QPaintEvent*) {
    QPainter painter(this);
    painter.fillRect(rect(), QColor(26, 31, 38));
    if (frame.isNull()) {
        return;
    }

    const auto area = image_rect();
    painter.setRenderHint(QPainter::SmoothPixmapTransform);
    painter.drawImage(area, frame);
}

void Viewport::resizeEvent(QResizeEvent* event) {
    QWidget::resizeEvent(event);
    if (selection) {
        refresh_transform();
    }
}

void Viewport::mousePressEvent(QMouseEvent* event) {
    if (event->button() != Qt::LeftButton || drag) {
        QWidget::mousePressEvent(event);
        return;
    }
    const auto hit = hit_test(event->position());
    if (!hit) {
        QWidget::mousePressEvent(event);
        return;
    }

    setFocus(Qt::MouseFocusReason);
    const auto radius = gizmo_length(image_rect());
    const auto& camera = viewport_camera();
    const auto axis = gizmo_axes(*selection, mode)[hit->axis];
    const auto depth = -camera.map(selection->position).z();
    const auto end_depth = depth - camera.mapVector(axis * radius).z();
    drag = Drag{hit->axis, event->position(), hit->direction, *selection, radius, end_depth / depth};
    setCursor(Qt::ClosedHandCursor);
    if (hovered_axis != hit->axis && gizmo_changed) {
        gizmo_changed();
    }
    event->accept();
}

void Viewport::mouseMoveEvent(QMouseEvent* event) {
    if (drag) {
        update_drag(event->position());
    } else {
        const auto hit = hit_test(event->position());
        set_hovered_axis(hit ? hit->axis : -1);
    }
}

void Viewport::mouseReleaseEvent(QMouseEvent* event) {
    if (drag && event->button() == Qt::LeftButton) {
        update_drag(event->position());
        finish_drag();
        event->accept();
    } else {
        QWidget::mouseReleaseEvent(event);
    }
}

void Viewport::keyPressEvent(QKeyEvent* event) {
    if (drag && event->key() == Qt::Key_Escape) {
        if (transform_changed) {
            transform_changed(drag->initial);
        }
        finish_drag();
        event->accept();
    } else {
        QWidget::keyPressEvent(event);
    }
}

void Viewport::leaveEvent(QEvent* event) {
    if (!drag) {
        set_hovered_axis(-1);
    }
    QWidget::leaveEvent(event);
}

void Viewport::focusOutEvent(QFocusEvent* event) {
    finish_drag();
    QWidget::focusOutEvent(event);
}

void Viewport::update_drag(QPointF const& position) {
    const auto& active = *drag;
    auto transform = active.initial;
    const int axis = active.axis;
    const double fraction = QPointF::dotProduct(position - active.mouse_start, active.direction)
                          / QPointF::dotProduct(active.direction, active.direction);
    switch (mode) {
    case GizmoMode::Move: {
        // Invert the perspective projection along the captured axis.
        const double denominator = std::max(0.05, active.depth_ratio + fraction * (1.0 - active.depth_ratio));
        const auto value = transform.position[axis] + active.axis_length * fraction / denominator;
        transform.position[axis] = std::clamp(value, -1000.0, 1000.0);
        break;
    }
    case GizmoMode::Rotate: {
        const auto degrees = fraction * 180.0 / (pi * handle_radius);
        const auto value = transform.rotation[axis] + degrees;
        transform.rotation[axis] = std::abs(value) <= 1000.0 ? value : std::remainder(value, 360.0);
        break;
    }
    case GizmoMode::Scale: {
        const auto value = transform.scale[axis] * std::exp2(fraction);
        transform.scale[axis] = std::clamp(value, 0.001, 1000.0);
        break;
    }
    }
    if (transform_changed && (transform.position != selection->position ||
                              transform.rotation != selection->rotation || transform.scale != selection->scale)) {
        transform_changed(transform);
    }
}

void Viewport::finish_drag() {
    if (!drag) {
        return;
    }
    hovered_axis = drag->axis;
    drag.reset();
    const auto hit = underMouse() ? hit_test(mapFromGlobal(QCursor::pos())) : std::nullopt;
    set_hovered_axis(hit ? hit->axis : -1);
}

void Viewport::set_hovered_axis(int axis) {
    setCursor(axis >= 0 ? Qt::OpenHandCursor : Qt::ArrowCursor);
    if (hovered_axis != axis) {
        hovered_axis = axis;
        if (!drag && gizmo_changed) {
            gizmo_changed();
        }
    }
}

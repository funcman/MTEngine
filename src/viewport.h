#pragma once

#include <QImage>
#include <QMatrix4x4>
#include <QPointF>
#include <QVector3D>

#include <array>
#include <memory>
#include <vector>

struct Transform {
    QVector3D position;
    QVector3D rotation;
    QVector3D scale{1, 1, 1};
};

using SceneTransforms = std::array<Transform, 2>;

enum class GizmoMode { Move, Rotate, Scale };

struct GizmoHandle {
    int axis;
    std::vector<QPointF> points;
};

struct GizmoDrawData {
    QSize size;
    GizmoMode mode;
    int active_axis;
    std::vector<GizmoHandle> handles;
};

inline constexpr int viewport_width  = 1040;
inline constexpr int viewport_height = 660;
inline constexpr float viewport_near_plane = 0.1f;
inline constexpr float viewport_far_plane  = 100.0f;

QMatrix4x4 const& viewport_camera();
std::array<float, 4> const& viewport_projection();
class ViewportRenderer {
public:
    ViewportRenderer();
    ~ViewportRenderer();

    QImage render(SceneTransforms const& transforms, GizmoDrawData const& gizmo);

private:
    struct Resources;
    std::unique_ptr<Resources> resources;
};

#pragma once

#include <QImage>
#include <QVector3D>

#include <array>

struct Transform {
    QVector3D position;
    QVector3D rotation;
    QVector3D scale{1, 1, 1};
};

using SceneTransforms = std::array<Transform, 2>;

QImage render_viewport(SceneTransforms const& transforms);

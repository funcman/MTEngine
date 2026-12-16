#include "viewport.h"

#include <QCoreApplication>
#include <QMatrix4x4>

#include <algorithm>
#include <array>
#include <cmath>
#include <memory>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include <c_api/mgfx_c_api.h>

namespace {

template<class T, auto Destroy>
using Handle = std::unique_ptr<T, decltype(Destroy)>;

void check(MGFXResult result, char const* operation) {
    if (result != MGFX_RESULT_OK) {
        throw std::runtime_error(std::string(operation) + ": " + mgfxGetLastError());
    }
}

template<class T, auto Create, auto Destroy, class... Args>
auto make_handle(char const* operation, Args... args) {
    T* handle = nullptr;
    check(Create(args..., &handle), operation);
    return Handle<T, Destroy>(handle, Destroy);
}

struct Vertex {
    float x, y, z, shade;
};

struct GizmoVertex {
    float x, y, color, padding;
};

std::vector<GizmoVertex> gizmo_vertices(GizmoDrawData const& gizmo) {
    constexpr int highlight_color = 3;
    constexpr int outline_color   = 4;

    std::vector<GizmoVertex> vertices;
    auto triangle = [&](QPointF const& a, QPointF const& b, QPointF const& c, int color) {
        for (auto const& point : {a, b, c}) {
            vertices.push_back({static_cast<float>(2.0 * point.x() / gizmo.size.width() - 1.0),
                                static_cast<float>(1.0 - 2.0 * point.y() / gizmo.size.height()),
                                static_cast<float>(color), 0.0f});
        }
    };
    auto quad = [&](QPointF const& a, QPointF const& b, QPointF const& c, QPointF const& d, int color) {
        triangle(a, b, c, color);
        triangle(a, c, d, color);
    };
    auto draw_handle = [&](GizmoHandle const& handle, double width, int color, double border) {
        for (size_t i = 1; i < handle.points.size(); ++i) {
            const auto start = handle.points[i - 1];
            const auto end = handle.points[i];
            const auto segment = end - start;
            const auto length = std::hypot(segment.x(), segment.y());
            if (length <= 0.001) {
                continue;
            }
            const auto dir = segment / length;
            const QPointF side(-dir.y() * width * 0.5, dir.x() * width * 0.5);
            const auto cap = dir * (width * 0.25);
            quad(start - cap + side, start - cap - side, end + cap - side, end + cap + side, color);
        }
        if (gizmo.mode == GizmoMode::Rotate) {
            return;
        }
        const auto tip = handle.points.back();
        if (gizmo.mode == GizmoMode::Move) {
            const auto axis = tip - handle.points.front();
            const auto direction = axis / std::hypot(axis.x(), axis.y());
            const QPointF side(-direction.y(), direction.x());
            const auto base = tip - direction * (12.0 + border);
            triangle(tip + direction * border, base + side * (5.0 + border),
                     base - side * (5.0 + border), color);
        } else {
            const auto half = 4.0 + border;
            quad(tip + QPointF(-half, -half), tip + QPointF(half, -half),
                 tip + QPointF(half, half), tip + QPointF(-half, half), color);
        }
    };

    for (auto const& handle : gizmo.handles) {
        if (handle.axis != gizmo.active_axis) {
            draw_handle(handle, 4.5, outline_color, 1.0);
            draw_handle(handle, 2.5, handle.axis, 0.0);
        }
    }
    const auto active = std::find_if(gizmo.handles.begin(), gizmo.handles.end(), [&](GizmoHandle const& handle) {
        return handle.axis == gizmo.active_axis;
    });
    if (active != gizmo.handles.end()) {
        draw_handle(*active, 5.5, outline_color, 1.0);
        draw_handle(*active, 3.5, highlight_color, 0.0);
    }
    return vertices;
}

using Buffer = Handle<MGFXBuffer, mgfxBufferDestroy>;
using Context = Handle<MGFXContext, mgfxContextDestroy>;
using Texture = Handle<MGFXTexture, mgfxTextureDestroy>;

struct Pipeline {
    Handle<MGFXRenderEffect, mgfxRenderEffectDestroy> effect;
    Handle<MGFXGraphicsPipeline, mgfxGraphicsPipelineDestroy> pipeline;
    uint32_t vertex_binding = 0;
};

Pipeline load_pipeline(MGFXContext* context, QByteArray const& shader_path,
                       uint32_t* uniform_binding, uint32_t uniform_count) {
    auto effect = make_handle<MGFXRenderEffect, mgfxRenderEffectCreate, mgfxRenderEffectDestroy>(
        "Load viewport shader", context, shader_path.constData());
    auto pipeline = make_handle<MGFXGraphicsPipeline, mgfxGraphicsPipelineCreateFromEffect,
                                mgfxGraphicsPipelineDestroy>(
        "Create viewport pipeline", context, effect.get(), MGFX_PIXELFORMAT_RGBA8_UNORM, MGFX_PIXELFORMAT_D32_FLOAT);
    uint32_t vertex_binding = 0;
    check(mgfxGraphicsPipelineGetBindings(pipeline.get(), uniform_binding, uniform_count, &vertex_binding, 1),
          "Get viewport bindings");
    return {std::move(effect), std::move(pipeline), vertex_binding};
}

struct VertexBuffer {
    Buffer buffer{nullptr, mgfxBufferDestroy};
    uint32_t capacity = 0;

    template<class T>
    void upload(MGFXContext* context, std::vector<T> const& vertices) {
        const auto size = static_cast<uint32_t>(vertices.size() * sizeof(T));
        if (size > capacity) {
            const uint32_t new_capacity = std::max(size, capacity * 2);
            buffer = make_handle<MGFXBuffer, mgfxBufferCreate, mgfxBufferDestroy>(
                "Allocate viewport vertex buffer", context, nullptr, new_capacity,
                MGFX_BUFFER_USAGE_VERTEX_BUFFER_BIT | MGFX_BUFFER_USAGE_TRANSFER_SRC_BIT);
            capacity = new_capacity;
        }
        check(mgfxBufferUpload(buffer.get(), vertices.data(), size, 0), "Upload viewport vertices");
    }
};

Context create_context() {
    auto context = make_handle<MGFXContext, mgfxContextCreate, mgfxContextDestroy>(
        "mgfxContextCreate", "MTEngine", 1, 0);
    check(mgfxContextSetOffscreen(context.get()), "mgfxContextSetOffscreen");
    return context;
}

using Framebuffer = Handle<MGFXFramebuffer, mgfxFramebufferDestroy>;

Framebuffer create_framebuffer(MGFXContext* context, MGFXRenderPass* pass, MGFXTexture* color, MGFXTexture* depth) {
    const MGFXFramebufferAttachment attachments[] = {{color, 0, 0}, {depth, 0, 0}};
    return make_handle<MGFXFramebuffer, mgfxFramebufferCreate, mgfxFramebufferDestroy>(
        "Create viewport framebuffer", context, pass, attachments, 2, viewport_width, viewport_height, 1);
}

QMatrix4x4 model_matrix(Transform const& transform) {
    QMatrix4x4 model;
    model.translate(transform.position);
    model.rotate(transform.rotation.z(), 0, 0, 1);
    model.rotate(transform.rotation.y(), 0, 1, 0);
    model.rotate(transform.rotation.x(), 1, 0, 0);
    model.scale(transform.scale);
    return model;
}

std::vector<Vertex> scene_vertices(SceneTransforms const& transforms) {
    const auto& camera = viewport_camera();

    std::vector<Vertex> vertices;
    const QVector3D light = QVector3D(-0.4f, 0.8f, 0.7f).normalized();
    auto append = [&](QVector3D const& position, QVector3D const& normal, float material) {
        const QVector3D view_position = camera.map(position);
        const float diffuse = std::max(0.0f, QVector3D::dotProduct(light, normal));
        vertices.push_back({view_position.x(), view_position.y(), view_position.z(),
                            material * (0.35f + diffuse * 0.65f)});
    };

    const auto cube = model_matrix(transforms[0]);
    const auto cube_normal = cube.inverted().transposed();
    const std::array<QVector3D, 6> normals{{
        {1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}
    }};
    for (QVector3D const& normal : normals) {
        const QVector3D axis = normal.y() == 0 ? QVector3D(0, 1, 0) : QVector3D(1, 0, 0);
        const QVector3D side = QVector3D::crossProduct(normal, axis);
        const std::array<QVector3D, 4> corners{{
            normal - axis - side, normal + axis - side, normal + axis + side, normal - axis + side
        }};
        for (int index : {0, 1, 2, 0, 2, 3}) {
            append(cube.map(corners[index] * 0.62f), cube_normal.mapVector(normal).normalized(), -1.0f);
        }
    }

    constexpr int rings = 24;
    constexpr int slices = 48;
    constexpr float pi = 3.14159265f;
    const auto sphere = model_matrix(transforms[1]);
    const auto sphere_normal = sphere.inverted().transposed();
    auto sphere_vertex = [&](int ring, int slice) {
        const float latitude = pi * ring / rings;
        const float longitude = 2 * pi * slice / slices;
        const QVector3D normal(std::sin(latitude) * std::cos(longitude), std::cos(latitude),
                               std::sin(latitude) * std::sin(longitude));
        append(sphere.map(normal * 0.78f), sphere_normal.mapVector(normal).normalized(), 1.0f);
    };
    for (int ring = 0; ring < rings; ++ring) {
        for (int slice = 0; slice < slices; ++slice) {
            sphere_vertex(ring, slice);
            sphere_vertex(ring + 1, slice);
            sphere_vertex(ring + 1, slice + 1);
            sphere_vertex(ring, slice);
            sphere_vertex(ring + 1, slice + 1);
            sphere_vertex(ring, slice + 1);
        }
    }
    return vertices;
}

}

QMatrix4x4 const& viewport_camera() {
    static const auto camera = [] {
        QMatrix4x4 matrix;
        matrix.lookAt({0.0f, 2.6f, 6.0f}, {0.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f});
        return matrix;
    }();
    return camera;
}

std::array<float, 4> const& viewport_projection() {
    static const auto projection = [] {
        QMatrix4x4 perspective;
        perspective.perspective(30.0f, static_cast<float>(viewport_width) / viewport_height,
                                viewport_near_plane, viewport_far_plane);
        const float depth = viewport_far_plane / (viewport_far_plane - viewport_near_plane);
        return std::array<float, 4>{perspective(0, 0), perspective(1, 1), depth, -depth * viewport_near_plane};
    }();
    return projection;
}

struct ViewportRenderer::Resources {
    const Context context = create_context();
    const Handle<MGFXGraphics, mgfxGraphicsDestroy> graphics =
        make_handle<MGFXGraphics, mgfxContextGetGraphics, mgfxGraphicsDestroy>(
            "mgfxContextGetGraphics", context.get());
    const Handle<MGFXQueue, mgfxQueueDestroy> queue =
        make_handle<MGFXQueue, mgfxContextGetQueue, mgfxQueueDestroy>("mgfxContextGetQueue", context.get());
    const Handle<MGFXRenderPass, mgfxRenderPassDestroy> pass =
        make_handle<MGFXRenderPass, mgfxRenderPassGetOffscreen, mgfxRenderPassDestroy>(
            "mgfxRenderPassGetOffscreen", context.get());
    const Texture color = make_handle<MGFXTexture, mgfxTextureCreate, mgfxTextureDestroy>(
        "Create color texture", context.get(), graphics.get(),
        MGFX_PIXELFORMAT_RGBA8_UNORM, viewport_width, viewport_height, 1, 1,
        MGFX_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | MGFX_IMAGE_USAGE_TRANSFER_SRC_BIT,
        MGFX_TEXTURE_TYPE_2D, 1, nullptr);
    const Texture depth = make_handle<MGFXTexture, mgfxTextureCreate, mgfxTextureDestroy>(
        "Create depth texture", context.get(), graphics.get(),
        MGFX_PIXELFORMAT_D32_FLOAT, viewport_width, viewport_height, 1, 1,
        MGFX_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT, MGFX_TEXTURE_TYPE_2D, 1, nullptr);
    const Framebuffer framebuffer = create_framebuffer(context.get(), pass.get(), color.get(), depth.get());

    const QByteArray shader_dir = (QCoreApplication::applicationDirPath() +
                                   QStringLiteral("/viewport-shaders/bin/")).toUtf8();
    uint32_t camera_binding = 0;
    const Pipeline scene_pipeline = load_pipeline(context.get(), shader_dir + "viewport", &camera_binding, 1);
    const Pipeline gizmo_pipeline = load_pipeline(context.get(), shader_dir + "gizmo", nullptr, 0);
    const Buffer camera_buffer = make_handle<MGFXBuffer, mgfxBufferCreate, mgfxBufferDestroy>(
        "Create camera uniform", context.get(), viewport_projection().data(),
        sizeof(float) * 4, MGFX_BUFFER_USAGE_UNIFORM_BUFFER_BIT);
    VertexBuffer scene_buffer;
    VertexBuffer gizmo_buffer;

    QImage render(SceneTransforms const& transforms, GizmoDrawData const& gizmo);
};

ViewportRenderer::ViewportRenderer() = default;
ViewportRenderer::~ViewportRenderer() = default;

QImage ViewportRenderer::render(SceneTransforms const& transforms, GizmoDrawData const& gizmo) {
    if (!resources) {
        resources = std::make_unique<Resources>();
    }
    try {
        return resources->render(transforms, gizmo);
    } catch (...) {
        mgfxQueueWaitIdle(resources->queue.get());
        resources.reset();
        throw;
    }
}

QImage ViewportRenderer::Resources::render(SceneTransforms const& transforms, GizmoDrawData const& gizmo) {
    const auto vertices = scene_vertices(transforms);
    scene_buffer.upload(context.get(), vertices);
    const auto overlay = gizmo_vertices(gizmo);
    if (!overlay.empty()) {
        gizmo_buffer.upload(context.get(), overlay);
    }

    QImage frame(viewport_width, viewport_height, QImage::Format_RGBA8888);
    if (frame.isNull()) {
        throw std::runtime_error("Could not allocate viewport image");
    }

    const auto command = make_handle<MGFXCommandBuffer, mgfxContextGetOffscreenCommandBuffer, mgfxCommandBufferDestroy>(
        "mgfxContextGetOffscreenCommandBuffer", context.get());
    const float background[] = {0.10f, 0.12f, 0.15f, 1.0f};
    check(mgfxCommandBufferBegin(command.get()), "Begin viewport commands");
    check(mgfxBeginOffscreenRenderPass(context.get(), command.get(), graphics.get(), framebuffer.get(), background),
          "Begin viewport render pass");
    check(mgfxBindGraphicsPipeline(command.get(), graphics.get(), scene_pipeline.pipeline.get()),
          "Bind viewport pipeline");
    check(mgfxBindUniformBuffer(command.get(), graphics.get(), camera_buffer.get(), camera_binding,
                                MGFX_SHADER_STAGE_VERTEX_BIT), "Bind camera uniform");
    check(mgfxBindVertexBuffer(command.get(), graphics.get(), scene_buffer.buffer.get(),
                               scene_pipeline.vertex_binding, sizeof(Vertex)),
          "Bind viewport vertices");
    check(mgfxDraw(command.get(), graphics.get(), static_cast<uint32_t>(vertices.size()), 1, 0, 0),
          "Draw default scene");
    if (!overlay.empty()) {
        check(mgfxBindGraphicsPipeline(command.get(), graphics.get(), gizmo_pipeline.pipeline.get()),
              "Bind gizmo pipeline");
        check(mgfxBindVertexBuffer(command.get(), graphics.get(), gizmo_buffer.buffer.get(),
                                   gizmo_pipeline.vertex_binding, sizeof(GizmoVertex)), "Bind gizmo vertices");
        check(mgfxDraw(command.get(), graphics.get(), static_cast<uint32_t>(overlay.size()), 1, 0, 0),
              "Draw gizmo");
    }
    check(mgfxEndOffscreenRenderPass(context.get(), command.get(), graphics.get()), "End viewport render pass");
    check(mgfxCommandBufferEnd(command.get()), "End viewport commands");
    check(mgfxContextSubmit(context.get(), command.get()), "Submit viewport commands");
    // The readback waits for the copy queued after rendering.
    check(mgfxTextureDownload(color.get(), frame.bits(), static_cast<uint32_t>(frame.sizeInBytes())),
          "Read viewport pixels");
    return frame;
}

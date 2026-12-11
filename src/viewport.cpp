#include "viewport.h"

#include <QCoreApplication>
#include <QMatrix4x4>

#include <algorithm>
#include <array>
#include <cmath>
#include <memory>
#include <stdexcept>
#include <string>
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
    QMatrix4x4 camera;
    camera.lookAt({0.0f, 2.6f, 6.0f}, {0.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f});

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

QImage render_viewport(SceneTransforms const& transforms) {
    constexpr uint32_t width  = 1040;
    constexpr uint32_t height = 660;
    constexpr float vertical_fov = 30.0f;
    constexpr float near_plane   = 0.1f;
    constexpr float far_plane    = 100.0f;
    QMatrix4x4 perspective;
    perspective.perspective(vertical_fov, static_cast<float>(width) / height, near_plane, far_plane);
    const float projection[] = {
        perspective(0, 0), perspective(1, 1),
        far_plane / (far_plane - near_plane), -far_plane * near_plane / (far_plane - near_plane)
    };
    const auto context = make_handle<MGFXContext, mgfxContextCreate, mgfxContextDestroy>(
        "mgfxContextCreate", "MTEngine", 1, 0);
    check(mgfxContextSetOffscreen(context.get()), "mgfxContextSetOffscreen");

    const auto graphics = make_handle<MGFXGraphics, mgfxContextGetGraphics, mgfxGraphicsDestroy>(
        "mgfxContextGetGraphics", context.get());
    const auto queue = make_handle<MGFXQueue, mgfxContextGetQueue, mgfxQueueDestroy>(
        "mgfxContextGetQueue", context.get());
    const auto command = make_handle<MGFXCommandBuffer, mgfxContextGetOffscreenCommandBuffer, mgfxCommandBufferDestroy>(
        "mgfxContextGetOffscreenCommandBuffer", context.get());
    const auto pass = make_handle<MGFXRenderPass, mgfxRenderPassGetOffscreen, mgfxRenderPassDestroy>(
        "mgfxRenderPassGetOffscreen", context.get());
    const auto color = make_handle<MGFXTexture, mgfxTextureCreate, mgfxTextureDestroy>(
        "Create color texture", context.get(), graphics.get(),
        MGFX_PIXELFORMAT_RGBA8_UNORM, width, height, 1, 1,
        MGFX_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | MGFX_IMAGE_USAGE_TRANSFER_SRC_BIT,
        MGFX_TEXTURE_TYPE_2D, 1, nullptr);
    const auto depth = make_handle<MGFXTexture, mgfxTextureCreate, mgfxTextureDestroy>(
        "Create depth texture", context.get(), graphics.get(),
        MGFX_PIXELFORMAT_D32_FLOAT, width, height, 1, 1, MGFX_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT,
        MGFX_TEXTURE_TYPE_2D, 1, nullptr);
    const MGFXFramebufferAttachment attachments[] = {{color.get(), 0, 0}, {depth.get(), 0, 0}};
    const auto framebuffer = make_handle<MGFXFramebuffer, mgfxFramebufferCreate, mgfxFramebufferDestroy>(
        "mgfxFramebufferCreate", context.get(), pass.get(),
        attachments, 2, width, height, 1);

    const QByteArray effect_path = (QCoreApplication::applicationDirPath() +
                                     QStringLiteral("/viewport-shaders/bin/viewport")).toUtf8();
    const auto effect = make_handle<MGFXRenderEffect, mgfxRenderEffectCreate, mgfxRenderEffectDestroy>(
        "Load viewport shader", context.get(), effect_path.constData());
    const auto pipeline = make_handle<MGFXGraphicsPipeline, mgfxGraphicsPipelineCreateFromEffect, mgfxGraphicsPipelineDestroy>(
        "Create viewport pipeline", context.get(), effect.get(),
        MGFX_PIXELFORMAT_RGBA8_UNORM, MGFX_PIXELFORMAT_D32_FLOAT);
    uint32_t camera_binding = 0, position_binding = 0;
    check(mgfxGraphicsPipelineGetBindings(pipeline.get(), &camera_binding, 1, &position_binding, 1),
          "Get viewport bindings");
    const auto camera_buffer = make_handle<MGFXBuffer, mgfxBufferCreate, mgfxBufferDestroy>(
        "Create camera uniform", context.get(), projection, sizeof(projection), MGFX_BUFFER_USAGE_UNIFORM_BUFFER_BIT);
    const auto vertices = scene_vertices(transforms);
    const auto vertex_buffer = make_handle<MGFXBuffer, mgfxBufferCreate, mgfxBufferDestroy>(
        "Create viewport vertices", context.get(), vertices.data(),
        static_cast<uint32_t>(vertices.size() * sizeof(Vertex)), MGFX_BUFFER_USAGE_VERTEX_BUFFER_BIT);

    const float background[] = {0.10f, 0.12f, 0.15f, 1.0f};
    check(mgfxCommandBufferBegin(command.get()), "Begin viewport commands");
    check(mgfxBeginOffscreenRenderPass(context.get(), command.get(), graphics.get(), framebuffer.get(), background),
          "Begin viewport render pass");
    check(mgfxBindGraphicsPipeline(command.get(), graphics.get(), pipeline.get()), "Bind viewport pipeline");
    check(mgfxBindUniformBuffer(command.get(), graphics.get(), camera_buffer.get(), camera_binding,
                                MGFX_SHADER_STAGE_VERTEX_BIT), "Bind camera uniform");
    check(mgfxBindVertexBuffer(command.get(), graphics.get(), vertex_buffer.get(), position_binding, sizeof(Vertex)),
          "Bind viewport vertices");
    check(mgfxDraw(command.get(), graphics.get(), static_cast<uint32_t>(vertices.size()), 1, 0, 0),
          "Draw default scene");
    check(mgfxEndOffscreenRenderPass(context.get(), command.get(), graphics.get()), "End viewport render pass");
    check(mgfxCommandBufferEnd(command.get()), "End viewport commands");
    check(mgfxContextSubmit(context.get(), command.get()), "Submit viewport commands");
    check(mgfxQueueWaitIdle(queue.get()), "Wait for viewport frame");

    QImage frame(width, height, QImage::Format_RGBA8888);
    if (frame.isNull()) {
        throw std::runtime_error("Could not allocate viewport image");
    }
    check(mgfxTextureDownload(color.get(), frame.bits(), static_cast<uint32_t>(frame.sizeInBytes())),
          "Read viewport pixels");
    return frame;
}

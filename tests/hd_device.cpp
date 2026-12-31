// Exercise a real model, the three HD shader tables, map updates and restart without game data.
#include <citrogx/hd.hpp>
#include <render/step_queue.hpp>
#include <3ds.h>
#include <cstddef>
#include <cstdio>
#include <new>
#include <cstring>

namespace {
using namespace render::hand;
namespace gx = render;
namespace hd = citrogx::hd;

struct alignas(128) Mesh {
    native::Model model;
    native::Shape shape;
    native::Group group;
    u16 matrix;
    alignas(128) gx::Vertex vertices[4];
    alignas(128) u16 indices[6];
};

void build(Mesh& mesh) {
    auto& model = mesh.model;
    model.magic = native::kModelMagic;
    model.version = native::kVersion;
    model.size = sizeof mesh;
    model.shapeCount = model.jointCount = model.drawMatrixCount = model.rigidMatrixCount = 1;
    model.shapes = offsetof(Mesh, shape);
    model.groups = offsetof(Mesh, group);
    model.matrixTable = offsetof(Mesh, matrix);
    model.gpuStart = offsetof(Mesh, vertices);
    auto& s = mesh.shape;
    s.stride = sizeof(gx::Vertex);
    s.flags = gx::Vertex::kFlags;
    s.vertices = model.gpuStart;
    s.vertexCount = 4;
    s.indices = offsetof(Mesh, indices);
    s.indexCount = 6;
    s.groupCount = 1;
    s.radius = 200;
    s.low[0] = s.low[1] = -120;
    s.high[0] = s.high[1] = s.extent[0] = s.extent[1] = 120;
    mesh.group = {0, 6, 0, 1};
    for (unsigned i = 0; i < 4; ++i) {
        const bool right = i == 1 || i == 2;
        mesh.vertices[i] = {right ? 120.f : -120.f, i < 2 ? 120.f : -120.f, 0, float(right),
                            float(i < 2), {180, 140, 80, 255}};
    }
    constexpr u16 order[]{0, 1, 2, 0, 2, 3};
    std::memcpy(mesh.indices, order, sizeof order);
    GSPGPU_FlushDataCache(&mesh, sizeof mesh);
}

bool exercise(Mesh& mesh, u16* pixels) {
    if (!gx::start()) return false;
    bool isNew = false;
    APT_CheckNew3DS(&isNew);
    if (gx::hdReady() != isNew) return false; // The enhanced buffers belong to the New 3DS.
    constexpr gx::Matrix view{{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, -400}}};
    constexpr gx::Matrix identity{{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}}};
    constexpr float projection[4][4]{{1.2f, 0, 0, 0}, {0, 2, 0, 0},
                                      {0, 0, -1.f/999, -1000.f/999}, {0, 0, -1, 0}};
    static constexpr auto color = look({{times(Raster, Image0), keep(Raster)}});
    gx::Hd light{};
    light.gain = .25f;
    light.reach = 1200;
    light.close = 260;
    light.way[1] = -.8f;
    light.way[2] = -.6f;
    light.toward[1] = .8f;
    light.toward[2] = .6f;
    for (auto& channel : light.shade) channel = .35f;
    light.scenery = 1;
    light.lamps = 1;
    light.lamp[0] = {{0, 0, 200}, 500, {250, 195, 90, 255}};
    const auto maps = gx::gHdSun[0];
    bool ok = true;
    u16 unlit = 0, lit = 0;
    for (unsigned i = 0; i < 40; ++i) {
        gx::beginStep(i % 2 + 1);
        if (!gx::inStep()) return false;
        const auto kind = i < 2 ? hd::Shadows::None : hd::Shadows::SunAndSilhouettes;
        const auto lamps = i % 4 < 2 ? hd::Lighting::Directional : hd::Lighting::DirectionalAndLamps;
        light.walled = i >= 20;
        light.scenery = 1 + unsigned(light.walled);
        const auto plan = hd::choose({kind, lamps, hd::Filtering::SoftIndoors, true}, light);
        plan.apply();
        float position[3]{}, ahead[3]{}, pixel = 0;
        ok &= !gx::lens(position, ahead, pixel);
        gx::camera(gx::Slot::Scene, view, projection);
        ok &= gx::lens(position, ahead, pixel) && ahead[2] == -1 && pixel == 1.f / 240 &&
              position[2] + gx::origin()[2] == 400;
        gx::clearColor(0x102030ff);
        auto* image = gx::keepImage(native::PixelFormat::RGBA8, 3, 3);
        auto* pose = gx::keep<gx::Pose>();
        if (!image || !pose) return false;
        std::memset(gx::pixelsOf(image), 255, 8 * 8 * 4);
        auto paint = surface(color, gx::hand::pixels(Opaque, DepthWritten));
        paint.image[0] = image;
        *pose = {};
        pose->now = &identity;
        pose->count = 1;
        pose->still = true;
        gx::mesh(gx::keepSurface(paint), pose, mesh.model, 0);
        gx::brighten(false);
        gx::readPicture(pixels);
        gx::endStep();
        gx::finish();
        if (gx::stopped()) return false;
        const auto centre = pixels[200 * 240 + 120];
        const auto edge = pixels[0];
        ok &= centre != edge;
        if (i == 37) unlit = centre;
        if (i == 39) lit = centre;
        if ((i + 1) % 10 == 0) std::printf("   %2u      %04X     %04X\n", i + 1, centre, edge);
    }
    const unsigned built = gx::gHdSun[0] - maps;
    const auto counts = gx::numbers();
    std::printf("\n  Map steps %u   Lost %u\n", built, counts.lost);
    ok &= (!gx::hdReady() || (built == 38 && lit != unlit)) && !counts.lost && !counts.crooked &&
          !gx::stepQueue().pending && gx::prepareSuspend();
    // A picture that must stay for ten seconds does not hold up the end of the session.
    gx::holdPictures(600);
    for (unsigned i = 0; i < 3; ++i) {
        gx::beginStep(1);
        gx::endStep();
    }
    const auto question = [] {
        gx::beginStep(1);
        const auto number = gx::askDepth(200, 120);
        gx::endStep();
        gx::finish();
        return number;
    }();
    static unsigned earlier = ~0u;
    std::uint32_t depth = 0;
    ok &= gx::depthAnswer(question, depth) && !gx::depthAnswer(earlier, depth);
    earlier = question;
    const auto began = svcGetSystemTick();
    gx::stop();
    const auto took = unsigned((svcGetSystemTick() - began) / (SYSCLOCK_ARM11 / 1000));
    std::printf("  Stop %u ms\n", took);
    ok &= took < 1000 && !gx::stopped();
    // Late calls find no step.
    gx::waitRefresh(gx::refreshes() + 100000);
    gx::clearColor(0);
    gx::camera(gx::Slot::Scene, view, projection);
    ok &= !gx::keepBytes(16) && !gx::keep<gx::Pose>();
    return ok;
}
}

int main() {
    gfxInit(GSP_BGR8_OES, GSP_RGB565_OES, false);
    consoleInit(GFX_BOTTOM, nullptr);
    auto* storage = linearMemAlign(sizeof(Mesh), 128);
    auto* pixels = static_cast<u16*>(linearMemAlign(400 * 240 * 2, 128));
    std::puts("\n  SUNLIGHT  /  CitroGX 1.1\n\n  Step    Centre   Corner");
    bool ok = storage && pixels;
    if (ok) {
        auto* mesh = new (storage) Mesh{};
        build(*mesh);
        ok = exercise(*mesh, pixels);
        if (!gx::stopped()) {
            gx::stop();
            const auto available = linearSpaceFree();
            ok &= exercise(*mesh, pixels);
            ok &= linearSpaceFree() >= available;
        }
    }
    std::printf("\n  %s   START to exit\n", ok ? "PASS" : "FAIL");
    while (aptMainLoop()) {
        hidScanInput();
        if (hidKeysDown() & KEY_START) break;
        gspWaitForVBlank();
    }
    gx::stop();
    if (!gx::stopped()) {
        if (storage) linearFree(storage);
        if (pixels) linearFree(pixels);
    }
    gfxExit();
    return ok ? 0 : 1;
}

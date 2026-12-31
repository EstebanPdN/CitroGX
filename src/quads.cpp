#include "citrogx/quads.hpp"
#include "words.hpp"
#include <3ds.h>
#include <cstdlib>

namespace citrogx {
namespace {
#include "quads.inc"
constexpr u32 base = 0x18000000;
constexpr unsigned uploadRoom = 2048;

// Capture the small shader once. The caller can subsequently build lists without GPUCMD.
unsigned assemble(u32* out) {
    auto* file = DVLB_ParseFile(reinterpret_cast<u32*>(quadShader), sizeof quadShader);
    if (!file) {
        return 0;
    }
    shaderProgram_s program{};
    u32 count = 0;
    if (R_SUCCEEDED(shaderProgramInit(&program))) {
        if (R_SUCCEEDED(shaderProgramSetVsh(&program, file->DVLE))) {
            u32 *saved, room, pos;
            GPUCMD_GetBuffer(&saved, &room, &pos);
            GPUCMD_SetBuffer(out, uploadRoom, 0);
            if (R_SUCCEEDED(shaderProgramUse(&program))) {
                GPUCMD_GetBuffer(nullptr, nullptr, &count);
            }
            GPUCMD_SetBuffer(saved, room, pos);
        }
        shaderProgramFree(&program);
    }
    DVLB_Free(file);
    return count;
}

void setup(Words& w, const u32* program, unsigned count, u32 address) {
    w.copy(program, count);
    w.one(reg::PictureBlock32, 0);
    w.one(reg::DepthFormat, 0);
    const u32 access[]{15, 15, 0, 0};
    w.run(reg::ColorRead, access, 4);
    w.one(reg::DepthMapEnable, 1);
    w.one(reg::DepthMapScale, float24(-1));
    w.one(reg::DepthMapScale + 1, 0);
    const u32 tests[]{0x10, 0, 0, native::kWriteColor | native::kWriteAlpha};
    w.run(reg::AlphaTest, tests, 4);
    w.one(reg::FaceCulling, 0);
    w.one(reg::GasDepthFunction, 0, 8);
    w.one(reg::ColorOperation, native::kBlending, 7);
    w.one(reg::FragmentShadow, 0x3C00);
    w.one(reg::EarlyDepthTest1, 0, 1);
    w.one(reg::EarlyDepthTest2, 0);
    w.one(reg::ClipPlane, 0);
    w.one(reg::LightingEnable0, 0);
    w.one(reg::LightingEnable1, 1);
    w.one(reg::CombinerBuffer, 0);
    const u32 pass[]{0x000F000F, 0, 0, 0, 0};
    for (unsigned i = 1; i != 6; ++i) {
        w.run(reg::kStage[i], pass, 5);
    }

    // XYZ float, two float UV pairs and RGBA bytes. Disable all unused loaders.
    w.one(reg::VertexBase, base >> 3);
    const u32 attr[]{0xD77B, 3u << 28};
    w.run(reg::VertexFormatLow, attr, 2);
    const u32 buffers[36]{address - base, 0x3210, 4u << 28 | u32(sizeof(QuadVertex)) << 16};
    w.run(reg::VertexBuffer0, buffers, 36);
    w.one(reg::VertexInput, 0xA0000003, 0xB);
    w.one(reg::AttributeCount, 3);
    const u32 order[]{0x3210, 0};
    w.run(reg::VertexPermutation, order, 2);
}

bool dimension(unsigned n) {
    return n >= 8 && n <= 1024 && !(n & (n - 1));
}

bool valid(const QuadTexture& t) {
    return t.data && !(std::uintptr_t(t.data) & 7) && osConvertVirtToPhys(t.data) &&
           dimension(t.width) && dimension(t.height) && t.format <= native::PixelFormat::RGBA4;
}

void texture(Words& w, unsigned unit, const QuadTexture& t) {
    const u32 p[]{0, t.width << 16 | t.height, t.repeat ? 0x2200u : 0u, 0,
                  osConvertVirtToPhys(t.data) >> 3};
    w.run(reg::kUnitBorder[unit], p, 5);
    w.one(reg::kUnitType[unit], u32(t.format));
}

void target(Words& w, const QuadView& v, u32 address) {
    w.one(reg::PictureInvalidate, 1);
    const u32 size = 0x01000000 | (v.height - 1) << 12 | v.width;
    const u32 place[]{0, address >> 3, size};
    w.run(reg::DepthPlace, place, 3);
    w.one(reg::RenderSize, size);
    w.one(reg::ColorFormat, 2); // RGBA8, four bytes per pixel.
    const u32 viewport[]{float24(v.width * .5f), float31(2.f / v.width) << 1, float24(v.height * .5f),
                         float31(2.f / v.height) << 1};
    w.run(reg::ViewportWidth, viewport, 4);
    w.one(reg::ViewportPlace, 0);
}

void transform(Words& w, const QuadView& v) {
    const float x = (v.rotated ? -2.f : 2.f) / (v.rotated ? v.height : v.width);
    const float y = -2.f / (v.rotated ? v.width : v.height);
    float rows[2][4]{};
    float* a = rows[v.rotated ? 1 : 0];
    float* b = rows[v.rotated ? 0 : 1];
    a[0] = x * v.sx;
    a[2] = a[0] * v.eye;
    a[3] = x * v.tx + (v.rotated ? 1.f : -1.f);
    b[1] = y * v.sy;
    b[3] = y * v.ty + 1.f;
    w.rows(0, 2, rows);
}
} // namespace

bool QuadList::open(unsigned capacity) {
    if (capacity_ || !capacity || capacity > 16384) {
        return false;
    }
    vertices_ = static_cast<QuadVertex*>(linearMemAlign(4 * capacity * sizeof(QuadVertex), 128));
    indices_ = static_cast<u16*>(linearMemAlign(6 * capacity * sizeof(u16), 128));
    upload_ = static_cast<u32*>(std::malloc(uploadRoom * sizeof(u32)));
    if (!vertices_ || !indices_ || !upload_ || !(uploadWords_ = assemble(upload_))) {
        close();
        return false;
    }
    for (unsigned i = 0; i < capacity; ++i) {
        u16* p = indices_ + 6 * i;
        p[0] = 4 * i;
        p[1] = p[4] = 4 * i + 2;
        p[2] = p[3] = 4 * i + 1;
        p[5] = 4 * i + 3;
    }
    if (R_FAILED(GSPGPU_FlushDataCache(indices_, 6 * capacity * sizeof(u16)))) {
        close();
        return false;
    }
    capacity_ = capacity;
    return true;
}

void QuadList::close() {
    if (indices_) {
        linearFree(indices_);
    }
    if (vertices_) {
        linearFree(vertices_);
    }
    std::free(upload_);
    indices_ = nullptr;
    vertices_ = nullptr;
    buffer_ = upload_ = nullptr;
    capacity_ = used_ = uploadWords_ = 0;
    limit_ = offset_ = start_ = 0;
}

bool QuadList::begin(u32* buffer, std::size_t words) {
    if (!capacity_ || !buffer || (std::uintptr_t(buffer) & 15) || words > SIZE_MAX / sizeof(u32) ||
        words < uploadWords_ + 256) {
        return false;
    }
    buffer_ = buffer;
    limit_ = words;
    offset_ = start_ = used_ = 0;
    target_ = nullptr;
    return true;
}

QuadVertex* QuadList::reserve(unsigned count) {
    if (!buffer_ || !count || count > available()) {
        return nullptr;
    }
    used_ += count;
    return vertices_ + 4 * (used_ - count);
}

bool QuadList::draw(const QuadView& v, unsigned first, unsigned count, const QuadTexture* image,
                    const QuadTexture* mask) {
    // Reject feedback before writing any commands. Callers must also keep
    // the underlying allocations disjoint when using subranges.
    if ((image && image->data == v.target) || (mask && mask->data == v.target)) {
        return false;
    }
    if (!buffer_ || first > used_ || !count || count > used_ - first || !v.target ||
        (std::uintptr_t(v.target) & 7) || !v.width || !v.height || v.width > 1024 || v.height > 1024 ||
        ((v.width | v.height) & 7) || (image && !valid(*image)) ||
        (mask && (!image || !valid(*mask)))) {
        return false;
    }
    const bool clip = v.left || v.bottom || v.right || v.top;
    if (clip && (v.left >= v.right || v.bottom >= v.top || v.right > v.width || v.top > v.height)) {
        return false;
    }
    const u32 physical = osConvertVirtToPhys(v.target);
    if (physical < base || physical >= base + 0x600000 ||
        v.width * v.height * 4 > base + 0x600000 - physical) {
        return false;
    }

    Words w(buffer_ + offset_, buffer_ + limit_);
    // Setup <= 136 words plus the shader. Draw <= 100. Always leave eight for split.
    if (!w.room((offset_ ? 0 : 144 + uploadWords_) + 112)) {
        return false;
    }
    if (!offset_) {
        setup(w, upload_, uploadWords_, osConvertVirtToPhys(vertices_));
    }
    if (v.target != target_ || v.width != width_ || v.height != height_) {
        if (target_) {
            w.one(reg::PictureFlush, 1);
        }
        target(w, v, physical);
        target_ = v.target;
        width_ = v.width;
        height_ = v.height;
    }
    if (clip) {
        const u32 scissor[]{3, v.bottom << 16 | v.left, (v.top - 1) << 16 | (v.right - 1)};
        w.run(reg::ScissorMode, scissor, 3);
    } else {
        w.one(reg::ScissorMode, 0);
    }
    transform(w, v);
    using native::Factor;
    constexpr u32 over = native::blendWord(Factor::SourceAlpha, Factor::OneMinusSourceAlpha,
                                           Factor::One, Factor::OneMinusSourceAlpha);
    w.one(reg::BlendFunction, v.replace ? native::kNoBlend : over);
    if (image) {
        texture(w, 0, *image);
        if (mask) {
            texture(w, 1, *mask);
        }
        w.one(reg::UnitConfig, 1u << 16, 4);
    }
    w.one(reg::UnitConfig, 0x1000 | (mask ? 3 : image ? 1 : 0), 0xB);
    // INTERPOLATE(texture0, primary color, texture1), or REPLACE.
    const u32 source = mask ? 0x403 : image ? 3 : 0;
    const u32 stage[]{source * 0x10001u, 0, mask ? 0x40004u : 0u, 0, 0};
    w.run(reg::kStage[0], stage, 5);
    w.one(reg::PrimitiveConfig, 0x300, 2);
    w.one(reg::PrimitiveRestart, 1);
    w.one(reg::IndexBuffer, 0x80000000 | (osConvertVirtToPhys(indices_) - base + first * 12));
    w.one(reg::VertexCount, count * 6);
    w.one(reg::FirstVertex, 0);
    w.one(reg::GeometryConfig, 0x100, 2);
    w.one(reg::GeometryConfig2, 0x100, 2);
    w.one(reg::StartDraw, 0, 1);
    w.one(reg::DrawElements, 1);
    w.one(reg::StartDraw, 1, 1);
    w.one(reg::GeometryConfig, 0, 2);
    w.one(reg::GeometryConfig2, 0, 2);
    w.one(reg::VertexFunction, 1);
    w.one(reg::PrimitiveConfig, 0, 8);
    w.one(reg::PrimitiveConfig, 0, 8);
    offset_ += w.size();
    return true;
}

bool QuadList::nearest(const QuadView& view, QuadRect dst, const QuadTexture& image, QuadRect src,
                       const QuadTexture& scratch) {
    auto fits = [](QuadRect r, unsigned w, unsigned h) {
        return r.width && r.height && r.x < w && r.y < h && r.width <= w - r.x && r.height <= h - r.y;
    };
    if (!buffer_ || !valid(image) || !valid(scratch) || scratch.format != native::PixelFormat::RGBA8 ||
        scratch.data == image.data || scratch.data == view.target || view.sx != 1 || view.sy != 1 ||
        view.tx || view.ty || !fits(src, image.width, image.height) ||
        !fits(dst, view.rotated ? view.height : view.width, view.rotated ? view.width : view.height) ||
        dst.width > scratch.width || src.height > scratch.height ||
        dst.width + dst.height > available()) {
        return false;
    }

    // A scaled render target can have extra samples between native texel centers.
    // Hold one coordinate constant per strip. Each pass needs only one indexed draw.
    const auto offset = offset_;
    auto* target = target_;
    const auto width = width_, height = height_;
    const auto first = used_;
    auto* v = reserve(dst.width + dst.height);
    auto box = [&](float x, float y, float w, float h, float l, float t, float r, float b) {
        v[0] = {{x, y, 0}, {l, t}, {}, 0};
        v[1] = {{x + w, y, 0}, {r, t}, {}, 0};
        v[2] = {{x, y + h, 0}, {l, b}, {}, 0};
        v[3] = {{x + w, y + h, 0}, {r, b}, {}, 0};
        v += 4;
    };
    const auto center = [](unsigned n, unsigned from, unsigned to) {
        return float(((2 * n + 1) * from) / (2 * to)) + .5f;
    };
    const float top = 1 - float(src.y) / image.height;
    const float bottom = 1 - float(src.y + src.height) / image.height;
    for (unsigned x = 0; x < dst.width; ++x) {
        const float u = (src.x + center(x, src.width, dst.width)) / image.width;
        box(x, 0, 1, src.height, u, top, u, bottom);
    }
    const float right = float(dst.width) / scratch.width;
    for (unsigned y = 0; y < dst.height; ++y) {
        const float t = 1 - center(y, src.height, dst.height) / scratch.height;
        box(dst.x, dst.y + y, dst.width, 1, 0, t, right, t);
    }
    QuadView tmp{const_cast<void*>(scratch.data), scratch.width, scratch.height, false, true};
    if (draw(tmp, first, dst.width, &image) && draw(view, first + dst.width, dst.height, &scratch)) {
        return true;
    }
    used_ = first;
    offset_ = offset;
    target_ = target;
    width_ = width;
    height_ = height;
    return false;
}

QuadList::Segment QuadList::split() {
    if (start_ == offset_) {
        return {};
    }
    Words w(buffer_ + offset_, buffer_ + limit_);
    w.one(reg::PictureFlush, 1);
    w.one(reg::PictureInvalidate, 1);
    w.finish(offset_); // Align the end of the segment, and with it the start of the next one.
    offset_ += w.size();
    Segment part{buffer_ + start_, offset_ - start_};
    start_ = offset_;
    target_ = nullptr;
    return part;
}
} // namespace citrogx

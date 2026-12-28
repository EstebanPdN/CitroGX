// Command lists, targets and the camera.
#include "painter_parts.hpp"
#include "matrix.hpp"
#include "citrogx/hand.hpp"

#include <algorithm>
#include <cmath>

namespace citrogx {

using namespace native;

// ---- Lists ----

// Restore GPU state at each frame boundary, including after a system applet.
void Painter::start() {
    Words& w = *w_;
    cellX_ = -1;
    uniformMask_ = 0;
    target(device::screen());
    w.one(reg::DepthFormat, 3); // 24 depth bits and 8 stencil bits.
    w.one(reg::PictureBlock32, 0);
    const u32 access[4]{15, 15, 3, 3};
    w.run(reg::ColorRead, access, 4);
    access_ = 0x03030F0F;

    // Depth decreases from 1 at the near plane to 0 at the far plane.
    const u32 depthMap[2]{float24(-1), 0};
    w.one(reg::DepthMapEnable, 1);
    w.run(reg::DepthMapScale, depthMap, 2);
    const u32 tests[4]{alphaTest_ = 0x10, marks_ = 0, markOperation_ = 0,
                       depth_ = kWriteColor | kWriteAlpha};
    w.run(reg::AlphaTest, tests, 4);
    w.one(reg::FaceCulling, cull_ = 0);
    w.one(reg::GasDepthFunction, 0, 8);
    w.one(reg::BlendColor, 0);
    w.one(reg::BlendFunction, blend_ = kNoBlend);
    w.one(reg::LogicOperation, logic_ = 0);
    w.one(reg::ColorOperation, operation_ = kBlending, 7);
    w.one(reg::FragmentShadow, 0x3C00);
    w.one(reg::EarlyDepthTest1, 0, 1);
    w.one(reg::EarlyDepthTest2, 0);
    w.one(reg::EarlyDepthFunction, 0, 1);
    w.one(reg::EarlyDepthData, 0, 7);
    w.one(reg::ClipPlane, 0);
    w.one(reg::ScissorMode, 0);
    w.one(reg::LightingEnable0, 0);
    w.one(reg::LightingEnable1, 1);
    w.one(reg::FogColor, 0);
    w.one(reg::Unit0Shadow, 1);

    w.copy(fixed_.program.data(), fixed_.program.size());

    // Supply fixed values for missing vertex attributes.
    static constexpr u32 none[36]{};
    w.one(reg::VertexBase, kVideoMemory >> 3);
    w.run(reg::VertexBuffer0, none, 36);
    w.one(reg::VertexInput, 0xA0000000 | 4, 0xB);
    w.one(reg::AttributeCount, 4);
    const u32 order[2]{0x43210, 0};
    w.run(reg::VertexPermutation, order, 2);
    constants(0x1E);

    for (auto& u : unit_) {
        std::fill(std::begin(u), std::end(u), kUnknown);
    }
    units_ = bools_ = buffer_ = format_ = entry_ = kUnknown;
    motion_ = 1; // Force the initial upload.
    motion(0);
    dropTexels();
}

// Keep the GPU state for the next list.
void Painter::endList(unsigned copy, const ReadEntry* read) {
    Words& w = *w_;
    w.one(reg::PictureFlush, 1);
    w.one(reg::PictureInvalidate, 1);
    if (copy == device::kNoCopy) {
        w.one(reg::EarlyDepthClear, 1);
    }
    w.finish();
    count_.part[count_.parts++] = {listStart_,
                                   std::size_t(w.at() - listStart_),
                                   copy,
                                   read ? read->to : nullptr,
                                   read ? read->first : u16(0),
                                   read ? read->columns : u16(0)};
    listStart_ = w.at();
}

// Discard cached texels. An address can hold new data.
void Painter::dropTexels() {
    w_->one(reg::UnitConfig, 1u << 16, 4);
    last_ = nullptr;
}

// ---- Targets ----

void Painter::target(const device::Target& t) {
    Words& w = *w_;
    w.one(reg::PictureInvalidate, 1);
    const u32 size = 0x01000000 | u32(t.height - 1) << 12 | t.width;
    const u32 place[3]{t.depth >> 3, t.color >> 3, size};
    w.run(reg::DepthPlace, place, 3);
    w.one(reg::RenderSize, size);
    w.one(reg::ColorFormat, t.format);
}

// Finish the current target before a switch. A later draw can read it as a texture.
void Painter::drawTo(const device::Target& t) {
    w_->one(reg::PictureFlush, 1);
    target(t);
    dropTexels();
}

// Draw to all pixels of a small target.
void Painter::into(const device::Target& t) {
    drawTo(t);
    const u32 viewport[4]{float24(t.width / 2.f), float31(2.f / t.width) << 1, float24(t.height / 2.f),
                          float31(2.f / t.height) << 1};
    w_->run(reg::ViewportWidth, viewport, 4);
    w_->one(reg::ViewportPlace, 0);
    w_->one(reg::ScissorMode, 0);
}

// Draw one quad over the whole target. Keep the scene camera and the pose cache.
void Painter::fill(const Surface& s) {
    static constexpr float identity[4][4]{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}};
    static constexpr float step[2]{1, 1};
    uniforms(R_Projection, 4, identity);
    surface(s, step, true);
    switches(false);
    motion(0);
    vertices(device::physical(fixed_.screenQuad), Vertex::kFlags, sizeof(Vertex));
    const Matrix* m = &kUnit;
    palette(&m, 1);
    indexed(device::physical(fixed_.quads), 6, false);
    sendProjection();
    last_ = nullptr;
}

// Switch between the screen and a cell of the silhouette atlas. Return the last entry consumed.
const Entry* Painter::silhouette(const SilhouetteEntry& e) {
    const bool small = e.number < kSilhouettes;
    if (small && !first_) { // Reuse silhouettes from the first frame of this step.
        const Entry* last = &e;
        while (last->next && !(last->kind == Kind::Silhouette &&
                               static_cast<const SilhouetteEntry*>(last)->number == kSilhouettes)) {
            last = last->next;
        }
        return last;
    }
    if (small && cellX_ < 0) {
        std::copy(window_, window_ + 4, pictureWindow_), pictureScissor_ = scissor_;
    }
    if (small != (cellX_ >= 0)) {
        drawTo(small ? device::silhouettes() : device::screen());
    }
    if (small) {
        cellX_ = int(e.number & 1) * int(kSilhouetteSize),
        cellY_ = int(e.number >> 1) * int(kSilhouetteSize);
        window(0, 0, float(kSilhouetteSize), float(kSilhouetteSize));
        ScissorEntry whole{};
        whole.width = whole.height = kSilhouetteSize;
        clip(whole);
    } else if (cellX_ >= 0) {
        cellX_ = -1;
        window(pictureWindow_[0], pictureWindow_[1], pictureWindow_[2], pictureWindow_[3]);
        clip(pictureScissor_);
    }
    return &e;
}

// Draw large soft quads to a small layer, then put the layer over the scene.
void Painter::mist(const BatchEntry& e) {
    // Reserve the complete pass before switching targets. Each extra quad
    // batch needs two words for the vertex offset and 30 for the draw.
    const u32 extra = e.count ? (e.count - 1) / (4 * kQuads) : 0;
    if (!fixed_.mist || cellX_ >= 0 || window_[0] != 0 || window_[1] != 0 ||
        window_[2] != device::kScreenWidth || window_[3] != device::kScreenHeight ||
        !w_->room(3 * kFillRoom + 32 * extra)) {
        batch(e);
        return;
    }
    into(device::mist());
    static constexpr auto zero =
        hand::look({{hand::keep(hand::Fixed), hand::keep(hand::Fixed), hand::Nothing}});
    static constexpr auto clear = hand::surface(zero, hand::pixels(hand::Opaque, hand::NoDepth));
    fill(clear);

    // Accumulate source-over into transparent black in the original order.
    // The field contains premultiplied RGB and the coverage of all layers.
    Surface fog = *e.surface;
    fog.pixel.blend = blendWord(Factor::SourceAlpha, Factor::OneMinusSourceAlpha, Factor::One,
                                Factor::OneMinusSourceAlpha);
    fog.pixel.depth |= kWriteAlpha;
    BatchEntry clouds = e;
    clouds.surface = &fog;
    batch(clouds);

    drawTo(device::screen());
    window(0, 0, device::kScreenWidth, device::kScreenHeight);
    clip(scissor_);
    static constexpr auto image = hand::look({{hand::keep(hand::Image0), hand::keep(hand::Image0)}});
    Surface overlay =
        hand::surface(image, hand::pixels({Factor::One, Factor::OneMinusSourceAlpha}, hand::NoDepth));
    overlay.image[0] = fixed_.mist;
    fill(overlay);
}

// ---- Camera ----

// Set the camera. In an intermediate picture, use the middle of the last two steps.
void Painter::eye(const Eye& e) {
    const auto(*p)[4] = e.projection;
    float between[4][4];
    const bool blends = halfway_ && cellX_ < 0;
    view_ = e.view;
    half_ = kUnit;
    moving_ = blends && e.moves && !e.flat;
    vertexPart_ = moving_ || (blends && e.flat) ? -0.5f / kMovementOne : 0.f;
    if (!inverse(e.view, back_)) {
        back_ = kUnit;
    }
    if (moving_) {
        view_ = halfwayView(e.before, e.view);
        half_ = product(view_, back_);
        if (!inverse(view_, back_)) {
            back_ = kUnit;
        }
        for (int r = 0; r < 4; ++r) {
            for (int c = 0; c < 4; ++c) {
                between[r][c] = (e.projection[r][c] + e.projectionBefore[r][c]) * 0.5f;
            }
        }
        p = between;
    }
    std::memcpy(projection_, p, sizeof projection_);
    sendProjection();
    ++stamp_; // Invalidate the pose cache.
    used_ = 0;
    last_ = nullptr; // Light positions depend on the view.
}

// Compare the exact bits. Upload one span from the first changed row to the last.
void Painter::uniforms(unsigned first, unsigned count, const float (*values)[4]) {
    static_assert(R_Movement - R_Projection < sizeof(uniforms_) / sizeof(uniforms_[0]));
    const unsigned offset = first - R_Projection;
    unsigned start = count, end = 0;
    for (unsigned i = 0; i < count; ++i) {
        const unsigned index = offset + i;
        const u32 bit = 1u << index;
        if ((uniformMask_ & bit) &&
            !std::memcmp(uniforms_[index], values[i], sizeof uniforms_[index])) {
            continue;
        }
        uniformMask_ |= bit;
        std::memcpy(uniforms_[index], values[i], sizeof uniforms_[index]);
        start = std::min(start, i);
        end = i + 1;
    }
    if (start < end) {
        w_->rows(first + start, end - start, values + start);
    }
}

void Painter::sendProjection() {
    // Rotate the projection only for the screen.
    float turned[4][4];
    std::memcpy(turned, projection_, sizeof turned);
    if (cellX_ < 0) {
        for (int c = 0; c < 4; ++c) {
            turned[0][c] = projection_[1][c], turned[1][c] = -projection_[0][c];
        }
    }
    uniforms(R_Projection, 4, turned);
}

// Set a viewport from the top left of the screen or of the silhouette cell.
void Painter::window(float x, float y, float width, float height) {
    if (!(width > 0 && height > 0)) {
        return;
    }
    window_[0] = x, window_[1] = y, window_[2] = width, window_[3] = height;
    clipSides();
    if (last_ && plain_) {
        last_ = nullptr; // Screen UVs depend on the viewport.
    }
    const bool small = cellX_ >= 0;
    const float w = small ? width : height, h = small ? height : width;
    const u32 v[4]{float24(w / 2), float31(2 / w) << 1, float24(h / 2), float31(2 / h) << 1};
    w_->run(reg::ViewportWidth, v, 4);
    int left = int(device::kScreenHeight) - int(y + height),
        low = int(device::kScreenWidth) - int(x + width);
    if (small) {
        left = cellX_ + int(x), low = cellY_ + int(kSilhouetteSize) - int(y + height);
    }
    w_->one(reg::ViewportPlace, u32(low & 0x3FF) << 16 | u32(left & 0x3FF));
}

void Painter::clip(const ScissorEntry& e) {
    scissor_ = e;
    clipSides();
    if (!e.width) { // Exclude the entire target.
        const device::Target& t = cellX_ < 0 ? device::screen() : device::silhouettes();
        const u32 none[3]{1, 0, u32(t.height - 1) << 16 | (t.width - 1u)};
        w_->run(reg::ScissorMode, none, 3);
        return;
    }
    unsigned left = device::kScreenHeight - unsigned(e.y + e.height),
             low = device::kScreenWidth - unsigned(e.x + e.width);
    unsigned across = unsigned(e.height), up = unsigned(e.width);
    if (cellX_ >= 0) {
        left = unsigned(cellX_ + e.x), low = unsigned(cellY_ + int(kSilhouetteSize) - e.y - e.height);
        across = unsigned(e.width), up = unsigned(e.height);
    }
    const u32 words[3]{3, low << 16 | left, (low + up - 1) << 16 | (left + across - 1)};
    w_->run(reg::ScissorMode, words, 3);
}

// Move the frustum sides to the scissor. Allow two pixels for viewport rounding and edge coverage.
void Painter::clipSides() {
    auto& side = side_;
    std::fill_n(side, 4, 1.f);
    if (cellX_ < 0 && scissor_.width > 0 && scissor_.height > 0 && window_[2] > 0 && window_[3] > 0) {
        const float left = scissor_.x - window_[0], top = scissor_.y - window_[1];
        const float dx = 2.f / window_[2], dy = 2.f / window_[3];
        side[0] -= std::max(0.f, left - 2) * dx;
        side[1] -= std::max(0.f, window_[2] - left - scissor_.width - 2) * dx;
        side[2] -= std::max(0.f, window_[3] - top - scissor_.height - 2) * dy;
        side[3] -= std::max(0.f, top - 2) * dy;
    }
}

// ---- Copies of the screen ----

// Find a draw that reads the copy before the next copy of the same type replaces it.
static bool shows(const CopyEntry& c) {
    const Surface* before = nullptr;
    for (const Entry* e = c.next; e; e = e->next) {
        const Surface* s = nullptr;
        if (e->kind == Kind::Mesh || e->kind == Kind::Copies) {
            s = static_cast<const MeshEntry*>(e)->surface;
        } else if (e->kind == Kind::Batch || e->kind == Kind::Mist) {
            s = static_cast<const BatchEntry*>(e)->surface;
        } else if (e->kind == Kind::Copy && static_cast<const CopyEntry*>(e)->copy == c.copy) {
            return false;
        }
        if (!s || s == before) {
            continue;
        }
        before = s;
        for (unsigned u = 0; u < 3; ++u) {
            if (s->look->unit[u] != U_None && s->image[u] && s->image[u]->flags & ImageFrame &&
                s->image[u]->picture == u8(c.copy)) {
                return true;
            }
        }
    }
    return false;
}

void Painter::copy(const CopyEntry& c) {
    if (unsigned(c.copy) >= device::kCopies || count_.parts + 1 >= device::kMostParts) {
        return;
    }
    if (!c.looked) {
        c.shown = shows(c), c.looked = true;
    }
    if (!c.shown && !c.keep) {
        return;
    }
    // The screen copy is rotated. Exclude one screen pixel at the upper
    // and right edges of a half-size copy to keep filtering inside the image.
    const float width = float(device::kScreenWidth), height = float(device::kScreenHeight),
                rim = c.copy == Copy::Soft ? 1.f : 0.f;
    const float across = (width - rim) / width / 512, up = (height - rim) / height / 256;
    covers_[unsigned(c.copy)] = {(height - rim) / 256 - c.y * up,
                                 -c.height * up,
                                 1 - c.x * across,
                                 -c.width * across,
                                 (height - std::max(rim, 0.5f)) / 256,
                                 1 - (width - std::max(rim, 0.5f)) / 512,
                                 c.width,
                                 c.height};
    endList(unsigned(c.copy));
    dropTexels();
}

void Painter::read(const ReadEntry& e) {
    const bool own = e.columns == kWholePicture; // Both frames use this copy.
    if ((halfway_ && !own) || count_.parts + 1 >= device::kMostParts) {
        return;
    }
    endList(own ? device::kKeep : e.columns ? device::kReadDepth : device::kRead, &e);
    if (own) {
        dropTexels();
    }
}

// ---- Pictures ----

Count Painter::paint(const Record& record, bool halfway, bool first, Words& out) {
    bounds_.begin();
    w_ = &out;
    halfway_ = halfway;
    first_ = first;
    count_ = {};
    listStart_ = out.at();
    view_ = half_ = back_ = kUnit;
    moving_ = false;
    vertexPart_ = 0;
    ++stamp_;
    used_ = 0;
    video_.begin();
    if (!out.room(fixed_.program.size() + kStartRoom)) {
        count_.overflow = true;
        if (out.room(10)) {
            endList(device::kNoCopy);
        }
        count_.words = unsigned(out.size());
        return count_;
    }
    start();
    window(0, 0, device::kScreenWidth, device::kScreenHeight);
    ScissorEntry whole{};
    whole.width = device::kScreenWidth, whole.height = device::kScreenHeight;
    clip(whole);
    constexpr float across = float(device::kScreenWidth) / 512, up = float(device::kScreenHeight) / 256;
    covers_[kOwnPicture] = {up,
                            -up,
                            1,
                            -across,
                            up - 0.5f / 256,
                            1 - across + 0.5f / 512,
                            float(device::kScreenWidth),
                            float(device::kScreenHeight)};
    for (const Entry* e = record.first; e; e = e->next) {
        if (!out.room(kSurfaceRoom + kGroupRoom + 32)) { // One draw, two spare commands and the end.
            count_.overflow = true;
            break;
        }
        const unsigned before = count_.draws;
        const Entry* const source = e;
        switch (e->kind) {
        case Kind::Camera:
            eye(*static_cast<const CameraEntry*>(e)->eye);
            break;
        case Kind::Viewport: {
            const auto& v = *static_cast<const ViewportEntry*>(e);
            window(v.x, v.y, v.width, v.height);
            break;
        }
        case Kind::Scissor:
            clip(*static_cast<const ScissorEntry*>(e));
            break;
        case Kind::Mesh:
            mesh(*static_cast<const MeshEntry*>(e));
            break;
        case Kind::Copies:
            copies(*static_cast<const MeshEntry*>(e));
            break;
        case Kind::Batch:
            batch(*static_cast<const BatchEntry*>(e));
            break;
        case Kind::Mist:
            mist(*static_cast<const BatchEntry*>(e));
            break;
        case Kind::Post:
            post(static_cast<const PostEntry*>(e)->settings);
            break;
        case Kind::Copy:
            copy(*static_cast<const CopyEntry*>(e));
            break;
        case Kind::Read:
            read(*static_cast<const ReadEntry*>(e));
            break;
        case Kind::Silhouette:
            e = silhouette(*static_cast<const SilhouetteEntry*>(e));
            break;
        }
        if (notes) {
            for (unsigned d = before; d < std::min(count_.draws, kNotes); ++d) {
                notes[d] = source;
            }
        }
    }
    endList(device::kNoCopy);
    count_.words = unsigned(out.size());
    return count_;
}

} // namespace citrogx

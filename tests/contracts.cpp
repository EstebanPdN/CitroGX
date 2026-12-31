#include <citrogx/commands.hpp>
#include <citrogx/draw.hpp>
#include <citrogx/ds.hpp>
#include <citrogx/hand.hpp>
#include <citrogx/native_format.h>
#include <citrogx/packets.hpp>
#include <citrogx/parameters.hpp>
#include <citrogx/render.hpp>

#include "ds_arithmetic.hpp"
#include "ds_geometry.hpp"
#include "ds_layers.hpp"
#include "ds_lighting.hpp"
#include "ds_mixer.hpp"
#include "ds_submission.hpp"
#include "lua50_contract.hpp"
#include "lua50_flow.hpp"
#include "gx_geometry_contract.hpp"
#include "gx_state_contract.hpp"
#include "gx_alpha_contract.hpp"
#include "gx_data_contract.hpp"
#include "gx_context_contract.hpp"
#include "lua50_host.hpp"
#include "matrix.hpp"
#include "record.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <limits>
#include <type_traits>

#ifdef __3DS__
#include <3ds.h>
#endif

namespace {
namespace gx = citrogx;

#define CHECK(condition)                                                                               \
    do {                                                                                               \
        if (!(condition)) {                                                                            \
            std::fprintf(stderr, "%s:%d: %s failed\n", __func__, __LINE__, #condition);                \
            return false;                                                                              \
        }                                                                                              \
    } while (false)

bool stepMemoryGrowsFromBothEnds() {
    alignas(32) std::uint8_t memory[128]{};
    gx::Record record;
    record.place(memory, sizeof memory);
    CHECK(record.bytes(1) == memory);
    CHECK(record.vertexBytes(33) == memory + 64);
    CHECK(record.bytes(9) == memory + 8);
    CHECK(record.vertexBytes(1) == memory + 32);
    CHECK(record.recordSize() == 24 && record.vertexSize() == 96);
    CHECK(record.bytes(8) == memory + 24);
    CHECK(record.vertexStart() == memory + record.recordSize());
    CHECK(!record.bytes(1) && !record.vertexBytes(1));
    CHECK(record.lost == 2);
    return true;
}

bool failedAllocationsLeaveSpaceAvailable() {
    alignas(32) std::uint8_t memory[64]{};
    gx::Record record;
    record.place(memory, sizeof memory);
    for (std::size_t size : {std::size_t{0}, std::size_t{65}, SIZE_MAX}) {
        CHECK(!record.bytes(size));
        CHECK(!record.vertexBytes(size));
    }
    CHECK(record.lost == 6);
    CHECK(record.vertexBytes(32) == memory + 32);
    CHECK(record.bytes(32) == memory);
    return true;
}

bool rewindPreservesStorageAndReplacesTail() {
    alignas(32) std::uint8_t memory[256]{};
    gx::Record record;
    record.place(memory, sizeof memory);
    const auto start = record.mark();
    auto* camera = record.add<gx::CameraEntry>(gx::Kind::Camera);
    CHECK(camera && record.first == camera && camera->kind == gx::Kind::Camera);
    const auto mark = record.mark();
    auto* draw = record.add<gx::BatchEntry>(gx::Kind::Batch);
    CHECK(draw && camera->next == draw && !record.isLast(camera));
    draw->vertices = record.vertexBytes(3 * sizeof(gx::PlainVertex));
    CHECK(draw->vertices && record.isLast(draw));
    const auto used = record.recordSize();
    record.rewind(mark);
    CHECK(record.recordSize() == used && record.vertexSize() == 64);
    CHECK(record.isLast(camera) && !camera->next);
    auto* copy = record.add<gx::CopyEntry>(gx::Kind::Copy);
    CHECK(copy && camera->next == copy && !copy->next && record.isLast(copy));
    record.rewind(start);
    CHECK(!record.first && record.mark().last == &record.first);
    return true;
}

bool fullRecordKeepsLastDrawUntilReset() {
    alignas(32) std::uint8_t memory[64]{};
    gx::Record record;
    record.place(memory, sizeof memory);
    auto* entry = record.add<gx::ViewportEntry>(gx::Kind::Viewport);
    CHECK(entry && record.vertexBytes(32));
    CHECK(!record.add<gx::BatchEntry>(gx::Kind::Batch));
    CHECK(record.lost == 1 && record.isLast(entry) && !entry->next);
    record.clear = 0xff;
    record.questions = 1;
    record.empty();
    CHECK(!record.first && record.mark().last == &record.first);
    CHECK(!record.lost && !record.clear && !record.questions);
    CHECK(!record.recordSize() && !record.vertexSize());
    CHECK(record.vertexBytes(sizeof memory) == memory);
    return true;
}

bool nearMatrix(const gx::Matrix& actual, const gx::Matrix& expected) {
    for (int row = 0; row < 3; ++row) {
        for (int col = 0; col < 4; ++col) {
            CHECK(std::fabs(actual.m[row][col] - expected.m[row][col]) < 1e-5f);
        }
    }
    return true;
}

bool affineProductAppliesRightTransformFirst() {
    const gx::Matrix a{{{0, -1, 0, 4}, {1, 0, 0, 5}, {0, 0, 1, 6}}};
    const gx::Matrix b{{{2, 1, 0, 3}, {0, 3, 0, 2}, {0, 0, -2, 1}}};
    const auto m = gx::product(a, b);
    const float point[]{1, 2, 3};
    float result[3]{};
    gx::apply(m, point, result);
    CHECK(result[0] == -4 && result[1] == 12 && result[2] == 1);
    gx::Matrix inverse{};
    CHECK(gx::inverse(m, inverse));
    CHECK(nearMatrix(gx::product(m, inverse), gx::kUnit));
    CHECK(nearMatrix(gx::product(inverse, m), gx::kUnit));
    return true;
}

bool singularInverseLeavesOutputIntact() {
    const gx::Matrix singular{{{1, 2, 3, 4}, {2, 4, 6, 8}, {0, 0, 1, 2}}};
    auto out = gx::kUnit;
    CHECK(!gx::inverse(singular, out));
    CHECK(nearMatrix(out, gx::kUnit));
    return true;
}

bool poseMidpointRestoresScaleAndPreservesShear() {
    const gx::Matrix a{{{2, 0, 0, 0}, {0, 2, 0, 0}, {0, 0, -2, 0}}};
    const gx::Matrix b{{{0, -2, 0, 6}, {2, 0, 0, 4}, {0, 0, -2, 2}}};
    const float s = std::sqrt(2.f);
    CHECK(nearMatrix(gx::middlePose(a, b), {{{s, -s, 0, 3}, {s, s, 0, 2}, {0, 0, -2, 1}}}));
    auto shear = gx::kUnit;
    shear.m[0][1] = 2;
    auto expected = gx::kUnit;
    expected.m[0][1] = 1;
    CHECK(nearMatrix(gx::middlePose(gx::kUnit, shear), expected));
    return true;
}

bool viewMidpointUsesWorldSpaceEye() {
    const gx::Matrix view{{{0, -1, 0, 0}, {1, 0, 0, -4}, {0, 0, 1, 0}}};
    const float s = std::sqrt(.5f);
    CHECK(nearMatrix(gx::halfwayView(gx::kUnit, view),
                     {{{s, -s, 0, -2 * s}, {s, s, 0, -2 * s}, {0, 0, 1, 0}}}));
    const gx::Matrix opposite{{{-1, 0, 0, 2}, {0, 1, 0, 0}, {0, 0, -1, 0}}};
    CHECK(nearMatrix(gx::halfwayView(gx::kUnit, opposite), opposite));
    CHECK(nearMatrix(gx::middlePose(gx::kUnit, opposite), gx::kUnit));
    return true;
}

bool movementTruncatesAndRejectsInvalidAxes() {
    const auto m = gx::movement(1.99f, -1.99f, 999.96875f);
    CHECK(m.x == 63 && m.y == -63 && m.z == 31999 && m.zero == 0);
    for (float bad : {1000.f, -1000.f, std::numeric_limits<float>::infinity(),
                      std::numeric_limits<float>::quiet_NaN()}) {
        const auto stopped = gx::movement(1, bad, 2);
        CHECK(!stopped.x && !stopped.y && !stopped.z && !stopped.zero);
    }
    return true;
}

bool registerRunsPadToEvenWords() {
    gx::u32 buffer[12];
    std::fill_n(buffer, 12, 0xffffffff);
    gx::Words words(buffer, buffer + 12);
    const gx::u32 values[]{10, 20, 30};
    words.run(0x40, nullptr, 0);
    words.copy(nullptr, 0);
    words.rows(0, 0, nullptr);
    words.matrices(0, 0, nullptr);
    CHECK(!words.size() && words.room(12) && !words.room(13));
    words.one(0x123, 7, 5);
    words.run(0x40, values, 2);
    words.run(0x80, values, 3);
    CHECK(words.room(2) && !words.room(3));
    words.copy(values, 2);
    constexpr gx::u32 expected[]{7, 0x00050123, 10, 0x801f0040, 20, 0, 10, 0x802f0080, 20, 30, 10, 20};
    CHECK(words.size() == 12 && !words.room(1));
    CHECK(std::equal(std::begin(expected), std::end(expected), buffer));
    return true;
}

bool fixedPacketsKeepTheirHeaders() {
    namespace pk = gx::packets;
    static_assert(pk::kIndexed[0].size() == 30 && pk::kArrays[0].size() == 22);
    constexpr auto state = [] {
        std::array<gx::u32, 8> words{};
        pk::masked<gx::reg::GasDepthFunction, 8>(words.data(), 0x03000000);
        pk::masked<gx::reg::ColorOperation, 7>(words.data() + 2, 0x100);
        pk::buffer0(words.data() + 4, 0x1234, 0x210, 0x30100000);
        return words;
    }();
    constexpr gx::u32 expected[]{0x03000000, 0x00080126, 0x100, 0x00070100,
                                 0x1234,     0x802f0203, 0x210, 0x30100000};
    CHECK(std::equal(state.begin(), state.end(), std::begin(expected)));
    for (unsigned i = 0; i < 3; ++i) {
        std::array<gx::u32, 22> dst{};
        gx::Words out(dst.data(), dst.data() + dst.size());
        CHECK(out.arrays(i << 8, 9, 12));
        CHECK(dst[0] == (i << 8) && dst[6] == 9 && dst[8] == 12);
        dst[6] = dst[8] = 0;
        CHECK(dst == pk::kArrays[i]);
    }
    for (bool strip : {false, true}) {
        std::array<gx::u32, 30> dst{};
        gx::Words out(dst.data(), dst.data() + dst.size());
        CHECK(out.indexed(0x82, 12, strip));
        CHECK(dst[4] == 0x80000082 && dst[6] == 12);
        dst[4] = dst[6] = 0;
        CHECK(dst == pk::kIndexed[strip]);
    }
    return true;
}

bool combinerPacketsPreserveAlpha() {
    namespace pk = gx::packets;
    static_assert(pk::texture(false, true)[0] == 0x30000 && pk::tone(-8)[3] == 0x80000000);
#ifdef __3DS__
    static_assert(pk::tone(1)[0] ==
                  (GPU_TEVSOURCES(GPU_CONSTANT, GPU_PREVIOUS, GPU_CONSTANT) | (GPU_PREVIOUS << 16)));
    static_assert(pk::tone(1)[1] == GPU_TEVOPERANDS(0, 0, GPU_TEVOP_RGB_SRC_ALPHA));
    static_assert(pk::tone(1)[2] == GPU_INTERPOLATE);
#endif
    for (bool rgb : {false, true}) {
        for (bool alpha : {false, true}) {
            const auto& stage = pk::texture(rgb, alpha);
            const unsigned channels = (rgb ? 1u : 0u) | (alpha ? 0x10000u : 0u);
            const pk::Stage expected{3 * channels, 0, channels, 0xffffffff, 0};
            CHECK(stage == expected);
        }
    }
    const pk::Stage pass{0x000f000f, 0, 0, 0xffffffff, 0};
    CHECK(pk::tone(0) == pass);
    for (int level = -17; level <= 17; ++level) {
        if (level) {
            const pk::Stage expected{0x000f0efe, 0x200, 4, gx::ds::brightness(level), 0};
            CHECK(pk::tone(level) == expected);
        }
    }
    return true;
}

bool dsMaterialConstantsClampAndExpand() {
    using namespace gx::ds;
    CHECK(brightness(0) == 0 && brightness(-8) == 0x80000000 && brightness(8) == 0x80ffffff);
    CHECK(brightness(std::numeric_limits<int>::min()) == 0xff000000);
    CHECK(brightness(16) == 0xffffffff && brightness(17) == 0xffffffff);
    CHECK(fogColor(0x1f) == 0xff && fogColor(0x3e0) == 0xff00 && fogColor(0x7c00) == 0xff0000);
    CHECK(fogColor(0xffff8000u | 16u | (8u << 5) | (4u << 10)) == 0x214284);
    return true;
}

bool dsFogInterpolatesShiftedDepth() {
    std::array<std::uint8_t, 32> entries{};
    entries[0] = 2;
    entries[1] = 10;
    entries[31] = 255;
    const gx::ds::FogRamp fog{entries, 1, 6};
    CHECK(fog.density(0) == 2 && fog.density(512 + 8192) == 2);
    CHECK(fog.density(512 + 12288) == 6 && fog.density(512 + 16384) == 10);
    CHECK(fog.density(512 + 20480) == 5 && fog.density(0xffffff) == 128);
    const gx::ds::FogRamp wrapped{entries, 0, 15};
    CHECK(wrapped.density(1u << 19) == 2);
    CHECK(gx::ds::wDepth(0, -1, 0.5f) == 8192);
    CHECK(gx::ds::wDepth(0, -1, 0) == 0xffffff && gx::ds::wDepth(-1, -1, 0.5f) == 0xffffff);
    return true;
}

bool dsFogFitsClampedVisibility() {
    std::array<std::uint8_t, 32> entries{};
    entries.fill(64);
    const gx::ds::FogRamp fog{entries, 0, 6};
    std::array<float, 256> lut{};
    float error = 1;
    fog.lookup(0, -1, lut.data(), &error);
    CHECK(error == 0 && fog.visibility(0, -1, 1) == 0.5f);
    for (unsigned i = 0; i < 128; ++i) {
        CHECK(lut[i] == 0.5f && lut[i + 128] == 0);
    }
    entries.fill(127);
    entries[0] = 0;
    fog.lookup(0, -1, lut.data(), &error);
    CHECK(lut[0] == 0 && lut[64] == 1 && lut[48] > 0 && lut[48] < 1 && lut[48 + 128] > 0);
    CHECK(error > 0 && error < 0.03f);
    for (unsigned i = 0; i < 128; ++i) {
        CHECK(lut[i] >= 0 && lut[i] <= 1);
        const float end = lut[i] + lut[i + 128];
        CHECK(end >= 0 && end <= 1);
    }
    const auto expected = lut;
    lut.fill(-1);
    fog.lookup(0, -1, lut.data());
    CHECK(lut == expected);
    return true;
}

bool maskedWritesCheckTheRegisterRange() {
    gx::u32 buffer[8];
    std::fill_n(buffer, 8, 42);
    gx::Words words(buffer, buffer + 8);
    CHECK(!words.write(0x2ff, 1, true, nullptr, 2));
    CHECK(!words.write(0x40, 16, false, nullptr, 1));
    CHECK(!words.write(0x40, 15, false, nullptr, 8));
    CHECK(!words.size() && buffer[0] == 42);
    CHECK(words.write(0x2fe, 5, true, nullptr, 2));
    const gx::u32 values[]{11, 22, 33};
    CHECK(words.write(0x2ff, 8, false, values, 3));
    constexpr gx::u32 expected[]{0, 0x801502fe, 0, 0, 11, 0x002802ff, 22, 33};
    CHECK(words.size() == 8 && std::equal(std::begin(expected), std::end(expected), buffer));
    return true;
}

bool repeatedWritesKeepTheRegister() {
    gx::u32 values[256]{10, 20, 30};
    gx::u32 buffer[262]{};
    gx::Words words(buffer, buffer + 262);
    CHECK(!words.repeat(0x300, values, 1));
    CHECK(!words.repeat(0x40, values, 0) && !words.repeat(0x40, values, 257));
    CHECK(words.repeat(0x2c1, values, 3));
    CHECK(buffer[0] == 10 && buffer[1] == 0x002f02c1 && buffer[2] == 20 && buffer[3] == 30);
    values[255] = 42;
    CHECK(words.repeat(0x2c1, values, 256));
    CHECK(buffer[5] == 0x0fff02c1 && buffer[260] == 42 && buffer[261] == 0);
    CHECK(!words.repeat(0x40, values, 1) && words.size() == 262);
    return true;
}

bool packedRowsSplitAtSixtyFour() {
    gx::u32 rows[96 * 4];
    for (unsigned i = 0; i < 96 * 4; ++i) {
        rows[i] = 1 + i;
    }
    std::array<gx::u32, 392> buffer{};
    buffer.fill(42);
    const auto untouched = buffer;
    gx::Words shortList(buffer.data(), buffer.data() + 391);
    CHECK(!shortList.packedRows(0, 96, rows));
    CHECK(!shortList.packedRows(0, 0, rows) && !shortList.packedRows(0, 1, nullptr));
    CHECK(!shortList.packedRows(95, 2, rows) && !shortList.packedRows(96, 1, rows));
    CHECK(!shortList.packedRows(0, 1, rows, -1));
    CHECK(shortList.size() == 0 && buffer == untouched);
    gx::Words words(buffer.data(), buffer.data() + buffer.size());
    CHECK(words.packedRows(0, 96, rows) && words.size() == 392);
    CHECK(buffer[0] == 0x80000000 && buffer[1] == 0x000f02c0);
    CHECK(buffer[2] == 1 && buffer[3] == 0x0fff02c1 && buffer[259] == 0);
    CHECK(std::equal(rows + 1, rows + 256, buffer.begin() + 4));
    CHECK(buffer[260] == 0x80000040 && buffer[261] == 0x000f02c0);
    CHECK(buffer[262] == 257 && buffer[263] == 0x07ff02c1 && buffer[391] == 0);
    CHECK(std::equal(rows + 257, rows + 384, buffer.begin() + 264));
    gx::Words geometry(buffer.data(), buffer.data() + 8);
    CHECK(geometry.packedRows(95, 1, rows, -0x30));
    constexpr gx::u32 expected[]{0x8000005f, 0x000f0290, 1, 0x003f0291, 2, 3, 4, 0};
    CHECK(std::equal(std::begin(expected), std::end(expected), buffer.begin()));
    return true;
}

bool drawsRequireTheWholePacket() {
    std::array<gx::u32, 52> buffer{};
    const auto untouched = buffer;
    gx::Words shortList(buffer.data(), buffer.data() + 29);
    CHECK(!shortList.indexed(0x100, 3));
    CHECK(shortList.size() == 0 && buffer == untouched);
    gx::Words words(buffer.data(), buffer.data() + buffer.size());
    CHECK(!words.indexed(1, 3) && !words.indexed(0, 2));
    CHECK(!words.arrays(3, 3) && !words.arrays(0, 0));
    CHECK(words.indexed(0x100, 6) && words.size() == 30);
    constexpr gx::u32 expected[]{
        0x300, 0x0002025e, 1,     0x000f025f, 0x80000100, 0x000f0227, 6, 0x000f0228, 0, 0x000f022a,
        0x100, 0x00020229, 0x100, 0x00020253, 0,          0x00010245, 1, 0x000f022f, 1, 0x00010245,
        0,     0x00020229, 0,     0x00020253, 1,          0x000f0231, 0, 0x0008025e, 0, 0x0008025e};
    CHECK(std::equal(std::begin(expected), std::end(expected), buffer.begin()));
    CHECK(words.arrays(0x200, 4, 7) && words.size() == 52);
    CHECK(buffer[30] == 0x200 && buffer[36] == 4 && buffer[38] == 7 && buffer[45] == 0x000f022e);
    CHECK(!words.arrays(0, 3));
    gx::Words strip(buffer.data(), buffer.data() + 30);
    CHECK(strip.indexed(0x80000100, 4, true));
    CHECK(buffer[0] == 0x100 && buffer[4] == 0x80000100 && !buffer[10] && !buffer[12]);
    return true;
}

bool residentDrawIsAtomic() {
    using namespace gx;
    std::array<u32, 34> a{}, b{};
    a.fill(0xdeadbeef);
    b = a;
    for (unsigned i = 0; i < 32; ++i) {
        Words w(a.data(), a.data() + i);
        CHECK(!draw::resident(w, 8, 2, 3) && !w.size() && a == b);
    }
    Words empty;
    CHECK(!draw::resident(empty, 0, 2, 3));
    Words w(a.data(), a.data() + 32);
    CHECK(!draw::resident(w, 8, 1, 3) && !draw::resident(w, 8, 0, 2));
    CHECK(!w.size() && a == b);
    CHECK(draw::resident<true>(w, 0x440, 0x222, 5) && w.size() == 32);
    Words reference(b.data(), b.data() + 32);
    reference.one(reg::VertexBuffer0, 0x440);
    CHECK(reference.indexed(0x222, 5, true) && a == b);
    return true;
}

bool staticQuadsRespectIndexCapacity() {
    using namespace gx;
    constexpr auto ix = draw::quadIndices<2>();
    static_assert(ix == std::array<u16, 12>{0, 1, 2, 0, 2, 3, 4, 5, 6, 4, 6, 7});
    std::array<u32, 64> a{}, b{};
    Words w(a.data(), a.data() + a.size()), ref(b.data(), b.data() + b.size());
    CHECK(!draw::quads<2>(w, 0, 0, 0) && !draw::quads<2>(w, 0, 0, 3));
    CHECK(!draw::quads<2>(w, 0, 0, ~0u) && !w.size() && a == b);
    CHECK(draw::quads<2>(w, 72, 0x200, 2) && draw::quads<2>(w, 264, 0x200, 1));
    ref.one(reg::VertexBuffer0, 72);
    CHECK(ref.indexed(0x200, 12));
    ref.one(reg::VertexBuffer0, 264);
    CHECK(ref.indexed(0x200, 6) && a == b);
    return true;
}

bool borrowedTailFinishesTheWholeList() {
    for (unsigned prefix : {0u, 2u, 4u, 6u}) {
        std::array<gx::u32, 12> buffer{};
        const auto length = 8u + (prefix & 2);
        buffer.fill(0x5a5a5a5a);
        const auto before = buffer;
        gx::Words shortList(buffer.data(), buffer.data() + length - 1);
        CHECK(!shortList.finishDraws(prefix) && shortList.size() == 0 && buffer == before);
        gx::Words list(buffer.data(), buffer.data() + length);
        CHECK(!list.finishDraws(prefix + 1) && buffer == before);
        CHECK(list.finishDraws(prefix) && list.size() == length && !((prefix + list.size()) & 3));
        CHECK(buffer[1] == 0x000f0111 && buffer[3] == 0x000f0110 && buffer[5] == 0x000f0063);
        CHECK(buffer[length - 2] == 0x12345678 && buffer[length - 1] == 0x000f0010);
        CHECK(buffer[length] == 0x5a5a5a5a);
    }
    return true;
}

bool finalizeAlignsToSixteenBytes() {
    for (unsigned prefix : {0u, 2u}) {
        gx::u32 buffer[5]{0, 0, 0, 0, 42};
        gx::Words words(buffer, buffer + 4);
        if (prefix) {
            words.one(0x40, 1);
        }
        words.finish();
        CHECK(words.size() == 4 && buffer[4] == 42);
        for (unsigned i = prefix; i < 4; i += 2) {
            CHECK(buffer[i] == 0x12345678 && buffer[i + 1] == 0x000f0010);
        }
    }
    // A list in parts counts the words before the writer.
    for (std::size_t before : {0u, 2u, 4u, 102u}) {
        gx::u32 buffer[8]{};
        gx::Words words(buffer, buffer + 8);
        words.one(0x111, 1);
        words.finish(before);
        CHECK((before + words.size()) % 4 == 0 && words.size() == (before & 2 ? 6u : 4u));
    }
    return true;
}

bool uniformRowsUseWzyxOrder() {
    constexpr float rows[][4]{{1, 2, 3, 4}, {-1, -2, -3, -4}};
    gx::u32 buffer[12];
    std::fill_n(buffer, 12, 0xffffffff);
    gx::Words words(buffer, buffer + 12);
    words.rows(5, 2, rows);
    constexpr gx::u32 expected[]{0x80000005, 0x000f02c0, 0x40800000, 0x007f02c1, 0x40400000, 0x40000000,
                                 0x3f800000, 0xc0800000, 0xc0400000, 0xc0000000, 0xbf800000, 0};
    CHECK(words.size() == 12 && std::equal(std::begin(expected), std::end(expected), buffer));
    return true;
}

bool fullPaletteMatchesContiguousUpload() {
    constexpr unsigned count = gx::native::kGroupMatrices;
    float rows[3 * count][4]{};
    const float (*matrices[count])[4];
    for (unsigned i = 0; i < count; ++i) {
        matrices[i] = rows + 3 * i;
        for (unsigned j = 0; j < 12; ++j) {
            rows[i * 3 + j / 4][j % 4] = float(12 * i + j);
        }
    }
    std::array<gx::u32, 12 * count + 4> a{}, b{};
    gx::Words palette(a.data(), a.data() + a.size());
    gx::Words contiguous(b.data(), b.data() + b.size());
    palette.matrices(0, count, matrices);
    contiguous.rows(0, 3 * count, rows);
    CHECK(palette.size() == a.size() && contiguous.size() == b.size());
    CHECK(a == b);
    return true;
}

bool picaFloatsEncodeSignFractionAndRange() {
    CHECK(gx::float24(-1.5f) == 0xbf8000 && gx::float31(-1.5f) == 0x5fc00000);
    CHECK(gx::float24(0x1p-80f) == 0 && gx::float31(-0.f) == 0x40000000);
    CHECK(gx::float24(-0x1p80f) == 0xff0000 && gx::float31(0x1p80f) == 0x3f800000);
    return true;
}

bool textureFormatsAndRelativeOffsets() {
    constexpr unsigned bits[]{32, 24, 16, 16, 16, 16, 16, 8, 8, 8, 4, 4, 4, 8};
    for (unsigned i = 0; i < std::size(bits); ++i) {
        CHECK(gx::native::bitsPerPixel(gx::native::PixelFormat(i)) == bits[i]);
    }
    CHECK(gx::native::bitsPerPixel(gx::native::PixelFormat(255)) == 0);
    gx::native::Image images[3]{};
    images[1].data = sizeof(gx::native::Image);
    CHECK(gx::pixelsOf(&images[1]) == &images[2]);
    images[1].data = -int(sizeof(gx::native::Image));
    CHECK(gx::pixelsOf(&images[1]) == &images[0]);
    return true;
}

bool mortonTilesCoverEachTexelOnce() {
    CHECK(gx::native::texelIndex(5, 2, 32) == 25);
    CHECK(gx::native::texelIndex(8, 0, 32) == 64);
    CHECK(gx::native::texelIndex(0, 8, 32) == 256);
    std::array<bool, 32 * 16> seen{};
    for (unsigned y = 0; y < 16; ++y) {
        for (unsigned x = 0; x < 32; ++x) {
            const auto index = gx::native::texelIndex(x, y, 32);
            CHECK(index < seen.size() && !seen[index]);
            seen[index] = true;
        }
    }
    return true;
}

bool materialParametersClampWrapAndRejectForwardReads() {
    using namespace citrogx::native;
    Registers colors{};
    colors.color[0][0] = -1;
    colors.color[0][1] = 300;
    colors.fog[2] = 99;
    Look look{};
    look.derivedCount = 6;
    look.derived[0] = {P_Zero, P_One, P_Eighth + 4, P_Zero, 0, 0, 0, 0};
    look.derived[1] = {P_Derived, P_Zero, P_Zero, P_One, 1, 1, 0, 0};
    look.derived[2] = {P_One, P_Zero, P_Zero, P_Zero, 1, 0, 1, 0};
    look.derived[3] = {P_Sum + 1, P_Zero, P_Zero, P_One, 0, 0, 0, 0};
    look.derived[4] = {P_Derived + 5, P_Zero, P_Zero, P_One, 0, 0, 0, 0};
    look.derived[5] = {P_One, P_Zero, P_Zero, P_Zero, 0, 3, 0, 0};
    std::uint8_t values[P_Count];
    std::fill_n(values, P_Count, 42);
    parametersOf(look, colors, values);
    CHECK(values[P_Color] == 255 && values[P_Color + 1] == 44);
    CHECK(values[P_Sum] == 0 && values[P_Sum + 1] == 255);
    CHECK(values[P_Fog + 2] == 99 && values[P_Fog + 3] == 255);
    CHECK(values[P_Derived] == 128 && values[P_Derived + 1] == 254);
    CHECK(values[P_Derived + 2] == 1 && values[P_Derived + 3] == 255);
    for (unsigned i = P_Derived + 4; i < P_Sum; ++i) {
        CHECK(values[i] == 0);
    }
    return true;
}

template <gx::hand::Stage... stages>
concept ConstantLook =
    requires { typename std::integral_constant<unsigned, gx::hand::look({stages...}).stageCount>; };

bool materialRejectsIllegalStagesAtCompileTime() {
    using namespace citrogx::hand;
    constexpr Stage plain{keep(Raster), keep(Raster)};
    constexpr Stage buffer{keep(Start), keep(Before)};
    constexpr Stage threeReads{mix(Image0, Image1, Raster), keep(Raster)};
    CHECK((ConstantLook<threeReads, buffer>));
    CHECK(!ConstantLook<buffer>);
    CHECK((!ConstantLook<plain, threeReads>));
    CHECK((ConstantLook<plain, plain, plain, plain, plain, plain>));
    CHECK((!ConstantLook<plain, plain, plain, plain, plain, plain, plain>));
    return true;
}

bool materialRejectsInvalidIndices() {
    using namespace citrogx::hand;
    auto material = look({{keep(Raster), keep(Raster)}});
    CHECK(gx::native::validLook(material));
    CHECK(!gx::native::validLook(look({{keep(Start), keep(Raster)}})));
    CHECK(!gx::native::validLook(from(material, 3, gx::native::Generator::Texture0)));
    CHECK(!gx::native::validLook(from(material, 1, gx::native::Generator::Texture0, true)));
    material.stage[0].constant[2] = gx::native::P_Count;
    CHECK(!gx::native::validLook(material));
    material.stage[0].constant[2] = gx::native::P_Zero;
    material.stageCount = 7;
    CHECK(!gx::native::validLook(material));
    material.stageCount = 1;
    material.select[0] = 5;
    CHECK(!gx::native::validLook(material));
    return true;
}

bool materialStagesSelectTexturesAndFog() {
    using namespace citrogx::hand;
    constexpr auto alpha = keep(Raster);
    constexpr auto base =
        look({{times(Image1, Raster), alpha}, {keep(Before), alpha}, {add(Before, Kept), alpha}}, K0);
    constexpr auto material = fogged(keeping(base, 0));
    CHECK(material.stageCount == 4 && material.bufferUpdate == 0x11);
    CHECK(material.bufferColor[3] == K0[3]);
    CHECK(material.unit[1] == 1 && material.coordinate[1].generator == gx::native::Generator::Texture0);
    CHECK(material.unit[0] == gx::native::U_FogRamp && material.unit[2] == gx::native::U_None);
    CHECK(material.coordinate[0].generator == gx::native::Generator::Fog);
    CHECK(material.stage[0].source == 4 && material.stage[0].combiner == 1);
    CHECK(material.stage[3].source == 0x0fff03fe && material.stage[3].operand == 0x200);
    CHECK(material.stage[3].constant[0] == gx::native::P_Fog);
    CHECK(keeping(base, 1).bufferUpdate == 0);
    CHECK(parameters(gx::native::P_Count - 3) == Nothing && all(gx::native::P_Count) == Nothing);
    return true;
}

bool pixelStateSeparatesColorAlphaAndDepth() {
    using namespace citrogx::hand;
    constexpr auto opaque = pixels(Opaque, DepthWritten, gx::native::Cull::Back);
    constexpr auto over = pixels(Over, NoDepth);
    constexpr auto separate = pixels(Over, Added, DepthTested);
    CHECK(opaque.blend == 0x00010000 && opaque.depth == 0x1f71 && opaque.cull == 1);
    CHECK(over.blend == 0x76760000 && over.depth == 0x700);
    CHECK(separate.blend == 0x11760000 && separate.depth == 0xf71);
    CHECK(unseen(DepthWritten).depth == 0x1071);
    constexpr auto color = keep(Raster);
    static constexpr auto flat = look({{color, color}});
    constexpr auto draw = marked(surface(flat, opaque), gx::Marks::Set, 7);
    CHECK(draw.look == &flat && draw.pixel == opaque);
    CHECK(draw.channel[0] == gx::native::ChannelVertexMaterial && draw.channel[1] == draw.channel[0]);
    CHECK(draw.marks == gx::Marks::Set && draw.mark == 7);
    return true;
}
} // namespace

int main() {
#ifdef __3DS__
    gfxInitDefault();
    consoleInit(GFX_TOP, nullptr);
    std::printf("CitroGX contract checks\n");
#endif
    unsigned failures = 0;
#define RUN(test)                                                                                      \
    do {                                                                                               \
        const bool passed = test();                                                                    \
        std::printf("%s %s\n", passed ? "PASS" : "FAIL", #test);                                       \
        failures += !passed;                                                                           \
    } while (false)
    RUN(stepMemoryGrowsFromBothEnds);
    RUN(failedAllocationsLeaveSpaceAvailable);
    RUN(rewindPreservesStorageAndReplacesTail);
    RUN(fullRecordKeepsLastDrawUntilReset);
    RUN(affineProductAppliesRightTransformFirst);
    RUN(singularInverseLeavesOutputIntact);
    RUN(poseMidpointRestoresScaleAndPreservesShear);
    RUN(viewMidpointUsesWorldSpaceEye);
    RUN(movementTruncatesAndRejectsInvalidAxes);
    RUN(registerRunsPadToEvenWords);
    RUN(fixedPacketsKeepTheirHeaders);
    RUN(combinerPacketsPreserveAlpha);
    RUN(dsMaterialConstantsClampAndExpand);
    RUN(dsFogInterpolatesShiftedDepth);
    RUN(dsFogFitsClampedVisibility);
    RUN(maskedWritesCheckTheRegisterRange);
    RUN(repeatedWritesKeepTheRegister);
    RUN(packedRowsSplitAtSixtyFour);
    RUN(drawsRequireTheWholePacket);
    RUN(residentDrawIsAtomic);
    RUN(staticQuadsRespectIndexCapacity);
    RUN(citrogx::test::lua50NativeContract);
    RUN(citrogx::test::lua50FlowContract);
    RUN(citrogx::test::gxGeometryContract);
    RUN(citrogx::test::gxStateContract);
    RUN(citrogx::test::gxAlphaContract);
    RUN(citrogx::test::gxTransformContract);
    RUN(citrogx::test::gxTextureContract);
    RUN(citrogx::test::gxTilesContract);
    RUN(citrogx::test::gxContextContract);
    RUN(citrogx::test::lua50HostContract);
    RUN(borrowedTailFinishesTheWholeList);
    RUN(finalizeAlignsToSixteenBytes);
    RUN(uniformRowsUseWzyxOrder);
    RUN(fullPaletteMatchesContiguousUpload);
    RUN(picaFloatsEncodeSignFractionAndRange);
    RUN(textureFormatsAndRelativeOffsets);
    RUN(mortonTilesCoverEachTexelOnce);
    RUN(materialParametersClampWrapAndRejectForwardReads);
    RUN(materialRejectsIllegalStagesAtCompileTime);
    RUN(materialRejectsInvalidIndices);
    RUN(materialStagesSelectTexturesAndFog);
    RUN(pixelStateSeparatesColorAlphaAndDepth);
    RUN(checkDsArithmetic);
    RUN(checkDsGeometry);
    RUN(checkDsLayers);
    RUN(checkDsText);
    RUN(checkDsText8);
    RUN(checkDsLighting);
    RUN(checkDsMixer);
    RUN(checkDsRaster);
    RUN(checkDsVertex);
    RUN(checkDsEffects);
    RUN(checkDsUniforms);
#ifdef __3DS__
    RUN(checkDsVideo);
#endif
#ifdef __3DS__
    std::printf("%u failures. Press START to exit.\n", failures);
    while (aptMainLoop()) {
        hidScanInput();
        if (hidKeysDown() & KEY_START) {
            break;
        }
        gspWaitForVBlank();
    }
    gfxExit();
#endif
    return failures ? 1 : 0;
}

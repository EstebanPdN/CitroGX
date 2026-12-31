// A compact, trivially copyable source-state snapshot. Array and image
// identities are 32-bit application handles. Never truncate host pointers.
#pragma once
#include <citrogx/gx/material.hpp>
#include <citrogx/gx/transform.hpp>
#include <stdint.h>
#include <stddef.h>
#include <string.h>

namespace citrogx::gx::state {
using u8 = uint8_t;
using s8 = int8_t;
using s16 = int16_t;
using u16 = uint16_t;
using u32 = unsigned;
static_assert(sizeof(u32) == 4 && sizeof(float) == 4);
inline constexpr unsigned AttributeSlots = 26;

struct VtxAttr {
    u8 cnt, type, frac;
};

struct TexGen {
    u8 func, src, normalize;
    u32 mtx, post;
};

struct ChanCtrl {
    u8 enable, amb_src, mat_src, diff, attn;
    u8 mask;
};

struct LightObj {
    u32 pad[3];
    u8 color[4];
    float a0, a1, a2, k0, k1, k2, px, py, pz, nx, ny, nz;
};
static_assert(sizeof(LightObj) == 64);

struct TevStage {
    u8 ca, cb, cc, cd, cop, cbias, cscale, cclamp, cout;
    u8 aa, ab, ac, ad, aop, abias, ascale, aclamp, aout;
    u8 ksel_c, ksel_a, ras_swap, tex_swap;
    u8 coord, map, chan;
    u8 ind_stage, ind_fmt, ind_bias, ind_mtx, ind_wrap_s, ind_wrap_t;
    u8 material;
};

struct IndOrder {
    u8 coord, map, scale_s, scale_t;
};

struct GTexObj {
    u8 wrap_s, wrap_t, min_filter, mag_filter;
    u8 min_lod16, max_lod16, aniso, mip;
    u16 width, height;
    u32 image;
    u32 tlut;
    u32 format;
    s16 bias32;
    u16 pad1;
    u32 pad2;
};
static_assert(sizeof(GTexObj) == 32);

struct GTlutObj {
    u32 lut;
    u16 count;
    u8 format;
    u8 pad;
    u32 pad2;
};
static_assert(sizeof(GTlutObj) == 12);

struct State {

    u8 vcd[AttributeSlots];
    VtxAttr vat[8][AttributeSlots];
    u32 array_base[AttributeSlots];
    u8 array_stride[AttributeSlots];

    float xf[256], post[256], nrm[96];
    float proj[6];
    u32 proj_type;
    u32 cur_pos;
    TexGen texgen[8];
    u8 num_texgens;
    LightObj lights[8];
    u8 amb[2][4], mat[2][4];
    ChanCtrl chan[4];
    u8 num_chans;

    TevStage tev[16];
    u8 num_stages;
    s16 reg[4][4];
    u8 konst[4][4];
    u8 swap[4][4];
    u8 num_ind;
    IndOrder ind[4];
    float ind_mtx[3][6];
    s8 ind_exp[3];
    u8 cmp0, ref0, cmp_op, cmp1, ref1;

    GTexObj map[8];
    u8 map_valid[8];
    u32 tex_epoch;

    float vp[6];
    u32 scissor[4];
    u8 cull;
    u8 blend_type, blend_src, blend_dst, logic_op;
    u8 color_update, alpha_update;
    u8 z_enable, z_func, z_update, z_before_tex;
    u8 pixel_fmt, z_fmt;

    u16 copy_src[4];
    u16 copy_dst[2];
    u32 copy_y_scale;
    u16 xfb_height;
    u8 clear_color[4];
    u32 clear_z;
    u8 gamma;
    u8 vfilter[7];
    u16 draw_token;
};

static_assert(sizeof(TevStage) == 32);
static_assert(offsetof(GTexObj, format) == 20);

// Source attribute NBT shares the normal slot. A missing source uses 0xff.
constexpr unsigned attribute(unsigned slot) {
    return slot == 25 ? 10 : slot;
}
constexpr VtxAttr vertexFormat(unsigned count, unsigned type, unsigned fraction) {
    return {u8(count), u8(type), u8(fraction & 31)};
}
constexpr TexGen generator(unsigned function, unsigned source, unsigned matrix, bool normalize,
                           unsigned post) {
    return {u8(function), u8(source), u8(normalize), matrix, post};
}

constexpr ChanCtrl channel(bool enable, bool ambient, bool material, unsigned lights, unsigned diffuse,
                           unsigned attenuation) {
    return {u8(enable),      u8(ambient), u8(material), u8(attenuation ? diffuse : 0),
            u8(attenuation), u8(lights)};
}
constexpr bool setChannel(ChanCtrl (&dest)[4], unsigned slot, ChanCtrl value) {
    if (slot >= 6) {
        return false;
    }
    if (slot < 4) {
        dest[slot] = value;
    } else {
        dest[slot - 4] = dest[slot - 2] = value;
    }
    return true;
}

constexpr u8 preset(const TevStage& t) {
    return materialId(color(tuple(t.ca, t.cb, t.cc, t.cd)), alpha(tuple(t.aa, t.ab, t.ac, t.ad)));
}
constexpr void direct(TevStage& t) {
    t.ind_stage = 255;
    t.ind_fmt = t.ind_bias = t.ind_mtx = t.ind_wrap_s = t.ind_wrap_t = 0;
}
constexpr void warp(TevStage& t, u8 index, bool signedOffset, bool replace, u8 matrix) {
    t.ind_stage = index;
    t.ind_fmt = 0;
    t.ind_bias = signedOffset ? 7 : 0;
    t.ind_mtx = matrix;
    t.ind_wrap_s = t.ind_wrap_t = replace ? 6 : 0;
}
constexpr void order(TevStage& t, unsigned coord, unsigned map, unsigned chan) {
    t.coord = u8(coord);
    t.map = (map & 256) ? 255 : u8(map);
    t.chan = u8(chan);
}

// Caller supplies already resolved host-side matrices. Reject out-of-range
// rows before changing any part of the destination, including the final row.
template <size_t N>
inline bool loadRows(float (&dst)[N], unsigned row, const float* source, unsigned rows,
                     unsigned columns = 4) {
    if (!source || !rows || (columns != 3 && columns != 4) || row >= N / columns ||
        rows > N / columns - row) {
        return false;
    }
    memmove(dst + row * columns, source, rows * columns * sizeof(float));
    return true;
}

constexpr u8 defaultFilter[7]{0, 0, 21, 22, 21, 0, 0};
constexpr void clear(State& s, const u8 (&color)[4], unsigned depth) {
    for (unsigned i = 0; i < 4; ++i) {
        s.clear_color[i] = color[i];
    }
    s.clear_z = depth & 0xffffff;
}
constexpr void filter(State& s, const u8* weights) {
    for (unsigned i = 0; i < 7; ++i) {
        s.vfilter[i] = weights ? weights[i] : defaultFilter[i];
    }
}
constexpr void copySource(State& s, unsigned x, unsigned y, unsigned width, unsigned height) {
    s.copy_src[0] = u16(x);
    s.copy_src[1] = u16(y);
    s.copy_src[2] = u16(width);
    s.copy_src[3] = u16(height);
}
constexpr void copyDestination(State& s, unsigned width, unsigned height) {
    s.copy_dst[0] = u16(width);
    s.copy_dst[1] = u16(height);
}
constexpr void viewport(State& s, float x, float y, float w, float h, float nearZ, float farZ) {
    s.vp[0] = x;
    s.vp[1] = y;
    s.vp[2] = w;
    s.vp[3] = h;
    s.vp[4] = nearZ;
    s.vp[5] = farZ;
}
constexpr void scissor(State& s, unsigned x, unsigned y, unsigned w, unsigned h) {
    s.scissor[0] = x;
    s.scissor[1] = y;
    s.scissor[2] = w;
    s.scissor[3] = h;
}
constexpr void token(State& s, unsigned id) {
    s.draw_token = u16(id);
}
constexpr u16 token(const State& s) {
    return s.draw_token;
}
} // namespace citrogx::gx::state

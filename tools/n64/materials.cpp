// Reduce color equations, resolve render modes and intern PICA200 materials.
#include "detail.hpp"
#include "citrogx/n64_combiner.hpp"
#include <algorithm>
#include <cstring>

namespace fast3d {
using detail::bits;
using detail::keyOf;
namespace {
// One input of a combiner: (a - b) * c + d.
enum class Term : u8 {
    Zero,
    One,
    Combined,
    Texel0,
    Texel1,
    Primitive,
    Shade,
    Environment,
    CombinedAlpha,
    Texel0Alpha,
    Texel1Alpha,
    PrimitiveAlpha,
    ShadeAlpha,
    EnvironmentAlpha,
    Unknown
};
constexpr Term kCommon[6]{Term::Combined,  Term::Texel0, Term::Texel1,
                          Term::Primitive, Term::Shade,  Term::Environment};

Term colorA(u32 n) {
    return n < 6 ? kCommon[n] : n == 6 ? Term::One : n == 7 ? Term::Unknown : Term::Zero;
}
Term colorB(u32 n) {
    return n < 6 ? kCommon[n] : n < 8 ? Term::Unknown : Term::Zero;
}
Term colorC(u32 n) {
    // The fraction between two levels of detail is zero. A primitive fraction has no equivalent.
    constexpr Term more[]{Term::Unknown,          Term::CombinedAlpha,  Term::Texel0Alpha,
                          Term::Texel1Alpha,      Term::PrimitiveAlpha, Term::ShadeAlpha,
                          Term::EnvironmentAlpha, Term::Zero,           Term::Unknown,
                          Term::Unknown};
    return n < 6 ? kCommon[n] : n < 16 ? more[n - 6] : Term::Zero;
}
Term colorD(u32 n) {
    return n < 6 ? kCommon[n] : n == 6 ? Term::One : Term::Zero;
}
Term alphaTerm(u32 n) {
    return n < 6 ? kCommon[n] : n == 6 ? Term::One : Term::Zero;
}
Term alphaC(u32 n) {
    return n && n < 6 ? kCommon[n] : n == 6 ? Term::Unknown : Term::Zero;
}

enum Function : u8 { Replace = 0, Multiply = 1, Add = 2, Mix = 4, Subtract = 5, MultiplyAdd = 8 };
struct Operation {
    Function function;
    Term a, b, c; // Mix gives a * c + b * (1 - c).
};
struct Equation {
    Term a, b, c, d;
};

std::vector<Operation> operations(Equation e) {
    using enum Term;
    if (e.a == e.b || e.c == Zero) {
        return {{Replace, e.d, e.d, e.d}};
    }
    if (e.b == Zero) {
        if (e.c == One) {
            return {e.d == Zero ? Operation{Replace, e.a, e.a, e.a} : Operation{Add, e.a, e.d, e.d}};
        }
        if (e.a == One) {
            return {e.d == Zero ? Operation{Replace, e.c, e.c, e.c} : Operation{Add, e.c, e.d, e.d}};
        }
        return {e.d == Zero ? Operation{Multiply, e.a, e.c, e.c}
                            : Operation{MultiplyAdd, e.a, e.c, e.d}};
    }
    if (e.b == e.d) {
        return {{Mix, e.a, e.b, e.c}};
    }
    std::vector<Operation> out{{Subtract, e.a, e.b, e.b}};
    if (e.d != Zero) {
        out.push_back({MultiplyAdd, Combined, e.c, e.d});
    } else if (e.c != One) {
        out.push_back({Multiply, Combined, e.c, e.c});
    }
    return out;
}

struct Operand {
    u32 source, operand;
    u8 constant;
};
constexpr u32 kPrimary = 0, kUnit0 = 3, kUnit1 = 4, kConstant = 14, kPrevious = 15;

// Luminance images have no alpha for the GPU. The N64 uses their value as alpha.
Operand operandOf(Term t, bool alpha, bool grey) {
    const u32 whole = 0, single = alpha ? 0 : 2, red = alpha ? 2 : 4;
    switch (t) {
    case Term::One:
        return {kConstant, whole, N64_ONE};
    case Term::Combined:
        return {kPrevious, whole, N64_ZERO};
    case Term::CombinedAlpha:
        return {kPrevious, single, N64_ZERO};
    case Term::Texel0:
        return {kUnit0, alpha && grey ? red : whole, N64_ZERO};
    case Term::Texel1:
        return {kUnit1, alpha && grey ? red : whole, N64_ZERO};
    case Term::Texel0Alpha:
        return {kUnit0, grey ? red : single, N64_ZERO};
    case Term::Texel1Alpha:
        return {kUnit1, grey ? red : single, N64_ZERO};
    case Term::Primitive:
        return {kConstant, whole, N64_PRIMITIVE};
    case Term::PrimitiveAlpha:
        return {kConstant, whole, u8(alpha ? N64_PRIMITIVE : N64_PRIMITIVE_ALPHA)};
    case Term::Environment:
        return {kConstant, whole, N64_ENVIRONMENT};
    case Term::EnvironmentAlpha:
        return {kConstant, whole, u8(alpha ? N64_ENVIRONMENT : N64_ENVIRONMENT_ALPHA)};
    case Term::Shade:
        return {kPrimary, whole, N64_ZERO};
    case Term::ShadeAlpha:
        return {kPrimary, single, N64_ZERO};
    default:
        return {kConstant, whole, N64_ZERO};
    }
}
bool usesConstant(Term t) {
    return operandOf(t, false, false).source == kConstant;
}

struct Stage {
    u32 source{}, operand{}, function{};
    u8 color{}, alpha{};
};

struct Cycle {
    Equation color, alpha;
};
// One-cycle mode uses the second half of the mux.
std::vector<Cycle> cyclesOf(u32 h, u32 l, bool two) {
    const auto simple = [](Equation e) { // Without a product, only D counts.
        return e.a == e.b || e.c == Term::Zero ? Equation{Term::Zero, Term::Zero, Term::Zero, e.d} : e;
    };
    std::vector<Cycle> out;
    if (two) {
        out.push_back({simple({colorA(bits(h, 20, 4)), colorB(bits(l, 28, 4)), colorC(bits(h, 15, 5)),
                               colorD(bits(l, 15, 3))}),
                       simple({alphaTerm(bits(h, 12, 3)), alphaTerm(bits(l, 12, 3)),
                               alphaC(bits(h, 9, 3)), alphaTerm(bits(l, 9, 3))})});
    }
    out.push_back({simple({colorA(bits(h, 5, 4)), colorB(bits(l, 24, 4)), colorC(bits(h, 0, 5)),
                           colorD(bits(l, 6, 3))}),
                   simple({alphaTerm(bits(l, 21, 3)), alphaTerm(bits(l, 3, 3)), alphaC(bits(l, 18, 3)),
                           alphaTerm(bits(l, 0, 3))})});
    return out;
}
bool readsTexel(const std::vector<Cycle>& cycles) {
    for (const Cycle& c : cycles) {
        for (const Equation& e : {c.color, c.alpha}) {
            for (Term t : {e.a, e.b, e.c, e.d}) {
                if (t == Term::Texel0 || t == Term::Texel1 || t == Term::Texel0Alpha ||
                    t == Term::Texel1Alpha) {
                    return true;
                }
            }
        }
    }
    return false;
}

} // namespace

unsigned Converter::combinerOf(const State& s, bool grey, bool fogged, const List& out) {
    auto cycles = cyclesOf(s.combineHigh, s.combineLow, bits(s.modeHigh, 20, 2) == 1);
    // With fog, the alpha of the shade is the fog. The combiner must not use it.
    unsigned cycle = 0;
    const auto clean = [&](Term t, bool alpha) {
        if (!cycle && (t == Term::Combined || t == Term::CombinedAlpha)) {
            if (cycles.size() == 1) {
                warn(out, "one-cycle mode reads the cycle before it");
            }
            return Term::Zero;
        }
        // One-cycle muxes alias both texture selectors. The second cycle
        // exchanges their roles before the PICA stages are allocated.
        if (cycles.size() == 1 || cycle) {
            if (t == Term::Texel1) {
                return Term::Texel0;
            }
            if (t == Term::Texel1Alpha) {
                return Term::Texel0Alpha;
            }
            if (cycle && t == Term::Texel0) {
                return Term::Texel1;
            }
            if (cycle && t == Term::Texel0Alpha) {
                return Term::Texel1Alpha;
            }
        }
        if (t == Term::Unknown) {
            warn(out, "the combiner uses an input without an equivalent");
            return Term::Zero;
        }
        if (fogged && ((alpha && t == Term::Shade) || t == Term::ShadeAlpha)) {
            return Term::One;
        }
        return t;
    };
    std::vector<Stage> stages;
    for (Cycle& c : cycles) {
        std::vector<Operation> half[2];
        for (unsigned a = 0; a < 2; ++a) {
            Equation& e = a ? c.alpha : c.color;
            e = {clean(e.a, a), clean(e.b, a), clean(e.c, a), clean(e.d, a)};
            if (e.a != e.b && e.b != Term::Zero && e.c != Term::Zero && e.d != e.b) {
                if (e.d != Term::Zero) {
                    warn(out, "signed intermediate would be clamped before the final addition");
                } else if (e.c == Term::Combined || e.c == Term::CombinedAlpha) {
                    // The difference takes the place of the first cycle before the product reads it.
                    warn(out, "the second cycle multiplies a difference by the first cycle");
                }
            }
            half[a] = operations(e);
        }
        ++cycle;
        const std::size_t count = std::max(half[0].size(), half[1].size());
        const bool passes = !stages.empty() && count == 1 && half[0][0].function == Replace &&
                            half[0][0].a == Term::Combined && half[1][0].function == Replace &&
                            half[1][0].a == Term::Combined;
        if (passes) {
            continue;
        }
        for (std::size_t i = 0; i < count; ++i) {
            Stage stage;
            for (unsigned a = 0; a < 2; ++a) {
                const Operation o = i < half[a].size() ? half[a][i]
                                                       : Operation{Replace, Term::Combined,
                                                                   Term::Combined, Term::Combined};
                const Term terms[3]{o.a, o.b, o.c};
                const unsigned read = o.function == Replace                            ? 1
                                      : o.function == Mix || o.function == MultiplyAdd ? 3
                                                                                       : 2;
                u8 constant = N64_ZERO;
                bool taken = false;
                for (unsigned k = 0; k < 3; ++k) {
                    const Operand q = operandOf(terms[k < read ? k : read - 1], a, grey);
                    if (k < read && q.source == kUnit1) {
                        warn(out, "a combiner needs a second sampled texture");
                    }
                    stage.source |= q.source << (16 * a + 4 * k);
                    stage.operand |= q.operand << (12 * a + 4 * k);
                    if (usesConstant(terms[k < read ? k : read - 1])) {
                        if (taken && constant != q.constant) {
                            warn(out, "one combiner stage needs two constants");
                        }
                        constant = q.constant, taken = true;
                    }
                }
                stage.function |= u32(o.function) << 16 * a;
                (a ? stage.alpha : stage.color) = constant;
            }
            stages.push_back(stage);
        }
    }
    if (fogged) { // Mix the result with the fog color. The factor is the primary alpha.
        Stage stage;
        stage.source = kConstant | kPrevious << 4 | kPrimary << 8 |
                       (kPrevious | kPrevious << 4 | kPrevious << 8) << 16;
        stage.operand = 2u << 8;
        stage.function = Mix;
        stage.color = N64_FOG;
        stages.push_back(stage);
    }
    if (stages.size() > 6) {
        warn(out, "the combiner needs more than six stages");
        stages.resize(6);
    }
    std::vector<citrogx::n64::CombinerStage> words;
    for (const Stage& stage : stages) {
        words.push_back(
            {stage.source, stage.operand, stage.function, 0, 0, u8(stage.color), u8(stage.alpha)});
    }
    const N64Combiner c = citrogx::n64::combiner(words.data(), unsigned(words.size()));
    const auto [at, fresh] = combinerNumbers_.try_emplace(keyOf(c), unsigned(combiners_.size()));
    if (fresh) {
        combiners_.push_back(c);
    }
    return at->second;
}

// ---- Render modes ----

u8 Converter::modeOf(const State& s) const {
    if (!s.ownMode) {
        return N64_BY_LAYER;
    }
    const u32 m = s.modeLow;
    const bool two = bits(s.modeHigh, 20, 2) == 1;
    const bool blends = m & 0x4000 && bits(m, two ? 16 : 18, 2) == 0 && bits(m, two ? 20 : 22, 2) == 1;
    const bool edge = m & 0x1000 || (m & 3) == 1;
    const bool depth = m & 0x10, writes = m & 0x20, decal = (m & 0xC00) == 0xC00;
    if (!depth && !writes) {
        return blends ? N64_CLEAR : edge ? N64_EDGE : N64_OPAQUE;
    }
    if (blends) {
        return decal ? N64_CLEAR_DECAL_Z : writes ? N64_CLEAR_WRITE_Z : N64_CLEAR_Z;
    }
    return decal ? N64_OPAQUE_DECAL_Z : edge ? N64_EDGE_Z : N64_OPAQUE_Z;
}

// ---- Materials ----

unsigned Converter::materialOf(const State& s, const Corner& corner, const List& out) {
    N64Material m{};
    m.image = 0xFFFF;
    m.mode = modeOf(s);
    m.cull = u8((s.geometry & CullBack ? 1 : 0) | (s.geometry & CullFront ? 2 : 0));
    const bool lit = corner.geometry & Lighting;
    bool fogged = s.geometry & Fog;
    if (policy_ == RasterPolicy::Explicit && s.ownMode) {
        const unsigned cycle = bits(s.modeHigh, 20, 2);
        const auto resolved = raster(s.modeLow, cycle == 1, s.geometry & DepthBuffer, s.blendAlpha);
        if (!resolved.valid || cycle > 1 || (s.modeLow & 4)) {
            warn(out,
                 "unsupported mesh raster state (use a screen producer for primitive depth or fill)");
        } else {
            const auto same = [&](const N64Pixel& p) {
                return !std::memcmp(&p, &resolved.pixel, sizeof p);
            };
            const auto slot = std::find_if(pixels_.begin(), pixels_.end(), same) - pixels_.begin();
            if (slot >= N64_BY_LAYER - N64_MODES - 1) {
                warn(out, "too many pixel states");
            } else {
                if (std::size_t(slot) == pixels_.size()) {
                    pixels_.push_back(resolved.pixel);
                }
                m.mode = u8(N64_MODES + slot);
            }
            fogged = resolved.fog;
        }
    }
    bool grey = false;
    if (s.textured && readsTexel(cyclesOf(s.combineHigh, s.combineLow, bits(s.modeHigh, 20, 2) == 1))) {
        Sampler sampler{};
        // Extra levels count only while texture LOD is on.
        if (s.levels && bits(s.modeHigh, 16, 1) ? pairedSampler(s, corner, out, sampler)
                     : samplerOf(s, s.tile, corner, out, sampler)) {
            m.image = u16(sampler.image);
            m.wrapS = sampler.wrapS, m.wrapT = sampler.wrapT;
            for (unsigned k = 0; k < 2; ++k) {
                m.uv[k] = sampler.scale[k], m.uv[2 + k] = sampler.offset[k];
            }
            grey = sampler.grey;
            m.flags |= sampler.points ? N64_POINTS : 0;
            m.flags |= corner.geometry & TextureGen ? N64_REFLECT : 0;
        }
    }
    const unsigned combiner = combinerOf(s, grey, fogged, out);
    if (combiner > 255) {
        warn(out, "more than 256 combiners");
    }
    m.combiner = u8(combiner);
    const N64Combiner& c = combiners_[combiner];
    bool primitive = false, environment = false;
    for (unsigned i = 0; i < 6; ++i) {
        for (u8 k : {c.color[i], c.alpha[i]}) {
            primitive |= k == N64_PRIMITIVE || k == N64_PRIMITIVE_ALPHA;
            environment |= k == N64_ENVIRONMENT || k == N64_ENVIRONMENT_ALPHA;
        }
    }
    if (primitive && s.ownPrimitive) {
        m.flags |= N64_OWN_PRIMITIVE;
        std::copy(s.primitive, s.primitive + 4, m.primitive);
    }
    if (environment && s.ownEnvironment) {
        m.flags |= N64_OWN_ENVIRONMENT;
        std::copy(s.environment, s.environment + 4, m.environment);
    }
    if (lit) {
        m.flags |= N64_LIT;
        const unsigned n = corner.lightCount;
        if (corner.hasDiffuse && corner.hasAmbient) {
            m.flags |= N64_OWN_LIGHT;
            for (unsigned k = 0; k < 3; ++k) {
                m.light[k] = corner.diffuse.color[k], m.ambient[k] = corner.ambient.color[k];
                m.direction[k] = corner.diffuse.direction[k];
            }
        } else if (corner.hasDiffuse != corner.hasAmbient) {
            warn(out, "a list sets a part of the lights");
        }
        if (n > 1) {
            warn(out, "more than one light");
        }
    }
    if (fogged) {
        m.flags |= N64_FOGGED;
        if (s.ownFog && s.ownFogRange) {
            m.flags |= N64_OWN_FOG;
            std::copy(s.fog, s.fog + 4, m.fog);
            // The GPU has z / w from -1 to 0. The N64 has it from -1 to 1.
            m.fogScale = 2.f * float(s.fogScale) / 255.f;
            m.fogStart = float(s.fogScale + s.fogStart) / 255.f;
        }
    }
    const auto [at, fresh] = materialNumbers_.try_emplace(keyOf(m), unsigned(materials_.size()));
    if (fresh) {
        materials_.push_back(m);
    }
    return at->second;
}

} // namespace fast3d

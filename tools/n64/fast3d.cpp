// Host-only list traversal, caller state and indexed geometry.
#include "detail.hpp"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <sstream>
#include <stdexcept>

namespace fast3d {
using detail::bits;

void Converter::warn(const List& at, const std::string& text) {
    ++warnings_[source_.name(at.from) + ": " + text];
}

void Converter::triangle(State& s, List& out, std::map<std::array<u8, 16>, u16>& known,
                         const ListOptions& o, unsigned a, unsigned b, unsigned c) {
    const auto slots = s.corners.size();
    if (out.rectangles) {
        warn(out, "split screen commands and mesh draws into separate roots");
        return;
    }
    if (!out.sink && a < slots && b < slots && c < slots && !s.corners[a].set && !s.corners[b].set &&
        !s.corners[c].set) {
        for (unsigned i : {a, b, c}) { // The program loads the vertices before it calls the list.
            out.loose.push_back(u16(i));
        }
        return;
    }
    if (a >= slots || b >= slots || c >= slots || !s.corners[a].set || !s.corners[b].set ||
        !s.corners[c].set) {
        warn(out, "a triangle uses a vertex that the list did not load");
        return;
    }
    if (out.sink) {
        (*out.sink)(s.corners[a].source, s.corners[b].source, s.corners[c].source);
        return;
    }
    const Corner& first = s.corners[a];
    const auto lights = [](const Corner& v) { return v.geometry & (Lighting | TextureGen); };
    const auto different = [&](const Corner& v) {
        return lights(first) != lights(v) ||
               (lights(v) && (first.lightCount != v.lightCount || first.hasDiffuse != v.hasDiffuse ||
                              first.hasAmbient != v.hasAmbient ||
                              std::memcmp(&first.diffuse, &v.diffuse, sizeof(SourceLight)) ||
                              std::memcmp(&first.ambient, &v.ambient, sizeof(SourceLight))));
    };
    if (different(s.corners[b]) || different(s.corners[c])) {
        warn(out, "a triangle has vertices with different light");
    }
    const unsigned material = materialOf(s, first, out);
    // Start a new part if the state changes. Find an older part if the order is free.
    const auto free = [&](unsigned number) {
        const u8 mode = materials_[number].mode;
        return o.anyOrder && (mode == N64_OPAQUE_Z || mode == N64_EDGE_Z || mode == N64_BY_LAYER);
    };
    std::size_t n = out.parts.size();
    for (std::size_t i = n; i--;) {
        if (out.parts[i].material == material) {
            n = i;
            break;
        }
        if (!free(material) || !free(out.parts[i].material)) {
            break;
        }
    }
    if (n == out.parts.size()) {
        out.parts.push_back({material, {}});
    }
    const bool lit = lights(first);
    const u8* flat = s.geometry & Smooth ? nullptr : first.source.color; // A color, or the normal of the light.
    if (flat && lit &&
        (std::memcmp(&first.transform, &s.corners[b].transform, sizeof first.transform) ||
         std::memcmp(&first.transform, &s.corners[c].transform, sizeof first.transform))) {
        warn(out, "a flat triangle with light needs one matrix");
    }
    for (unsigned i : {a, b, c}) {
        const SourceVertex& v = s.corners[i].source;
        const u8* color = flat ? flat : v.color;
        const auto& transform = s.corners[i].transform;
        auto& palette = out.matrices;
        const auto slot =
            std::find_if(palette.begin(), palette.end(),
                         [&](const auto& row) { return !std::memcmp(&row, &transform, sizeof row); }) -
            palette.begin();
        if (std::size_t(slot) >= citrogx::native::kGroupMatrices) {
            warn(out, "split the mesh at the 20-matrix palette limit");
            return;
        }
        if (std::size_t(slot) == palette.size()) {
            palette.push_back(transform);
        }
        N64Vertex to{v.place[0],
                     v.place[1],
                     v.place[2],
                     s16(slot * 3),
                     v.coordinate[0],
                     v.coordinate[1],
                     {color[0], color[1], color[2], u8(lit ? v.color[3] >> 1 : v.color[3])}};
        std::array<u8, 16> key;
        std::memcpy(key.data(), &to, 16);
        const auto [at, fresh] = known.try_emplace(key, u16(out.vertices.size()));
        if (fresh) {
            if (out.vertices.size() == 65535) {
                warn(out, "more than 65,535 vertices");
                return;
            }
            out.vertices.push_back(to);
        }
        out.parts[n].indices.push_back(at->second);
    }
}

Converter::Corner Converter::latch(const State& s) {
    Corner v{};
    v.set = true;
    v.transform = s.model.top();
    v.geometry = s.geometry;
    v.scaleS = s.scaleS;
    v.scaleT = s.scaleT;
    v.lightCount = s.lightCount;
    v.diffuse = s.lights[0];
    v.ambient = s.lights[s.lightCount];
    v.hasDiffuse = s.ownLight[0];
    v.hasAmbient = s.ownLight[s.lightCount];
    return v;
}

void Converter::matrix(State& s, List& out, const Command& command, unsigned flags) {
    const bool ex2 = code_ == Microcode::F3DEX2;
    if (flags & (ex2 ? 4 : 1)) {
        warn(out, "supply the projection with camera() before drawing this model");
        return;
    }
    const auto* at = source_.bytes(source_.resolve(command.low), 64);
    const auto half = [&](unsigned i) { return u16(at[i * 2] << 8 | at[i * 2 + 1]); };
    citrogx::Matrix m{};
    for (unsigned c = 0; c < 4; ++c) {
        for (unsigned r = 0; r < 4; ++r) {
            const unsigned i = 4 * c + r;
            const float value = s16(half(i)) + half(i + 16) / 65536.f;
            if (r < 3) {
                m.m[r][c] = value;
            } else if (value != float(c == 3)) {
                warn(out, "model matrix is not affine");
                return;
            }
        }
    }
    if ((flags & (ex2 ? 1 : 4)) && !s.model.push()) {
        warn(out, "matrix stack overflow");
        return;
    }
    if (flags & 2) {
        s.model.load(m);
    } else {
        s.model.multiply(m);
    }
}

void Converter::modify(State& s, List& out, unsigned index, unsigned field, u32 value) {
    if (index >= s.corners.size() || !s.corners[index].set) {
        warn(out, "modify vertex needs a loaded vertex");
        return;
    }
    auto& v = s.corners[index].source;
    if (field == 0x14) {
        // These are after the texture scale. The material applies that scale to all vertices.
        const u16 scale[2]{s.corners[index].scaleS, s.corners[index].scaleT};
        const s16 after[2]{s16(value >> 16), s16(value)};
        for (unsigned k = 0; k < 2; ++k) {
            const double before = !after[k] || scale[k] == 0xFFFF ? after[k]
                                  : scale[k] ? std::round(after[k] * 65536. / scale[k]) : 1e9;
            if (std::abs(before) > 32767) {
                warn(out, "modified texture coordinates do not fit before their scale");
                return;
            }
            v.coordinate[k] = s16(before);
        }
    } else if (field == 0x10 && !(s.corners[index].geometry & Lighting)) {
        for (unsigned i = 0; i < 4; ++i) {
            v.color[i] = u8(value >> (24 - 8 * i));
        }
    } else {
        warn(out, "vertex change needs a dynamic producer");
    }
}

std::vector<Rectangle> Converter::rectangles(Address from, const ListOptions& options) {
    std::vector<Rectangle> result;
    State state = start(options);
    List out{};
    out.from = from;
    out.rectangles = &result;
    std::map<std::array<u8, 16>, u16> known;
    run(from, state, out, known, options, 0);
    return result;
}

void Converter::run(Address list, State& s, List& out, std::map<std::array<u8, 16>, u16>& known,
                    const ListOptions& o, unsigned depth) {
    if (!depth) {
        remaining_ = kCommandLimit;
    }
    if (depth >= 64) {
        warn(out, "lists call each other too deeply");
        return;
    }
    const bool ex2 = code_ == Microcode::F3DEX2, ex = code_ != Microcode::Fast3D;
    for (unsigned i = 0;; ++i) {
        if (!remaining_) {
            warn(out, "display list did not terminate within the command limit");
            return;
        }
        --remaining_;
        const Command c = source_.command(list, i);
        const u32 h = c.high, l = u32(c.low);
        const u8 op = u8(h >> 24);
        if (out.sink) {
            // Only vertex loads, faces and list control affect a static mesh.
            const bool shape =
                ex2 ? (op == 1 || op == 5 || op == 6 || op == 7 || op == 0xde || op == 0xdf)
                    : (op == 4 || op == 6 || op == 0xb1 || op == 0xb5 || op == 0xbf || op == 0xb8);
            if (!shape) {
                if (ex2 ? (op == 2 || op == 0xda || op == 0xd8)
                        : (op == 1 || op == 0xb2 || op == 0xbd)) {
                    warn(out, "collision vertices must be in model space");
                }
                continue;
            }
        }
        const auto set = [&](u64& word, unsigned shift, unsigned count, u64 value) {
            const u64 mask = ((u64(1) << count) - 1) << shift;
            word = (word & ~mask) | (value & mask);
        };
        const auto otherMode = [&](unsigned shift, unsigned count, bool high) {
            if (shift >= 32 || !count || count > 32 - shift) {
                warn(out, "invalid other mode field");
                return;
            }
            u64 word = high ? s.modeHigh : s.modeLow;
            set(word, shift, count, l);
            (high ? s.modeHigh : s.modeLow) = u32(word);
            if (!high && shift + count > 3) {
                s.ownMode = true;
            }
        };
        const auto geometry = [&](u32 cleared, u32 sets) {
            // The original microcode has other places for the culling bits.
            const auto common = [&](u32 v) {
                if (!ex2) {
                    const u32 smooth = v & 0x200 ? u32(Smooth) : 0u;
                    v = (v & ~0x3202u & ~u32(Smooth)) | (v & 0x1000 ? u32(CullFront) : 0u) |
                        (v & 0x2000 ? u32(CullBack) : 0u) | smooth;
                }
                return v;
            };
            s.geometry = (s.geometry & ~common(cleared)) | common(sets);
        };
        const auto vertices = [&](unsigned first, unsigned count) {
            if (!count || first >= s.corners.size() || count > s.corners.size() - first ||
                c.byteOffset % 16) {
                warn(out, "invalid vertex range or alignment");
                return;
            }
            const Address from = source_.resolve(c.low);
            for (unsigned k = 0; k < count; ++k) {
                Corner& v = s.corners[first + k];
                v = latch(s);
                v.source = source_.vertex(from, c.byteOffset / 16 + k);
            }
        };
        const auto light = [&](unsigned number) {
            if (number < 8) {
                s.lights[number] = source_.light(source_.resolve(c.low) + c.byteOffset);
                s.ownLight[number] = true;
            }
        };

        // Commands of the vertex processor.
        if (ex2) {
            switch (op) {
            case 0x01:
                vertices(bits(h, 1, 7) - bits(h, 12, 8), bits(h, 12, 8));
                continue;
            case 0x05:
                triangle(s, out, known, o, bits(h, 16, 8) / 2, bits(h, 8, 8) / 2, bits(h, 0, 8) / 2);
                continue;
            case 0x06:
            case 0x07:
                triangle(s, out, known, o, bits(h, 16, 8) / 2, bits(h, 8, 8) / 2, bits(h, 0, 8) / 2);
                triangle(s, out, known, o, bits(l, 16, 8) / 2, bits(l, 8, 8) / 2, bits(l, 0, 8) / 2);
                continue;
            case 0xD7:
                s.scaleS = u16(l >> 16), s.scaleT = u16(l);
                s.tile = u8(bits(h, 8, 3));
                s.textured = bits(h, 1, 7);
                // The texture loads can come after this command. Resolve them at draw time.
                s.levels = u8(bits(h, 11, 3));
                continue;
            case 0xD9:
                geometry(~h & 0xFFFFFF, l);
                continue;
            case 0xDC:
                if (bits(h, 0, 8) == 10) {
                    const int n = int(bits(h, 8, 8) * 8 / 24) - 2;
                    if (n >= 0 && n < 8) {
                        light(unsigned(n));
                    } else {
                        warn(out, "unsupported light slot");
                    }
                } else {
                    warn(out, "supply non-light move-memory state to the native producer");
                }
                continue;
            case 0xDB:
                if (bits(h, 16, 8) == 2) {
                    s.lightCount = std::clamp(l / 24, 1u, 7u);
                } else if (bits(h, 16, 8) == 8) {
                    s.fogScale = s16(l >> 16), s.fogStart = s16(l), s.ownFogRange = true;
                } else if (bits(h, 16, 8) != 0x0e) {
                    warn(out, "unhandled move-word field");
                }
                continue;
            case 0xE2:
            case 0xE3: {
                const unsigned count = bits(h, 0, 8) + 1;
                otherMode(32 - bits(h, 8, 8) - count, count, op == 0xE3);
                continue;
            }
            case 0xDE:
                if (bits(h, 16, 8)) {
                    list = source_.resolve(c.low);
                    i = ~0u;
                } else {
                    run(source_.resolve(c.low), s, out, known, o, depth + 1);
                }
                continue;
            case 0xDF:
                return;
            case 0x02:
                modify(s, out, bits(h, 1, 15), bits(h, 16, 8), l);
                continue;
            case 0xDA:
                matrix(s, out, c, (h & 255) ^ 1);
                continue;
            case 0xD8:
                if (l % 64 || !s.model.pop(l / 64)) {
                    warn(out, "invalid matrix pop");
                }
                continue;
            default:
                break;
            }
        } else {
            switch (op) {
            case 0x04:
                if (ex) {
                    vertices(bits(h, 16, 8) / 2, bits(h, 10, 6));
                } else {
                    vertices(bits(h, 16, 4), bits(h, 20, 4) + 1);
                }
                continue;
            case 0xBF: {
                const unsigned by = ex ? 2 : 10;
                const unsigned v[3]{bits(l, 16, 8) / by, bits(l, 8, 8) / by, bits(l, 0, 8) / by};
                // The first microcode names the vertex whose color fills a flat triangle.
                const unsigned from = ex || s.geometry & Smooth ? 0 : bits(l, 24, 8) % 3;
                triangle(s, out, known, o, v[from], v[(from + 1) % 3], v[(from + 2) % 3]);
                continue;
            }
            case 0xB5:
                if (ex && !(h & 0xffffff)) {
                    // Packed four-corner form. The fourth corner is the high byte of the low word.
                    const auto a = bits(l, 16, 8) / 2, b = bits(l, 8, 8) / 2;
                    const auto p = bits(l, 0, 8) / 2, q = bits(l, 24, 8) / 2;
                    triangle(s, out, known, o, a, b, p);
                    triangle(s, out, known, o, a, p, q);
                    continue;
                }
                [[fallthrough]];
            case 0xB1:
                if (ex) {
                    triangle(s, out, known, o, bits(h, 16, 8) / 2, bits(h, 8, 8) / 2,
                             bits(h, 0, 8) / 2);
                    triangle(s, out, known, o, bits(l, 16, 8) / 2, bits(l, 8, 8) / 2,
                             bits(l, 0, 8) / 2);
                    continue;
                }
                break;
            case 0xBB:
                s.scaleS = u16(l >> 16), s.scaleT = u16(l);
                s.tile = u8(bits(h, 8, 3));
                s.textured = bits(h, 0, 8);
                // The texture loads can come after this command. Resolve them at draw time.
                s.levels = u8(bits(h, 11, 3));
                continue;
            case 0xB7:
                geometry(0, l);
                continue;
            case 0xB6:
                geometry(l, 0);
                continue;
            case 0x03:
                if (const unsigned n = bits(h, 16, 8); n >= 0x86 && n <= 0x94) {
                    light((n - 0x86) / 2);
                } else {
                    warn(out, "supply non-light move-memory state to the native producer");
                }
                continue;
            case 0xBC:
                if (bits(h, 0, 8) == 2) {
                    s.lightCount = std::clamp((l - 0x80000000u) / 32 - 1, 1u, 7u);
                } else if (bits(h, 0, 8) == 8) {
                    s.fogScale = s16(l >> 16), s.fogStart = s16(l), s.ownFogRange = true;
                } else if (bits(h, 0, 8) == 0x0c) {
                    const auto offset = bits(h, 8, 16);
                    modify(s, out, offset / 40, offset % 40, l);
                } else if (bits(h, 0, 8) != 0x0e) {
                    warn(out, "unhandled move-word field");
                }
                continue;
            case 0xB9:
            case 0xBA:
                otherMode(bits(h, 8, 8), bits(h, 0, 8), op == 0xBA);
                continue;
            case 0x06:
                if (bits(h, 16, 8)) {
                    list = source_.resolve(c.low);
                    i = ~0u;
                } else {
                    run(source_.resolve(c.low), s, out, known, o, depth + 1);
                }
                continue;
            case 0xB8:
                return;
            case 0xB2:
                if (!ex) {
                    break;
                }
                modify(s, out, bits(h, 1, 15), bits(h, 16, 8), l);
                continue;
            case 0x01:
                matrix(s, out, c, bits(h, 16, 8));
                continue;
            case 0xBD:
                if (l || !s.model.pop()) {
                    warn(out, "invalid model matrix pop");
                }
                continue;
            default:
                break;
            }
        }

        // Commands of the pixel processor. All microcodes have the same ones.
        switch (op) {
        case 0x00:
        case 0xC0:
        case 0xE0: // No operation
        case 0xE6: // Wait for the pipe, the tile, the load or the picture.
        case 0xE7:
        case 0xE8:
        case 0xE9:
            break;
        case 0xFE:
            s.depthTarget = c.low;
            break;
        case 0xFF:
            s.colorTarget = c.low;
            break;
        case 0xEF:
            s.modeHigh = h & 0xffffff;
            s.modeLow = l;
            s.ownMode = true;
            break;
        case 0xF9:
            s.blendAlpha = u8(l);
            break;
        case 0xEE:
            s.rect.depth = u16(l >> 16);
            break;
        case 0xED:
            s.rect.clip = {s16(bits(h, 12, 12)), s16(bits(h, 0, 12)), s16(bits(l, 12, 12)),
                           s16(bits(l, 0, 12))};
            s.rect.clipped = true;
            if (!out.rectangles) {
                warn(out, "apply scissor in a screen producer");
            }
            break;
        case 0xF7:
            s.rect.fill = l;
            break;
        case 0xE4:
        case 0xE5:
        case 0xF6: {
            Rectangle r = s.rect;
            r.box = {s16(bits(l, 12, 12)), s16(bits(l, 0, 12)), s16(bits(h, 12, 12)),
                     s16(bits(h, 0, 12))};
            r.cycle = u8(bits(s.modeHigh, 20, 2));
            r.textured = op != 0xf6;
            r.depthTarget = s.depthTarget && s.depthTarget == s.colorTarget;
            r.primitiveDepth = s.modeLow & 4;
            if (r.textured) {
                if (remaining_ < 2) {
                    warn(out, "missing texture rectangle parameters");
                    return;
                }
                const auto st = source_.command(list, ++i);
                const auto delta = source_.command(list, ++i);
                remaining_ -= 2;
                if (st.high >> 24 != (ex2 ? 0xe1u : 0xb4u) ||
                    delta.high >> 24 != (ex2 ? 0xf1u : 0xb3u)) {
                    warn(out, "invalid texture rectangle parameters");
                    return;
                }
                r.tileNumber = u8(bits(l, 24, 3));
                r.tile = {s16(st.low >> 16), s16(st.low), s16(delta.low >> 16),
                          s16(delta.low),    op == 0xe5,  r.cycle == 2};
            }
            if (out.rectangles) {
                out.rectangles->push_back(r);
            } else {
                warn(out, "use rectangles() for screen-space draws");
            }
            break;
        }
        case 0xFD:
            s.source = {};
            s.source.from = source_.resolve(c.low);
            s.source.size = u8(bits(h, 19, 2));
            s.source.width = u16(bits(h, 0, 12) + 1);
            break;
        case 0xF5: {
            Tile& t = s.tiles[bits(l, 24, 3)];
            t.format = u8(bits(h, 21, 3)), t.size = u8(bits(h, 19, 2));
            t.line = u16(bits(h, 9, 9)), t.memory = u16(bits(h, 0, 9));
            t.palette = u8(bits(l, 20, 4));
            t.modeT = u8(bits(l, 18, 2)), t.maskT = u8(bits(l, 14, 4)), t.shiftT = u8(bits(l, 10, 4));
            t.modeS = u8(bits(l, 8, 2)), t.maskS = u8(bits(l, 4, 4)), t.shiftS = u8(bits(l, 0, 4));
            break;
        }
        case 0xF2: {
            Tile& t = s.tiles[bits(l, 24, 3)];
            t.left = u16(bits(h, 12, 12)), t.top = u16(bits(h, 0, 12));
            t.right = u16(bits(l, 12, 12)), t.bottom = u16(bits(l, 0, 12));
            break;
        }
        case 0xF3: { // Load a block of texels.
            Load load = s.source;
            const unsigned texels = bits(l, 12, 12) + 1;
            load.bytes = load.size == Bits4 ? (texels + 1) / 2 : texels << (load.size - 1);
            const auto word = s.tiles[bits(l, 24, 3)].memory;
            const unsigned start = word * 8;
            if (!load.from || load.bytes > s.texels.size() - start || (h & 0xffffff)) {
                warn(out, "invalid block upload or nonzero load origin");
                break;
            }
            std::memcpy(s.texels.data() + start, source_.bytes(load.from, load.bytes), load.bytes);
            for (unsigned k = 0; k < load.bytes; ++k) {
                s.initialized.set(start + k);
                s.exchanged.set(start + k, !bits(l, 0, 12));
            }
            auto first = s.memory.lower_bound(word);
            s.memory.erase(first, s.memory.lower_bound(u16(word + (load.bytes + 7) / 8)));
            s.memory[word] = load;
            break;
        }
        case 0xF4: { // Load a rectangle of a larger image.
            Load load = s.source;
            load.tile = true;
            load.left = u16(bits(h, 12, 12)), load.top = u16(bits(h, 0, 12));
            load.right = u16(bits(l, 12, 12)), load.bottom = u16(bits(l, 0, 12));
            s.memory[s.tiles[bits(l, 24, 3)].memory] = load;
            break;
        }
        case 0xF0: {
            // Each palette color occupies one word in the high half of TMEM.
            const unsigned base = s.tiles[bits(l, 24, 3)].memory;
            const unsigned count = bits(l, 14, 10) + 1;
            if (base < 256 || base + count > 512 || !s.source.from) {
                warn(out, "palette upload exceeds the color table");
                break;
            }
            for (unsigned i = 0; i < count; ++i) {
                s.palette[base - 256 + i] = s.source.from + i * 2;
            }
            break;
        }
        case 0xFC:
            s.combineHigh = h & 0xFFFFFF, s.combineLow = l;
            break;
        case 0xFB:
        case 0xFA:
        case 0xF8: {
            if (op == 0xfa) {
                s.rect.primitive = l;
            }
            if (op == 0xfb) {
                s.rect.environment = l;
            }
            const u8 color[4]{u8(l >> 24), u8(l >> 16), u8(l >> 8), u8(l)};
            u8* to = op == 0xFB ? s.environment : op == 0xFA ? s.primitive : s.fog;
            std::copy(color, color + 4, to);
            (op == 0xFB ? s.ownEnvironment : op == 0xFA ? s.ownPrimitive : s.ownFog) = true;
            break;
        }
        default: {
            std::ostringstream text;
            text << "command 0x" << std::hex << unsigned(op) << " has no equivalent";
            warn(out, text.str());
            break;
        }
        }
    }
}

Converter::State Converter::start(const ListOptions& options) {
    State s;
    s.geometry = options.geometry;
    s.combineHigh = 0xFFFFFF, s.combineLow = 0xFFFE793C; // The shade.
    s.modeHigh = 2u << 12;                               // Linear filter, one cycle.
    if (options.before) {
        List other{};
        other.from = options.before;
        std::map<std::array<u8, 16>, u16> known;
        run(options.before, s, other, known, {.geometry = options.geometry}, 0);
        s.ownPrimitive = s.ownEnvironment = false; // The program keeps these colors in its state.
    }
    bind(s, options);
    return s;
}

void Converter::bind(State& s, const ListOptions& options) {
    if (!options.vertexCount) {
        return;
    }
    if (!options.vertices || options.firstSlot >= s.corners.size() ||
        options.vertexCount > s.corners.size() - options.firstSlot ||
        options.firstVertex > ~0u - (options.vertexCount - 1)) {
        throw std::invalid_argument("invalid caller vertex range");
    }
    for (unsigned i = 0; i < options.vertexCount; ++i) {
        auto& v = s.corners[options.firstSlot + i];
        v = latch(s);
        v.source = source_.vertex(options.vertices, options.firstVertex + i);
    }
}

unsigned Converter::material(Address from, const ListOptions& options) {
    List out{};
    out.from = from;
    State s = start(options);
    std::map<std::array<u8, 16>, u16> known;
    run(from, s, out, known, options, 0);
    return materialOf(s, latch(s), out);
}

void Converter::geometry(Address from, const ListOptions& options, const TriangleSink& sink) {
    if (!sink) {
        throw std::invalid_argument("missing triangle sink");
    }
    State s;
    List out{};
    std::map<std::array<u8, 16>, u16> known;
    if (options.before) {
        const TriangleSink ignore = [](const auto&, const auto&, const auto&) {};
        out.from = options.before;
        out.sink = &ignore;
        run(out.from, s, out, known, options, 0);
    }
    out.from = from;
    bind(s, options);
    out.sink = &sink;
    run(from, s, out, known, options, 0);
}

unsigned Converter::list(Address from, const ListOptions& options) {
    const auto key = std::make_pair(from, options);
    const auto at = listNumbers_.find(key);
    if (at != listNumbers_.end()) {
        return at->second;
    }
    List out{};
    out.from = from;
    State s = start(options);
    std::map<std::array<u8, 16>, u16> known;
    run(from, s, out, known, options, 0);
    if (s.ownPrimitive) {
        out.flags |= N64_SETS_PRIMITIVE;
        std::copy(s.primitive, s.primitive + 4, out.primitive);
    }
    if (s.ownEnvironment) {
        out.flags |= N64_SETS_ENVIRONMENT;
        std::copy(s.environment, s.environment + 4, out.environment);
    }
    if (!out.loose.empty()) {
        out.flags |= N64_LOOSE;
        out.parts.insert(out.parts.begin(), {kLoose, std::move(out.loose)});
    }
    if (!out.vertices.empty()) {
        for (unsigned k = 0; k < 3; ++k) {
            float low = 1e9f, high = -1e9f;
            for (const N64Vertex& v : out.vertices) {
                const float x = k == 0 ? v.x : k == 1 ? v.y : v.z;
                low = std::min(low, x), high = std::max(high, x);
            }
            out.center[k] = (low + high) / 2, out.extent[k] = (high - low) / 2;
        }
    }
    const auto index = unsigned(lists_.size());
    lists_.push_back(std::move(out));
    listNumbers_.emplace(key, index);
    return index;
}

} // namespace fast3d

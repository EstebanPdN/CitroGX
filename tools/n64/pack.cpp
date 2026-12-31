// Write native data and its generated C tables. No source commands are serialized.
#include "fast3d.hpp"
#include <cstring>
#include <fstream>

namespace fast3d {
using citrogx::native::Image;

bool Converter::write(const std::string& packPath, const std::string& tablesPath,
                      const std::vector<Name>& names, const std::vector<Texture>& textures,
                      const std::vector<Name>& looks) const {
    // Never ship a partial translation. Reject bad exports before opening either file.
    if (warnings() || packPath == tablesPath || combiners_.empty()) {
        return false;
    }
    for (const auto& n : names) {
        if (n.number >= lists_.size()) {
            return false;
        }
    }
    for (const auto& n : looks) {
        if (n.number >= materials_.size()) {
            return false;
        }
    }
    for (const auto& n : textures) {
        if (n.number >= pictures_.size()) {
            return false;
        }
    }
    N64Pack pack{};
    static_assert(sizeof pack == 128);
    pack.magic = N64_PACK_MAGIC, pack.version = N64_PACK_VERSION;
    std::vector<u8> data(sizeof pack);
    const auto align = [&](std::size_t to) { data.resize((data.size() + to - 1) / to * to); };
    pack.imageStart = u32(data.size()), pack.imageCount = u32(pictures_.size());
    data.resize(data.size() + pictures_.size() * sizeof(Image));
    align(128);
    pack.vertexStart = u32(data.size());
    std::vector<u32> firstVertex, firstIndex;
    for (const List& l : lists_) {
        firstVertex.push_back(pack.vertexCount);
        if (!l.vertices.empty()) {
            const auto* p = reinterpret_cast<const u8*>(l.vertices.data());
            data.insert(data.end(), p, p + l.vertices.size() * sizeof(N64Vertex));
        }
        pack.vertexCount += u32(l.vertices.size());
    }
    align(128);
    pack.indexStart = u32(data.size());
    for (const List& l : lists_) {
        for (const Part& part : l.parts) {
            firstIndex.push_back(pack.indexCount);
            const auto* p = reinterpret_cast<const u8*>(part.indices.data());
            data.insert(data.end(), p, p + part.indices.size() * 2);
            pack.indexCount += u32(part.indices.size());
        }
    }
    for (std::size_t i = 0; i < pictures_.size(); ++i) {
        align(128);
        const std::size_t place = pack.imageStart + i * sizeof(Image);
        Image image = pictures_[i].image;
        image.data = std::int32_t(data.size() - place);
        std::memcpy(data.data() + place, &image, sizeof image);
        data.insert(data.end(), pictures_[i].pixels.begin(), pictures_[i].pixels.end());
    }
    align(128);
    pack.size = u32(data.size());
    u32 key = 2166136261u;
    for (std::size_t i = sizeof pack; i < data.size(); ++i) {
        key = (key ^ data[i]) * 16777619u;
    }
    pack.key = key;
    std::memcpy(data.data(), &pack, sizeof pack);
    std::ofstream file(packPath, std::ios::binary);
    file.write(reinterpret_cast<const char*>(data.data()), std::streamsize(data.size()));

    std::ofstream t(tablesPath);
    t << "/* Made by tools/n64 of CitroGX. */\n#include \"citrogx/n64.h\"\n\n";
    const auto bytes = [&](const u8* p, unsigned count) {
        t << '{';
        for (unsigned i = 0; i < count; ++i) {
            t << (i ? "," : "") << unsigned(p[i]);
        }
        t << '}';
    };
    char number[64];
    const auto real = [&](float v) {
        std::snprintf(number, sizeof number, "%.9g", double(v));
        std::string text = number;
        if (text.find_first_of(".en") == std::string::npos) {
            text += ".0";
        }
        return text + "f";
    };
    t << "static const N64Combiner combiners[] = {\n";
    for (const N64Combiner& c : combiners_) {
        t << "{{";
        for (unsigned i = 0; i < c.count; ++i) {
            t << (i ? "," : "") << "0x" << std::hex << c.words[i] << std::dec << 'u';
        }
        t << "}," << unsigned(c.count) << ',' << unsigned(c.stages) << ',';
        bytes(c.color, 6), t << ',', bytes(c.alpha, 6);
        t << ",{0,0}},\n";
    }
    t << "};\n";
    if (!pixels_.empty()) {
        t << "static const N64Pixel pixels[] = {\n";
        for (const auto& p : pixels_) {
            t << '{' << p.alphaTest << "u," << p.blend << "u," << p.depth << "u," << real(p.bias)
              << "},\n";
        }
        t << "};\n";
    }
    t << "const N64Tables n64Tables = {" << key << "u, combiners, " << combiners_.size()
      << (pixels_.empty() ? ", 0, " : ", pixels, ") << pixels_.size() << "};\n\n";
    const auto material = [&](const N64Material& m) {
        t << "{.image=" << m.image << ",.combiner=" << unsigned(m.combiner)
          << ",.mode=" << unsigned(m.mode) << ",.flags=" << unsigned(m.flags)
          << ",.cull=" << unsigned(m.cull) << ",.wrapS=" << unsigned(m.wrapS)
          << ",.wrapT=" << unsigned(m.wrapT) << ",.uv={" << real(m.uv[0]) << ',' << real(m.uv[1]) << ','
          << real(m.uv[2]) << ',' << real(m.uv[3]) << "},.primitive=";
        bytes(m.primitive, 4), t << ",.environment=";
        bytes(m.environment, 4), t << ",.fog=";
        bytes(m.fog, 4), t << ",.ambient=";
        bytes(m.ambient, 4), t << ",.light=";
        bytes(m.light, 4), t << ",.direction={";
        t << int(m.direction[0]) << ',' << int(m.direction[1]) << ',' << int(m.direction[2])
          << "},.fogScale=" << real(m.fogScale) << ",.fogStart=" << real(m.fogStart) << '}';
    };
    t << "static const N64Material materials[] = {\n";
    for (const N64Material& m : materials_) {
        material(m), t << ",\n";
    }
    t << "};\nstatic const N64Part parts[] = {\n";
    std::vector<std::size_t> firstPart;
    std::size_t part = 0;
    for (const List& l : lists_) {
        firstPart.push_back(part);
        for (const Part& p : l.parts) {
            t << '{';
            p.material == kLoose ? t << "0," : t << "materials+" << p.material << ',';
            t << firstIndex[part] << ',' << p.indices.size() << "},\n";
            ++part;
        }
    }
    t << "{0,0,0}};\n\n";
    for (const Name& n : names) {
        const List& l = lists_[n.number];
        if (!l.matrices.empty()) {
            t << "const float " << n.name << "_matrices[" << l.matrices.size() << "][3][4] = {\n";
            for (const auto& matrix : l.matrices) {
                t << '{';
                for (const auto& row : matrix.m) {
                    t << '{' << real(row[0]) << ',' << real(row[1]) << ',' << real(row[2]) << ','
                      << real(row[3]) << "},";
                }
                t << "},\n";
            }
            t << "};\n";
        }
        t << "const N64List " << n.name << "[1] = {{parts+" << firstPart[n.number] << ','
          << l.parts.size() << ',' << l.flags << ',' << firstVertex[n.number] << ",{"
          << real(l.center[0]) << ',' << real(l.center[1]) << ',' << real(l.center[2]) << "},{"
          << real(l.extent[0]) << ',' << real(l.extent[1]) << ',' << real(l.extent[2]) << "},";
        bytes(l.primitive, 4), t << ',', bytes(l.environment, 4);
        t << "}};\n";
    }
    for (const Name& n : looks) {
        t << "const N64Material " << n.name << " = ";
        material(materials_[n.number]), t << ";\n";
    }
    for (const Texture& n : textures) {
        t << "const N64Texture " << n.name << "[1] = {{" << n.number << ',' << n.left << ',' << n.top
          << ',' << n.width << ',' << n.height << ",0}};\n";
    }
    file.close();
    t.close();
    return bool(file) && bool(t);
}

void Converter::report(std::FILE* to) const {
    std::size_t vertices = 0, indices = 0, parts = 0, pixels = 0;
    for (const List& l : lists_) {
        vertices += l.vertices.size(), parts += l.parts.size();
        for (const Part& p : l.parts) {
            indices += p.indices.size();
        }
    }
    for (const Picture& p : pictures_) {
        pixels += p.pixels.size();
    }
    std::fprintf(to,
                 "%zu lists, %zu parts, %zu vertices, %zu triangles, %zu materials, %zu combiners\n",
                 lists_.size(), parts, vertices, indices / 3, materials_.size(), combiners_.size());
    std::fprintf(to, "%zu images with %zu KiB\n", pictures_.size(), pixels / 1024);
    for (const auto& [text, count] : warnings_) {
        std::fprintf(to, "warning: %s (%u)\n", text.c_str(), count);
    }
}

} // namespace fast3d

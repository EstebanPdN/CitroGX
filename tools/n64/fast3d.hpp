// Convert display lists of the Nintendo 64 into native models for the PICA200.
// This code runs on a computer, during the build of a game. The console gets only the result.
//
// A list and the lists that it calls become one N64List. Each run of triangles with the same state
// becomes one part. Combiner modes become combiner stages, render modes become pixel tests, and
// tiles become images in the order of the GPU.
#ifndef CITROGX_TOOLS_N64_FAST3D_HPP
#define CITROGX_TOOLS_N64_FAST3D_HPP

#include "citrogx/n64.h"
#include "citrogx/native_format.h"
#include "citrogx/n64_transform.hpp"
#include "citrogx/n64_rect.hpp"
#include "raster.hpp"

#include <array>
#include <bitset>
#include <cstdint>
#include <cstdio>
#include <deque>
#include <functional>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace fast3d {

using u8 = std::uint8_t;
using u16 = std::uint16_t;
using u32 = std::uint32_t;
using u64 = std::uint64_t;
using s8 = std::int8_t;
using s16 = std::int16_t;

enum class Microcode { Fast3D, F3DEX, F3DEX2 };
using Address = u64; // Zero is no address.

struct Command {
    u32 high;
    u64 low;          // Wide enough for an address of this computer.
    u32 byteOffset{}; // Subrange of an external vertex or light resource.
};
struct SourceVertex {
    s16 place[3];
    s16 coordinate[2];
    u8 color[4];
    u16 flags{}; // Retained for collision geometry.
};
struct SourceLight {
    u8 color[3];
    s8 direction[3];
};

// The data of the game. A port writes one for its own files or for the image of a cartridge.
class Source {
public:
    virtual ~Source() = default;
    virtual Command command(Address list, unsigned index) const = 0;
    virtual Address resolve(u64 word) const = 0; // Segmented address to address.
    virtual SourceVertex vertex(Address vertices, unsigned index) const = 0;
    virtual SourceLight light(Address light) const = 0;
    virtual const u8* bytes(Address at, std::size_t size) const = 0; // In the order of the cartridge.
    virtual std::string name(Address at) const = 0;                  // For messages.
};

// The colors and sizes of the N64: the values of G_IM_FMT and G_IM_SIZ.
enum Format : u8 { RGBA, YUV, CI, IA, I };
enum Size : u8 { Bits4, Bits8, Bits16, Bits32 };

struct Tile {
    u8 format{}, size{};
    u16 line{}, memory{};
    u8 palette{};
    u8 modeS{}, modeT{}, maskS{}, maskT{}, shiftS{}, shiftT{};
    u16 left{}, top{}, right{}, bottom{};
    auto operator<=>(const Tile&) const = default;
};

struct ListOptions {
    // The caller draws the list with the depth buffer and without a blend. Then the order of the
    // triangles does not change the picture, thus triangles with the same state become one part.
    bool anyOrder{};
    u32 geometry{}; // Geometry mode of the caller, in the bits of Geometry below.
    // The list that the game always draws before this one, or zero. Some models set a light or a
    // texture in one list and use it in the next ones.
    Address before{};
    // Optional caller vertices. The source supplies real data at this logical address.
    Address vertices{};
    unsigned firstVertex{}, vertexCount{}, firstSlot{};
    auto operator<=>(const ListOptions&) const = default;
};

// Geometry modes, independent of the microcode.
enum Geometry : u32 {
    DepthBuffer = 1,
    Shade = 4,
    CullFront = 0x200,
    CullBack = 0x400,
    Fog = 0x10000,
    Lighting = 0x20000,
    TextureGen = 0x40000,
    TextureGenLinear = 0x80000,
    Smooth = 0x200000
};

// Direct output for a screen producer. Coordinates are quarter pixels.
struct Rectangle {
    citrogx::n64::rect::Box box{}, clip{};
    citrogx::n64::rect::Tile tile{};
    u32 fill{}, primitive{}, environment{};
    u16 depth{};
    u8 tileNumber{}, cycle{};
    bool textured{}, clipped{}, depthTarget{}, primitiveDepth{};
};

class Converter {
public:
    Converter(const Source& source, Microcode microcode, RasterPolicy policy = RasterPolicy::Layer)
        : source_(source), code_(microcode), policy_(policy) {}

    unsigned list(Address list, const ListOptions& options);

    // Visit original faces in call order. Ignore GPU state and do not populate
    // the model cache. A preceding list can fill the vertex cache without
    // contributing any faces to the visitor.
    using TriangleSink =
        std::function<void(const SourceVertex&, const SourceVertex&, const SourceVertex&)>;
    void geometry(Address list, const ListOptions& options, const TriangleSink& sink);
    std::vector<Rectangle> rectangles(Address list, const ListOptions& options = {});
    // The host can export the palette with its own animation data.
    const std::vector<citrogx::Matrix>& matrices(unsigned index) const {
        return lists_.at(index).matrices;
    }
    const std::vector<N64Vertex>& vertices(unsigned index) const { return lists_.at(index).vertices; }
    const N64Material& look(unsigned index) const { return materials_.at(index); }
    const N64Combiner& combiner(unsigned index) const { return combiners_.at(index); }
    const N64Pixel& pixel(unsigned index) const { return pixels_.at(index); }

    // An image that the program uses by itself. The coordinates 0 to 1 cover width by height texels.
    unsigned image(Address pixels, Format format, Size size, unsigned width, unsigned height,
                   Address palette = 0);

    // The same for colors that a port made: red in the low byte, row 0 at t = 0.
    unsigned picture(const std::vector<u32>& rgba, unsigned width, unsigned height, Format format,
                     Size size, const std::string& name);
    std::vector<u32> decode(Address from, Address palette, Format format, Size size, unsigned width,
                            unsigned height, unsigned rowBytes) const;
    // The state at the end of a list, for triangles that the program makes.
    unsigned material(Address list, const ListOptions& options);

    struct Name {
        std::string name;
        unsigned number;
    };
    struct Texture {
        std::string name;
        unsigned number;
        unsigned left, top, width, height; // In texels of the image.
    };
    // Write GPU data and tables, including one NAME_matrices palette per static model.
    // Returns false before opening the files if any conversion warnings remain.
    bool write(const std::string& pack, const std::string& tables, const std::vector<Name>& lists,
               const std::vector<Texture>& textures, const std::vector<Name>& materials) const;
    // Write one file with its combiners, pixel states, materials and lists inside, for
    // citrogx::n64::open(bank, pack). A list has the number of its place in `lists`, and a material
    // that material() returned keeps its number. `extra` is for the program: poses, names, clips.
    // Returns false before opening the file if any conversion warnings remain.
    bool writePack(const std::string& pack, const std::vector<unsigned>& lists,
                   const std::vector<u8>& extra = {}) const;
    void report(std::FILE* to) const;
    unsigned warnings() const { return unsigned(warnings_.size()); }

private:
    struct Load {
        Address from{};
        u32 bytes{};
        u16 width{}; // Of the source image, for a tile of a larger image.
        u8 size{};
        bool tile{};
        u16 left{}, top{}, right{}, bottom{};
        auto operator<=>(const Load&) const = default;
    };
    struct Corner { // A vertex with the state at the time of its load.
        citrogx::Matrix transform{citrogx::n64::identity};
        SourceVertex source{};
        u32 geometry{};
        u16 scaleS{}, scaleT{};
        SourceLight diffuse{}, ambient{};
        bool hasDiffuse{}, hasAmbient{};
        unsigned lightCount{};
        bool set{};
    };
    struct State {
        u32 geometry{};
        u32 modeHigh{}, modeLow{};
        u8 blendAlpha{};
        Address colorTarget{}, depthTarget{};
        Rectangle rect{};
        citrogx::n64::ModelStack<> model;
        bool ownMode{};
        u32 combineHigh{}, combineLow{};
        bool textured{};
        u16 scaleS{0xFFFF}, scaleT{0xFFFF};
        u8 tile{}, levels{};
        std::array<Tile, 8> tiles{};
        std::map<u16, Load> memory;
        Load source{};
        // A later block can overwrite part of an earlier upload. Track
        // valid bytes separately from color table entries.
        std::array<u8, 4096> texels{};
        std::bitset<4096> initialized;
        std::bitset<4096> exchanged; // Loaded without a line step. See samplerOf().
        std::array<Address, 256> palette{};
        u8 primitive[4]{}, environment[4]{}, fog[4]{};
        bool ownPrimitive{}, ownEnvironment{}, ownFog{}, ownFogRange{};
        s16 fogScale{}, fogStart{};
        SourceLight lights[8]{};
        bool ownLight[8]{};
        unsigned lightCount{1};
        std::array<Corner, 128> corners{};
    };
    // One budget for a root and all its calls, including tail branches.
    static constexpr unsigned kCommandLimit = 1u << 20;
    unsigned remaining_{};
    static constexpr unsigned kLoose = ~0u;
    struct Part {
        unsigned material; // Or kLoose.
        std::vector<u16> indices;
    };
    struct List {
        Address from;
        const TriangleSink* sink{};
        std::vector<Rectangle>* rectangles{};
        std::vector<citrogx::Matrix> matrices;
        std::vector<Part> parts;
        std::vector<N64Vertex> vertices;
        std::vector<u16> loose; // Indices for vertices of the program.
        u16 flags{};
        u8 primitive[4]{}, environment[4]{};
        float center[3]{}, extent[3]{};
    };
    struct Picture {
        citrogx::native::Image image{};
        std::vector<u8> pixels;
        std::string name;
    };
    struct Sampler {
        unsigned image;
        u8 wrapS, wrapT;
        float scale[2], offset[2];
        bool grey, points;
    };

    void run(Address list, State& s, List& out, std::map<std::array<u8, 16>, u16>& known,
             const ListOptions& o, unsigned depth);
    void triangle(State& s, List& out, std::map<std::array<u8, 16>, u16>& known, const ListOptions& o,
                  unsigned a, unsigned b, unsigned c);
    std::vector<u32> decodePixels(const u8* pixels, const Address* palette, bool intensityAlpha,
                                  Format format, Size size, unsigned width, unsigned height,
                                  unsigned rowBytes) const;
    unsigned materialOf(const State& s, const Corner& corner, const List& out);
    static Picture encode(const std::vector<u32>& rgba, unsigned width, unsigned height, Format format,
                          Size size, const std::string& name);
    unsigned store(Picture&& p);
    bool samplerOf(const State& s, unsigned tile, const Corner& corner, const List& out, Sampler& to,
                   Picture* pending = nullptr);
    bool pairedSampler(const State& s, const Corner& corner, const List& out, Sampler& to);
    unsigned combinerOf(const State& s, bool grey, bool fogged, const List& out);
    u8 modeOf(const State& s) const;
    State start(const ListOptions& options);
    void bind(State&, const ListOptions&);
    static Corner latch(const State& state);
    void matrix(State& state, List& out, const Command& command, unsigned flags);
    void modify(State& state, List& out, unsigned index, unsigned field, u32 value);
    void warn(const List& at, const std::string& text);
    // The images, vertices and indices of all lists, after what `data` has already.
    void geometryOf(N64Pack& pack, std::vector<u8>& data, std::vector<u32>& firstVertex,
                    std::vector<u32>& firstIndex) const;
    static void seal(N64Pack& pack, std::vector<u8>& data);

    const Source& source_;
    Microcode code_;
    RasterPolicy policy_;
    // The accessors return references. They stay valid while more lists follow.
    std::deque<N64Pixel> pixels_;
    std::deque<List> lists_;
    std::map<std::pair<Address, ListOptions>, unsigned> listNumbers_;
    std::deque<N64Material> materials_;
    std::map<std::string, unsigned> materialNumbers_;
    std::deque<N64Combiner> combiners_;
    std::map<std::string, unsigned> combinerNumbers_;
    std::vector<Picture> pictures_;
    std::map<std::string, unsigned> pictureNumbers_;
    std::map<std::string, unsigned> warnings_;
};

} // namespace fast3d

#endif // CITROGX_TOOLS_N64_FAST3D_HPP

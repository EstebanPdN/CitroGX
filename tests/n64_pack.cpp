// Convert generated lists, write one pack with its tables inside, load it and draw it.
#include "fast3d.hpp"
#include "picture.hpp"

#include <citrogx/n64.hpp>
#include <citrogx/n64_rect.hpp>
#include <3ds.h>

#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iterator>
#include <stdexcept>

namespace {
namespace gx = citrogx;
namespace model = gx::n64;
using namespace fast3d;

void require(bool ok, const char* message) {
    if (!ok) {
        throw std::runtime_error(message);
    }
}

// List 1 draws a square with one color for each half. List 2 names vertices of the program.
class Shapes final : public Source {
public:
    Command command(Address list, unsigned i) const override {
        constexpr Command square[]{{0xfa000000, 0x20c040ff}, {0xfc000000 | (0xffffff & ~0u), 0xfffe793c},
                                   {0x0400103f, 4},          {0xbf000000, 0x00000204},
                                   {0xfcffffff, 0xfffe78fc}, {0xbf000000, 0x00000406},
                                   {0xb8000000, 0}};
        constexpr Command loose[]{{0xb1000204, 0x00000406}, {0xb8000000, 0}};
        return list == 1 ? square[i] : loose[i];
    }
    Address resolve(fast3d::u64 word) const override { return word; }
    SourceVertex vertex(Address, unsigned i) const override {
        const bool right = i == 1 || i == 2;
        return {{s16(right ? 1200 : 400), s16(i < 2 ? 100 : 860), 0}, {}, {250, 0, 0, 255}, 0};
    }
    SourceLight light(Address) const override { throw std::out_of_range("light"); }
    const u8* bytes(Address, std::size_t) const override { throw std::out_of_range("bytes"); }
    std::string name(Address at) const override { return std::to_string(at); }
};

struct File {
    std::vector<char> bytes;
    N64Pack* pack{};

    explicit File(const std::vector<char>& from) : bytes(from) {
        pack = static_cast<N64Pack*>(linearMemAlign(from.size(), 128));
        require(pack != nullptr, "linear memory");
        reset();
    }
    ~File() { linearFree(pack); }
    void reset() { std::memcpy(pack, bytes.data(), bytes.size()); }
    template <class T> T* at(u32 start) { return reinterpret_cast<T*>(reinterpret_cast<char*>(pack) + start); }
};
} // namespace

int main() {
    try {
        Shapes shapes;
        Converter build(shapes, Microcode::F3DEX);
        const unsigned square = build.list(1, {.geometry = Smooth}), loose = build.list(2, {});
        build.picture(std::vector<u32>(256, 0xff00ffff), 16, 16, RGBA, Bits16, "yellow");
        require(!build.warnings(), "conversion");
        const auto path = std::filesystem::path("one-pack-of-a-test.bin");
        require(!std::filesystem::exists(path), "fixture already exists");
        require(!build.writePack(path.string(), {99}) && !std::filesystem::exists(path), "unknown list");
        // The order here gives the numbers in the bank.
        require(build.writePack(path.string(), {loose, square, square}, {1, 2, 3, 4, 5}), "write");
        std::ifstream in(path, std::ios::binary);
        File file(std::vector<char>(std::istreambuf_iterator<char>(in), {}));
        in.close();
        std::filesystem::remove(path);

        require(model::start(), "start");
        model::Bank bank;
        require(model::open(bank, file.pack) && bank.listCount == 3 && bank.materialCount == 2 &&
                    bank.pack->extraSize == 5 && file.at<u8>(bank.pack->extraStart)[4] == 5 &&
                    model::image(bank, 0) && !model::image(bank, 1), "open");
        const auto* order = model::indices(bank, bank.lists[0]);
        require(order && order[0] == 0 && order[4] == 2 && order[5] == 3 && !bank.lists[0].parts->material &&
                    !model::indices(bank, bank.lists[1]), "loose vertices");
        require(bank.lists[1].partCount == 2 && bank.lists[1].center[0] == 800 && bank.lists[1].extent[1] == 380 &&
                    (bank.lists[1].flags & N64_SETS_PRIMITIVE) && bank.lists[1].primitive[1] == 0xc0, "list record");
        const gx::Pose pose{&model::identity, nullptr, nullptr, 1};
        N64State state{};
        state.mode = N64_OPAQUE;
        gx::beginStep(1);
        gx::flat(model::rect::Screen{400, 240}.canvas().m);
        model::draw(bank, bank.lists[0], &pose, state); // Its vertices belong to the program.
        model::draw(bank, bank.lists[1], &pose, state);
        gx::endStep();
        gx::finish();
        const auto p = gx::host::lcd();
        const auto *red = p.at(250, 60), *green = p.at(150, 180), *none = p.at(20, 120);
        require(red[0] > 240 && red[1] < 8 && green[0] == 0x20 && green[1] == 0xc0 && green[2] == 0x40 && !none[0],
                "picture of a pack");
        model::close(bank);

        const auto refused = [&](const std::function<void()>& damage) {
            file.reset();
            damage();
            model::Bank bad;
            const bool open = model::open(bad, file.pack);
            if (open) {
                model::close(bad);
            }
            return !open && !bad.pack && !bad.memory;
        };
        auto* pack = file.pack;
        require(!refused([] {}), "an intact pack");
        require(refused([&] { file.at<gx::native::Image>(pack->imageStart)->dataSize = 511; }), "short image");
        require(refused([&] { file.at<gx::native::Image>(pack->imageStart)->heightLog2 = 6; }), "tall image");
        require(refused([&] { file.at<N64FilePart>(pack->partStart)[1].material = 2; }), "material number");
        require(refused([&] { file.at<N64FilePart>(pack->partStart)[1].firstIndex = 1u << 30; }), "index range");
        require(refused([&] { file.at<N64FileList>(pack->listStart)[2].partCount = 9; }), "part range");
        require(refused([&] { file.at<N64Material>(pack->materialStart)[0].image = 1; }), "image number");
        require(refused([&] { pack->version = 1; }) && refused([&] { pack->listCount = 1u << 28; }), "header");
        gx::stop();
    } catch (const std::exception& e) {
        std::fprintf(stderr, "N64 pack: %s\n", e.what());
        return 1;
    }
}

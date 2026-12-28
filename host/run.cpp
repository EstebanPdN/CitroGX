// Run an example without a console and save its last picture.
// Compile the example with main renamed to example.
#include "3ds.h"
#include "picture.hpp"

#include <cstdio>
#include <cstdlib>

int example();

int main(int argc, char** argv) {
    if (argc < 3) {
        std::fprintf(stderr, "Usage: %s STEPS PICTURE.png [SCALE]\n", argv[0]);
        return 2;
    }
    hostFrames(unsigned(std::atoi(argv[1])));
    citrogx::host::setScale(argc > 3 ? unsigned(std::atoi(argv[3])) : 1);
    if (const int failed = example()) {
        return failed;
    }
    const auto* gpu = citrogx::host::gpu();
    for (const auto& what : gpu->missing()) {
        std::fprintf(stderr, "The software PICA200 has no %s.\n", what.c_str());
    }
    return citrogx::host::writePng(argv[2], citrogx::host::lcd()) ? 0 : 1;
}

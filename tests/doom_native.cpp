// Compile and execute generated C++ branches, then resume an ACSe script.
// These fixtures supply the minimal engine ABI for two synthetic functions.
#include <citrogx/doom/native.hpp>
#include <cstdio>
#include <cstring>
#ifdef __3DS__
#include <3ds.h>
#endif

namespace {
using VMOP = std::uint32_t;
#include "fixture.inc"

struct Context {
    const VMOP* code;
    bool alternate;
    int value{};
    unsigned current{};

#define A int((*pc >> 8) & 255)
#define BC int(*pc >> 16)
#define LOD_ZS_METHODS
#include "lod_zs_native.inc"
#undef LOD_ZS_METHODS
#undef BC
#undef A
};

using Entry = citrogx::doom::Body<Context>;
#include "lod_zs_native.inc"

int bind(const VMOP* input) {
    return citrogx::doom::findBody(entries, opcodes, controls, {3, 5, 9}, 5,
                                   [input](unsigned i) { return input[i]; });
}

bool branches() {
    const int index = bind(words);
    if (index < 0) return false;
    Context first{words, false}, second{words, true};
    VMOP changed[5];
    std::memcpy(changed, words, sizeof changed);
    changed[2] ^= 256; // A different jump with the same length must not match.
    return entries[index].run(first) == 2 && entries[index].run(second) == 4 &&
           bind(changed) < 0;
}

int match(const unsigned char* bytes, int length) {
#define LOD3DS_ACS_MATCH
#include "lod_acs_native.inc"
#undef LOD3DS_ACS_MATCH
    return 0;
}

enum State { SCRIPT_Running, SCRIPT_Delayed, SCRIPT_Suspended, SCRIPT_PleaseRemove, Invalid };
struct Behavior {
    unsigned PC2Ofs(unsigned offset) const { return offset; }
    unsigned Ofs2PC(unsigned offset) const { return offset; }
};

State resume(int id, unsigned& pc, int& ticks) {
    Behavior module;
    auto* activeBehavior = &module;
    State state = SCRIPT_Running;
    int Stack[4]{}, sp = 0;
    unsigned runaway = 0;
    auto PushToStack = [&](int value) { Stack[sp++] = value; };
    auto special = [&](int number, int script) {
        if (number == 81 && script == 5) state = SCRIPT_Suspended;
    };
    switch (id) {
#include "lod_acs_native.inc"
    }
acs_native_runaway:
    return Invalid;
acs_native_done:
    return state;
}

// The script suspends itself. The next call starts at the instruction after the special.
bool continuesAfterSpecial() {
    const int id = match(special, sizeof special);
    unsigned pc = 8;
    int ticks = 0;
    return id && resume(id, pc, ticks) == SCRIPT_Suspended && pc == 12 && !ticks &&
           resume(id, pc, ticks) == SCRIPT_Delayed && pc == 15 && ticks == 7 &&
           resume(id, pc, ticks) == SCRIPT_PleaseRemove;
}

bool scripts() {
    const int id = match(bytes, sizeof bytes);
    bytes[9] ^= 1;
    unsigned pc = 8, bad = 9;
    int ticks = 0;
    return id && !match(bytes, sizeof bytes) && resume(id, bad, ticks) == Invalid &&
           resume(id, pc, ticks) == SCRIPT_Delayed && pc == 11 && ticks == 7 &&
           resume(id, pc, ticks) == SCRIPT_PleaseRemove && continuesAfterSpecial();
}

constexpr std::uint8_t banks[]{0, 1, 1, 1, 2, 1};
static_assert(citrogx::doom::resultCapacity(nullptr, 1) == 0);
static_assert(citrogx::doom::resultCapacity(nullptr, -1) == -1);
static_assert(citrogx::doom::resultCapacity(banks, 1) == 1);
static_assert(citrogx::doom::argumentSlot(banks, 6, 1, 0, 3) == 1);
static_assert(citrogx::doom::argumentSlot(banks, 6, 1, 1, 3) == -1);
static_assert(citrogx::doom::argumentSlot(banks, 6, 1, 3, 1) == 5);
static_assert(citrogx::doom::argumentSlot(banks, 6, 1, 4, 1) == -1);
} // namespace

int main() {
#ifdef __3DS__
    gfxInitDefault();
    consoleInit(GFX_TOP, nullptr);
#endif
    const bool valid = branches(), acs = scripts();
    std::printf("\n  CitroGX   Native script checks\n\n"
                "  Branches and jump validation    %s\n"
                "  ACSe match, delay and resume    %s\n\n  %s\n",
                valid ? "OK" : "FAIL", acs ? "OK" : "FAIL", valid && acs ? "PASS" : "FAIL");
#ifdef __3DS__
    std::puts("\n  START   Exit");
    while (aptMainLoop()) {
        hidScanInput();
        if (hidKeysDown() & KEY_START) break;
        gspWaitForVBlank();
    }
    gfxExit();
#endif
    return valid && acs ? 0 : 1;
}

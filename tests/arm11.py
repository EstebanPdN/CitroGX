"""Compare ARM11 code with its scalar build, including predicated instruction slots.

Run python3 -IB tests/arm11.py with devkitARM and the optional unicorn 2 Python module.
This test measures executed instructions. It does not simulate cycle timing or a GPU.
"""

import os
from pathlib import Path
import random
import struct
import subprocess
import tempfile

from unicorn import Uc, UC_ARCH_ARM, UC_MODE_ARM, UC_HOOK_BLOCK
from unicorn import arm_const as reg

ROOT = Path(__file__).resolve().parents[1]
ARM = Path(os.getenv("DEVKITARM", Path.home() / "devkitpro/devkitARM")) / "bin"
FLAGS = """-std=gnu++20 -march=armv6k -mtune=mpcore -marm -mfloat-abi=hard -mfpu=vfp
-mtp=soft -mword-relocations -ffunction-sections -fdata-sections -D__3DS__ -fno-exceptions
-fno-rtti -fno-strict-aliasing -Wall -Wextra -Iinclude -Ihd/include""".split()
CODE, LOOK, COLORS, OUT, STOP = 0x10000, 0x20000, 0x21000, 0x26000, 0x30000
GUARD = bytes(range(16))
REGISTERS = [reg.UC_ARM_REG_R0, reg.UC_ARM_REG_R1, reg.UC_ARM_REG_R2, reg.UC_ARM_REG_R3]


def tool(name, *args):
    return subprocess.check_output([ARM / ("arm-none-eabi-" + name), *args], cwd=ROOT, text=True)


class Runner:
    def __init__(self, tmp, opt, scalar):
        elf, flat = tmp / "test", tmp / "test.bin"
        flags = ["-DCITROGX_SCALAR"] if scalar else []
        tool("g++", *FLAGS, opt, *flags, "tests/arm11.cpp", "-nostdlib",
             f"-Wl,-Ttext={CODE:#x},-e,material", "-o", elf)
        tool("objcopy", "-O", "binary", elf, flat)
        self.symbols = {s[2]: int(s[0], 16) for row in tool("nm", elf).splitlines()
                        if len(s := row.split()) == 3}
        self.cpu = cpu = Uc(UC_ARCH_ARM, UC_MODE_ARM)
        cpu.ctl_set_cpu_model(reg.UC_CPU_ARM_11MPCORE)
        cpu.mem_map(CODE, STOP - CODE)
        cpu.mem_write(CODE, flat.read_bytes())
        cpu.hook_add(UC_HOOK_BLOCK, self.count)
        self.cost = 0

    def count(self, cpu, address, size, data):
        self.cost += size // 4

    def run(self, name, args, data, dst, initial):
        cpu = self.cpu
        for address, value in data:
            cpu.mem_write(address, value)
        cpu.mem_write(dst - len(GUARD), GUARD + initial + GUARD)
        for register, value in zip(REGISTERS, args):
            cpu.reg_write(register, value)
        cpu.reg_write(reg.UC_ARM_REG_LR, STOP)
        cpu.reg_write(reg.UC_ARM_REG_SP, STOP - 16)
        self.cost = 0
        cpu.emu_start(self.symbols[name], STOP, count=200000)
        assert cpu.reg_read(reg.UC_ARM_REG_PC) == STOP
        assert cpu.mem_read(dst - len(GUARD), len(GUARD)) == GUARD
        assert cpu.mem_read(dst + len(initial), len(GUARD)) == GUARD
        return cpu.mem_read(dst, len(initial))


def check(tmp, opt):
    old, new = Runner(tmp, opt, True), Runner(tmp, opt, False)
    slots = {}

    def compare(name, args, data, dst, initial, expected=None, label=None, result=None):
        a, b = (runner.run(name, args, data, dst, initial) for runner in (old, new))
        if result is not None:
            assert all(r.cpu.reg_read(REGISTERS[0]) == result for r in (old, new))
        assert a == b and (expected is None or a == expected), (name, args, label)
        if label:
            slots.setdefault(label, []).append((old.cost, new.cost))

    for start in range(0, 65536, 256):
        colors = b"".join(struct.pack("<12H28x", *((i + j * 5461) & 65535 for j in range(12)))
                          for i in range(start, start + 256))
        compare("colors", [LOOK, COLORS, OUT], [(LOOK, bytes(252)), (COLORS, colors)],
                OUT, bytes(256 * 76))
        block = struct.pack("<256H", *range(start, start + 256))
        for n in (16, 256):
            for offset in (0, 2):
                source = COLORS + offset
                for dst in (OUT + offset, source):
                    compare("gba", [dst, source, n], [(source, block)], dst, block[:n*2],
                            label=f"GBA {n}", result=1)
        for level in (*range(16), 31):
            compare("snes", [OUT, COLORS, level], [(COLORS, block)], OUT, bytes(1024),
                    label=f"SNES {level}" if level in (0, 7, 15, 31) else None)

    rng = random.Random(943894)
    for n in range(1, 97):
        size = 4*n + (8 if n > 64 else 4)
        for offset in range(4):
            for capacity in (size - 1, size):
                src = COLORS + offset
                initial = rng.randbytes(size * 4)
                label = f"rows {n} +{offset}" if n in (1, 2, 4, 16, 64, 96) and offset < 2 and capacity == size else None
                compare("uniforms", [OUT, src, n, capacity], [(src, rng.randbytes(16*n))], OUT,
                        initial, initial if capacity < size else None, label, int(capacity == size))

    for count, n, (look, colors, initial, _), expected in cases():
        src, dst = COLORS + (2 if n & 4 else 0), OUT + (n & 3)
        data = [(LOOK, look), (src, colors)]
        for name, width in (("material", 76), ("enhanced", 83)):
            target = expected[:width]
            if name == "material":
                target[52+count:64] = bytes(12-count)
            compare(name, [LOOK, src, dst], data, dst, initial[:width], target,
                    f"{name} {count}" if count in (0, 1, 4, 12) else None)

    for key, pairs in slots.items():
        low, high = min(pairs), max(pairs)
        savings = [a-b for a, b in pairs]
        print(f"{opt} {key:14} {low[0]:5} -> {low[1]:5}  saved {min(savings)}..{max(savings)}")


def cases():
    rng = random.Random(943894)
    edges = (-32768, -1024, -257, -256, -1, 0, 1, 127, 128, 255, 256, 32767)
    for count in range(13):
        for n in range(128):
            channels = [edges[(n + i) % 12] if n < 12 else rng.randrange(-32768, 32768) for i in range(12)]
            tail = bytearray(rng.randbytes(28))
            tail[0] = (0, 1, 127, 128, 254, 255)[n % 6]
            initial = rng.randbytes(83)
            expected = bytearray(initial)
            expected[:12] = bytes([0, 255, 32, 64, 96, 128, 160, 192, 224, 0, 0, 0])
            expected[12:24] = bytes(x & 255 for x in channels)
            expected[24:52] = tail
            expected[43] = 255
            expected[64:76] = bytes(min(255, max(0, x)) for x in channels)
            look = bytearray(252)
            look[1] = count
            for i in range(count):
                # Only read initialized inputs. Force chains, signed summands and boundary weights.
                sources = [*range(52 + i), *range(64, 76)]
                a, b, c, d = rng.choices(sources, k=4)
                if n < 72:
                    a = 51 + i if i else 12 + n % 12
                    b, c = 64 + (i + n) % 12, 24
                mode = (n // 6 + i) % 12
                sub, scale, wrap = mode & 1, mode // 4, (mode >> 1) & 1
                struct.pack_into("8B", look, 156 + i * 8, a, b, c, d, sub, scale, wrap, 0)
                weight = expected[c] + (expected[c] >= 128)
                mix = expected[a] + ((expected[b] - expected[a]) * weight + 128) // 256
                value = (expected[d] - mix if sub else expected[d] + mix) * (2 ** scale)
                expected[52 + i] = value % 256 if wrap else min(255, max(0, value))
            yield count, n, (bytes(look), struct.pack("<12h", *channels) + tail, initial, n), expected


if __name__ == "__main__":
    print(tool("g++", "--version").splitlines()[0])
    with tempfile.TemporaryDirectory() as directory:
        for level in ("-O2", "-O3"):
            check(Path(directory), level)

"""Select the common paths through the scene vertex shader at build time.

The group of meshes which share a draw all take the same IFU branches.
Copy only the instructions on that path. Use the original register numbers,
operand descriptors and arithmetic, in the same order. A different combination
of switches still enters scene.v.pica at its usual entry.
"""
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import pica_shader_paths as pica

# Bits 0..14 follow scene.v.pica and Painter::switches; bit 15 is the one thing that
# the program compares for itself (IFC), S_Room. Bits 16..18 select enabled texture units. Unlisted combinations use the full shader.
PATHS = {
    0x30840: 'UV0 then fog',
    0x74211: 'light, UV0 and fog',
    0x76219: 'light, UV0 and local normal, fog via alpha',
    0x74fc0: 'three generated coordinates',
    0x30240: 'two UV0 coordinates',
}
# The high-detail path uses a different set of texture generators.
# All tables have identical base programs, outputs and descriptors.
# Upload one table per list, never both into the 512-word code memory.
HD_PATHS = {
    0x799d4: 'light of a scene, shadow and two surface coordinates',
    0x719d0: 'shadow and two surface coordinates',
    0x00000: 'solid depth caster',
    0x703dd: 'lit actor, shadow and two surface coordinates',
    0x10040: 'single surface coordinate',
}
# Where lamps and fires light the scene again.
LAMP_PATHS = {
    0x799d4: 'light of a scene, shadow and two surface coordinates',
    0x00000: 'solid depth caster',
    0x703dd: 'lit actor, shadow and two surface coordinates',
    0x77e59: 'texture, lamp coordinates by its distance from the plane and fog in alpha',
}
# The lamp's own path. A corner of a large floor is far from the lamp and sees it at a low angle, although the floor is lit
# below it. How far the lamp is in front of the plane is the same at every corner, so the way to it keeps its length here.
LAMP_PATH = 0x77e59
CAPACITY = 512


def in_lengths(path):
    """Leave out the three instructions that give the way to the first light a length of 1."""
    for i in range(len(path) - 3):
        dot, root, scale, facing = path[i:i + 4]
        if [w >> 26 for w in (dot, root, scale, facing)] != [1, 15, 8, 3]:
            continue
        way = dot >> 12 & 127
        if dot >> 7 & 31 == way and scale >> 21 & 31 == way and way == scale >> 12 & 127 and way == facing >> 7 & 31:
            return path[:i] + path[i + 3:]
    raise ValueError('no way to a light found')


def selected(code, start, end, mask):
    pc = start
    while pc < end:
        word = code[pc]
        op = word >> 26
        if op in (pica.IFU, pica.IFC):
            alternate, size = (word >> 10) & 0xfff, word & 255
            if not pc < alternate <= alternate + size <= end:
                raise ValueError('unexpected IFU limits')
            if mask >> (15 if op == pica.IFC else word >> 22 & 15) & 1:
                yield from selected(code, pc + 1, alternate, mask)
            else:
                yield from selected(code, alternate, alternate + size, mask)
            pc = alternate + size
        elif op == pica.NOP or op >> 1 == 0x17:  # CMP
            pc += 1
        elif op == pica.END:
            yield word
            return
        elif 0x20 <= op < 0x30:
            raise ValueError(f'unsupported control instruction at {pc}')
        else:
            yield word
            pc += 1


def compact(path, descs, units, from_eye=False):
    """Remove unused coordinate calculations. Treat partial register writes conservatively."""
    if path[-1] >> 26 != pica.END:
        raise ValueError('missing final END')
    # Initialize unused outputs with the same full-width MOV used to initialize r0.
    initial = path[0]
    if (initial >> 26 != 0x13 or initial >> 21 & 31 != 16 or
            initial >> 12 & 127 < 32 or descs[initial & 127] & 15 != 15):
        raise ValueError('expected the scene shader to start with a constant MOV')
    live = [0] * 32
    kept = [path[-1]]
    unused = set()
    for word in reversed(path[:-1]):
        op = word >> 26
        if op == pica.MOVA:          # Only its first lane is used here
            kept.append(word)
            reg = word >> 12 & 127
            if 16 <= reg < 32:
                live[reg] |= 8 >> ((descs[word & 127] >> 11) & 3)
            continue
        if op >= 0x38:  # MAD
            dest = word >> 24 & 31
            desc = descs[word & 31]
            src = [word >> 17 & 31, word >> 10 & 127, word >> 5 & 31]
        elif op in (0, 1, 2, 3, 8, 9, 12, 13, 14, 15, 19):  # ADD, DP3, DP4, DPH, MUL, SGE, MAX, MIN, RCP, RSQ, MOV
            dest = word >> 21 & 31
            desc = descs[word & 127]
            src = [word >> 12 & 127]
            if op < 14:
                src.append(word >> 7 & 31)
        else:
            raise ValueError(f'Unsupported instruction {op:#x}')
        if 2 <= dest <= 4 and not (units & (1 << (dest - 2))):
            # Replace all disjoint writes of this unused vector by one
            # full MOV. The graphics hardware still requires every lane.
            if dest not in unused:
                unused.add(dest)
                kept.append(initial & ~(31 << 21) | dest << 21)
            continue
        # Projected lamp coordinates copy the position in front of the eye.
        # r1 already has the same w (1). Use its four values directly, and
        # let the liveness pass discard the two temporary initialisations.
        if from_eye and op == 2 and dest in (3, 4) and src[1] == dest + 26:
            word = (word & ~(31 << 7)) | (17 << 7)
            src[1] = 17
        needed = desc & 15
        if dest >= 16:
            needed &= live[dest]
            if not needed:
                continue
            live[dest] &= ~needed
        kept.append(word)
        # Dot products always consume every component. RCP and RSQ are scalar.
        # Keep the inputs of every lane that the surviving instruction
        # executes, even when only a subset of its results are consumed.
        lanes = {1: 14, 2: 15, 14: 8, 15: 8}.get(op, desc & 15)
        for reg, shift in zip(src, (5, 14, 23)):
            if op == 3:              # DPH takes 1 as the first one's w
                lanes = 14 if shift == 5 else 15
            if 16 <= reg < 32:
                for lane in range(4):
                    if lanes & (8 >> lane):
                        live[reg] |= 8 >> ((desc >> (shift + 6 - 2 * lane)) & 3)
    if any(live):
        raise ValueError('read of an uninitialized temporary')
    return kept[::-1]


def specialized(shader, paths):
    code, descs, programs = pica.load(shader)
    scene = programs[0]
    if scene['outputs'] != [0, 1, 2, 3, 4]:
        raise ValueError('Expected position, color and three texture outputs')
    combined = list(code)
    cases = []
    for mask, name in paths.items():
        start = len(combined)
        path = list(selected(code, scene['entry'], scene['end'], mask))
        if not path or path[-1] >> 26 != pica.END or any(w >> 26 == pica.END for w in path[:-1]):
            raise ValueError(f'{name}: expected one final END')
        if mask == LAMP_PATH:
            path = in_lengths(path)
        path = compact(path, descs, mask >> 16, mask == LAMP_PATH)
        combined.extend(path)
        explorer = pica.Explorer(combined, descs, dict(scene, entry=start, end=len(combined)))
        if explorer.run() != len(path) or explorer.findings:
            raise ValueError(f'{name}: invalid program: {explorer.findings}')
        cases.append(f'    case 0x{mask:04x}: return 0x7fff0000u | {start}; // {name}, {len(path)} instructions')
    if len(combined) > CAPACITY:
        raise ValueError(f'vertex program: {len(combined)} instructions, room for {CAPACITY}')
    return code, combined, cases


def generate(shader, output):
    lines = ['// Generated by tools/hd/scene_paths.py', '#ifdef __cplusplus']
    tables = []
    for suffix, paths in [('', PATHS), ('HD', HD_PATHS), ('Lamps', LAMP_PATHS)]:
        code, combined, cases = specialized(shader, paths)
        lines += [f'inline u32 sceneEntry{suffix}(u32 flags, u32 units, u32 fallback) {{',
                  '    switch (flags | ((units & 7u) << 16)) {', *cases,
                  '    default: return fallback;', '    }', '}']
        tables.append((suffix, combined))
    lines += ['#else', f'enum {{ originalWords = {len(code)} }};']
    for suffix, combined in tables:
        lines.append(f'static u32 vertexCode{suffix}[] = {{')
        for i in range(0, len(combined), 6):
            lines.append('    ' + ', '.join(f'0x{w:08x}' for w in combined[i:i+6]) + ',')
        lines.append('};')
    lines.append('#endif')
    Path(output).write_text('\n'.join(lines) + '\n')


if __name__ == '__main__':
    folder = Path(sys.argv[1])
    binary = folder / 'programs.shbin'
    generate(binary, folder / 'scene_paths.inc')
    data = ','.join(map(str, binary.read_bytes()))
    name = 'citrogxHdVertexPrograms'
    (folder / 'programs.cpp').write_text(
        f'alignas(4) extern const unsigned char {name}[] = {{{data}}};\n'
        f'extern const unsigned int {name}_size = sizeof({name});\n'
    )

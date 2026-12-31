"""Build position-indexed native C code. The port supplies its own decoder."""

import re
from dataclasses import dataclass
from typing import Optional


@dataclass(frozen=True)
class Block:
    """A callback selects a successor by index. No successors means stop.

    A call saves resume before transferring control. A returning block takes
    its next position from the caller's stack. All positions are byte offsets.
    """

    width: int
    callback: str
    targets: tuple[int, ...] = ()
    resume: Optional[int] = None
    returning: bool = False


def _symbol(value):
    if not isinstance(value, str) or not re.fullmatch(r"[a-zA-Z_][a-zA-Z_0-9]*", value):
        raise ValueError(f"expected a C identifier, got {value!r}")
    return value


def _size(size):
    if type(size) is not int or not 0 < size <= 0xFFFFFFFF:
        raise ValueError("expected a nonempty 32-bit byte range")


def _position(size, pos):
    if type(pos) is not int or not 0 <= pos < size:
        raise ValueError(f"position {pos!r} outside [0, {size})")
    return pos


def relative(size, origin, displacement, stride=1):
    """Resolve a signed displacement in bytes, frames or fixed-size rail records."""
    _size(size)
    if type(origin) is not int or not 0 <= origin <= size:
        raise ValueError("invalid displacement origin")
    if type(displacement) is not int or type(stride) is not int or stride <= 0:
        raise ValueError("expected an integer displacement and positive stride")
    return _position(size, origin + displacement * stride)


def trace(size, roots, decode):
    """Decode each reachable start once, including callbacks' return sites."""
    _size(size)
    pending = [_position(size, pos) for pos in roots]
    if not pending:
        raise ValueError("at least one entry point is required")
    blocks = {}
    while pending:
        pc = pending.pop()
        if pc in blocks:
            continue
        block = decode(pc)
        if not isinstance(block, Block) or type(block.width) is not int or not 0 < block.width <= size - pc:
            raise ValueError(f"invalid block at {pc}")
        _symbol(block.callback)
        if not isinstance(block.targets, tuple):
            raise ValueError(f"targets at {pc} must be a tuple")
        if block.returning and (block.targets or block.resume is not None):
            raise ValueError(f"return at {pc} also specifies a destination")
        if block.resume is not None:
            if not block.targets:
                raise ValueError(f"call at {pc} has no destination")
            pending.append(_position(size, block.resume))
        pending.extend(_position(size, target) for target in block.targets)
        blocks[pc] = block

    end = 0
    for pc in sorted(blocks):
        if pc < end:
            raise ValueError(f"branch or entry at {pc} overlaps another block")
        end = pc + blocks[pc].width
    return blocks


def sparse(name, size, entries, *, max_pages=1 << 20):
    """Emit a CgxGbaFlow from (position, CgxGbaFunction symbol) pairs.

    The default generation budget covers a 32 MiB range. Use local offsets
    and a separate map for each disjoint section.
    """
    _symbol(name)
    _size(size)
    pages = (size + 31) // 32
    if pages > max_pages:
        raise ValueError("page budget exceeded")
    functions = {}
    for pos, callback in entries:
        _position(size, pos)
        if pos in functions:
            raise ValueError(f"duplicate position {pos}")
        functions[pos] = _symbol(callback)

    masks = [0] * pages
    for pos in functions:
        masks[pos >> 5] |= 1 << (pos & 31)
    lines = [f"static const CgxGbaPage {name}Pages[] = {{"]
    first = 0
    for mask in masks:
        lines.append(f"    {{0x{mask:08x}u, {first}u}},")
        first += bin(mask).count("1")
    lines.extend(["};", f"static const CgxGbaFunction {name}Functions[] = {{"])
    lines.extend(f"    {functions[pos]}," for pos in sorted(functions))
    if not functions:
        lines.append("    NULL,")
    lines.extend([
        "};",
        f"static const CgxGbaFlow {name} = {{",
        f"    {size}u, {name}Pages, {pages}u, {name}Functions, {len(functions)}u",
        "};",
    ])
    return "\n".join(lines) + "\n"


def _target(delta):
    if delta == 0:
        return "pc"
    sign = "+" if delta > 0 else "-"
    return f"pc {sign} {abs(delta)}u"


def _function(name, callback, deltas, resume, returning):
    """Lower static edges to direct C expressions. Emit no instruction stream."""
    lines = [
        f"static bool {name}(const CgxGbaFlow* flow, CgxGbaCursor* cursor, void* user) {{",
        "    (void)flow;",
        "    const uint32_t pc = cursor->position;",
        f"    const unsigned choice = {callback}(user, pc);",
    ]
    if len(deltas) > 1:
        lines.append(f"    if (choice >= {len(deltas)}u) {{")
    else:
        lines.append("    if (choice != 0u) {")
    lines.extend(["        return false;", "    }"])
    if returning:
        lines.append("    return cgxGbaFlowReturn(flow, cursor);")
    else:
        if len(deltas) > 1:
            # Unsigned addition is modulo 2^32. trace checked every sum in
            # full precision, including negative displacements and loops.
            values = ", ".join(f"{delta & 0xFFFFFFFF}u" for delta in deltas)
            lines.append(f"    static const uint32_t offsets[] = {{{values}}};")
            entry = "pc + offsets[choice]"
        else:
            entry = _target(deltas[0]) if deltas else "CGX_GBA_FLOW_END"
        if resume is not None:
            lines.append(f"    return cgxGbaFlowCall(flow, cursor, {entry}, {_target(resume)});")
        else:
            lines.extend([f"    cursor->position = {entry};", "    return true;"])
    lines.append("}")
    return "\n".join(lines) + "\n"


def compile_flow(name, size, roots, decode, *, max_pages=1 << 20):
    """Share code between positions with identical callbacks and relative edges."""
    _symbol(name)
    blocks = trace(size, roots, decode)
    functions = {}
    entries = []
    code = []
    for pc, block in sorted(blocks.items()):
        edges = tuple(target - pc for target in block.targets)
        resume = None if block.resume is None else block.resume - pc
        key = (block.callback, edges, resume, block.returning)
        if key not in functions:
            symbol = f"{name}Block{len(functions)}"
            functions[key] = symbol
            code.append(_function(symbol, *key))
        entries.append((pc, functions[key]))
    code.append(sparse(name, size, entries, max_pages=max_pages))
    return "\n".join(code)

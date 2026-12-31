"""Offline control-flow analysis for Nintendo DS sequence event streams.

Pass only an event region and its entry offsets. The caller supplies container
handling, native code emission, and any runtime state. The results contain
operation classes, widths and offsets. They contain no event payloads.
"""

from dataclasses import dataclass
from heapq import heapify, heappop, heappush


_TRANSFER = frozenset((0x94, 0x95, 0xA2, 0xFC, 0xFD, 0xFF))
_VARIABLE = frozenset((*range(0xB0, 0xB7), *range(0xB8, 0xBE)))
_OVERRIDABLE = frozenset((
    0x80, 0x81, 0xC0, 0xC1, 0xC2, 0xC3, 0xC4, 0xCA, 0xCB, 0xCF,
    0xD0, 0xD1, 0xD2, 0xD3, 0xD4, 0xD5, 0xE0, 0xE3,
))
_STACK_DEPTH = 3


@dataclass(frozen=True)
class Instruction:
    """Operation class, byte offset after the event and optional branch target."""

    operation: tuple
    end: int
    target: int = -1


@dataclass(frozen=True)
class Analysis:
    """Immutable directory for a native block emitter.

    blocks holds (offset, shape) pairs sorted by byte offset. Each operation
    in a shape has the form (opcode,) or (modifier, opcode). A modifier is a
    prefix or, for a conditional, the byte width of the whole skipped event.
    entries holds (requested offset, first block, program operand offsets).
    A dynamic selection makes the last field None. required_bytes is the
    smallest prefix of the input that contains all reachable instructions.
    """

    blocks: tuple
    entries: tuple
    required_bytes: int


def _byte(data, at):
    if not 0 <= at < len(data):
        raise ValueError(f"Offset {at} outside the sequence")
    return data[at]


def scan(data, start):
    """Find one event boundary. An operand override belongs to its event."""
    op = _byte(data, start)
    pos = start + 1
    target = -1
    # All low-byte payloads share one native operation. Retain only the
    # layout class, even when an override changes the operand width.
    operation = (0 if op < 0x80 else op,)
    if op in (0xA0, 0xA1):
        inner = _byte(data, pos)
        extra = inner < 0x80 or inner in _VARIABLE
        if not extra and inner not in _OVERRIDABLE:
            raise ValueError(f"Unsupported operand override at offset {start}")
        operation = (op, 0 if inner < 0x80 else inner)
        pos += 1 + int(extra) + (4 if op == 0xA0 else 1)
    elif op <= 0x81:
        pos += int(op < 0x80)
        for _ in range(4):
            byte = _byte(data, pos)
            pos += 1
            if byte < 128:
                break
        else:
            raise ValueError(f"Overlong variable operand at offset {start}")
    elif op in (0x93, 0x94, 0x95):
        pos += int(op == 0x93)
        target = int.from_bytes(data[pos:pos + 3], "little")
        pos += 3
    elif op in _VARIABLE:
        pos += 3
    elif 0xC0 <= op <= 0xD7:
        pos += 1
    elif op in (0xE0, 0xE1, 0xE3, 0xFE):
        pos += 2
    elif op not in _TRANSFER:
        raise ValueError(f"Unsupported operation at offset {start}")
    if pos > len(data):
        raise ValueError(f"Truncated operand at offset {start}")
    return Instruction(operation, pos, target)


def _first(data, entry):
    # The initial track mask is consumed by the caller before a track starts.
    return entry + 3 if _byte(data, entry) == 0xFE else entry


def graph(data, entries, *, state_limit=1_000_000):
    """Return reachable instructions, block starts and per-entry program offsets.

    Explore both edges of loops and conditions. A call and a loop share the
    same three slots, but only a matching return can pop a slot. Count each
    (entry, offset, stack) once and reject input beyond the supplied budget.
    """
    code, starts, programs = {}, set(), {}
    for entry in entries:
        if entry in programs:
            continue
        first = _first(data, entry)
        pending = [(first, ())]
        starts.add(first)
        seen, patches = set(), set()
        dynamic = False
        while pending:
            pc, stack = pending.pop()
            if (pc, stack) in seen:
                continue
            if state_limit <= 0:
                raise ValueError("Sequence analysis exceeded its state limit")
            state_limit -= 1
            seen.add((pc, stack))
            if pc not in code:
                code[pc] = scan(data, pc)
            ins = code[pc]
            op = ins.operation[-1]
            nxt = ins.end
            if op == 0x81:
                if len(ins.operation) == 1:
                    patches.add(pc + 1)
                else:
                    dynamic = True
            elif op == 0xFF:
                continue
            elif op == 0x93:
                starts.add(ins.target)
                pending.append((ins.target, ()))
            elif op == 0x94:
                nxt = ins.target
            elif op == 0x95 and len(stack) < _STACK_DEPTH:
                stack += (("call", nxt),)
                nxt = ins.target
            elif op == 0xFD and stack and stack[-1][0] == "call":
                nxt, stack = stack[-1][1], stack[:-1]
            elif op == 0xD4 and len(stack) < _STACK_DEPTH:
                stack += (("loop", nxt),)
            elif op == 0xFC and stack and stack[-1][0] == "loop":
                starts.add(stack[-1][1])
                pending.append((stack[-1][1], stack))
                stack = stack[:-1]
            elif op == 0xA2:
                skipped = scan(data, nxt).end
                starts.add(skipped)
                pending.append((skipped, stack))
            if op in _TRANSFER:
                starts.add(nxt)
            pending.append((nxt, stack))
        programs[entry] = None if dynamic else tuple(sorted(patches))
    if not code:
        raise ValueError("At least one sequence entry is required")
    return code, starts, programs


def blocks(code, starts, *, chunk=6):
    """Yield sorted native block shapes without changing the supplied graph."""
    if chunk < 1:
        raise ValueError("A block must contain at least one operation")
    boundaries = set(starts)
    pending = list(boundaries)
    heapify(pending)
    while pending:
        pc = heappop(pending)
        shape = []
        cursor = pc
        for _ in range(chunk):
            ins = code[cursor]
            cursor = ins.end
            shape.append(ins.operation)
            if ins.operation[-1] in _TRANSFER or cursor in boundaries:
                break
        else:
            boundaries.add(cursor)
            heappush(pending, cursor)
        yield pc, tuple(shape)


def analyze(data, entries=(0,), *, chunk=6, state_limit=1_000_000):
    """Resolve all reachable block starts and conditional skip widths offline."""
    code, starts, programs = graph(data, entries, state_limit=state_limit)
    required = max(ins.end for ins in code.values())
    for pc, ins in code.items():
        if ins.operation == (0xA2,):
            width = code[ins.end].end - ins.end
            code[pc] = Instruction((width, 0xA2), ins.end)
    directory = tuple((entry, _first(data, entry), programs[entry]) for entry in sorted(programs))
    return Analysis(tuple(blocks(code, starts, chunk=chunk)), directory, required)

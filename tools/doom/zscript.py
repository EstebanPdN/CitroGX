"""Generate native ZScript and DECORATE control flow for a fixed GZDoom build.

Use a trusted engine source checkout. Its C++ operation bodies are read during
generation and its license applies to the generated include. A manifest is one
JSON object per line with a function name and a list of unsigned VM words.
The include supplies methods and a table for the port's native script binder.
Only the control flow is shared. The port supplies the target's operand fields,
registers, and constant pools.
"""

import json
import re
from collections import Counter
from pathlib import Path
from typing import Optional

CALLS = {"CALL", "CALL_K"}
TESTS = {"TEST", "TESTN"}
RETURNS = {"RET", "RETI"}
CONTROLS = CALLS | {"JMP"}
MAX_RETURNS = 8


def _unique(items):
    data = {}
    for key, value in items:
        if key in data:
            raise ValueError(f"duplicate key {key!r}")
        data[key] = value
    return data


def _source(engine):
    vm = engine / "src/common/scripting/vm"
    names = []
    for line in (vm / "vmops.h").read_text(encoding="utf-8").splitlines():
        if re.match(r"^\s*xx\b", line):
            match = re.match(r"^\s*xx\s*\(\s*([A-Z][A-Z0-9_]*)\s*,.+\)", line)
            if not match or match[1] in names:
                raise ValueError(f"invalid or duplicate opcode declaration: {line}")
            names.append(match[1])
    if not 1 <= len(names) <= 256:
        raise ValueError("invalid opcode table size")

    source = (vm / "vmexec.h").read_text(encoding="utf-8")
    # Use only the handler list. NOP is the final handler in this VM format.
    boundary = re.search(r"^[ \t]*OP\(NOP\)\s*:", source, re.M)
    if not boundary:
        raise ValueError("missing OP(NOP) boundary in vmexec.h")
    source = re.sub(r"^#if 0\n.*?^#endif\n", "", source[: boundary.start()], flags=re.M | re.S)
    parts = re.split(r"^\s*OP\((\w+)\)\s*:", source, flags=re.M)
    handlers, tails = {}, {}
    for name, body in zip(parts[1::2], parts[2::2]):
        if name in handlers:
            raise ValueError(f"duplicate handler {name}")
        handlers[name] = body
        for label in re.finditer(r"^\s*(Do_\w+):", body, re.M):
            if label[1] in tails:
                raise ValueError(f"duplicate shared handler {label[1]}")
            tails[label[1]] = body[label.end() :]

    def expand(match):
        label = match[1]
        if label not in tails:
            raise ValueError(f"missing shared handler {label}")
        return tails[label]

    comparisons = set()
    for name, body in handlers.items():
        body = re.sub(r"goto\s+(Do_\w+);", expand, body)
        handlers[name] = re.sub(r"Do_\w+:", "", body)
        if name == "CMPS" or re.search(r"\bCMPJMP\s*\(", _active(body)):
            comparisons.add(name)
    return names, handlers, comparisons


def _active(body):
    return re.sub(r"//[^\n]*|/\*.*?\*/", "", body, flags=re.S)


def _operation(name, handlers):
    if name not in handlers or name in {"IJMP", "TRY", "UNTRY", "CATCH"}:
        raise ValueError(f"unsupported opcode {name}")
    body = handlers[name]
    if name in CALLS:
        body = body.replace("pc += C;", "")
    if name == "CMPS":
        body = body.replace("pc += 1 + JMPOFS(pc+1);", "return true;")
        body = body.replace("pc += 1;", "return false;")
        if "return true;" not in body or "return false;" not in body:
            raise ValueError("unrecognized CMPS branches")
    if name in TESTS:
        if body.count("pc++;") != 1:
            raise ValueError(f"unrecognized branch in {name}")
        body = body.replace("pc++;", "return true;")

    # Reject new or unsupported forms of instruction dispatch. The return
    # descriptors immediately following CALL are data, not a control transfer.
    active = _active(body)
    if name in CALLS:
        active = active.replace("pc+1, C);", "descriptors, C);")
    if name == "CMPS":
        active = active.replace("assert(pc[1].op == OP_JMP);", "")
    if not re.search(r"\bNEXTOP;[}\s]*$", active) or active.count("{") != active.count("}"):
        raise ValueError(f"missing final NEXTOP in {name}")
    if re.search(r"\b(pc|goto|NEXTOP|JMPOFS|OP|continue|ops|VMExec|ExecScriptFunc)\b",
                 active.replace("NEXTOP;", "")):
        raise ValueError(f"unlowered control flow in {name}")
    body = body.replace("NEXTOP;", "return -1;" if name in RETURNS else "return 0;")
    method = f"""__attribute__((noinline)) int do_{name}(unsigned index) {{
        const VMOP *pc = code + index;
        current = index;
        int a = A, b, c;
        void *ptr;
        double fb, fc;
        const double *fbp, *fcp;
        {body}
    }}"""
    return method


def _destination(index, word):
    distance = word >> 8
    if distance & (1 << 23):
        distance -= 1 << 24
    return index + 1 + distance


def _decode(code, names):
    if not isinstance(code, list) or not code:
        raise ValueError("expected a nonempty instruction list")
    ops = []
    for i, word in enumerate(code):
        if type(word) is not int or not 0 <= word <= 0xFFFFFFFF:
            raise ValueError(f"invalid 32-bit instruction at {i}")
        if (word & 255) >= len(names):
            raise ValueError(f"unknown opcode {word & 255} at {i}")
        ops.append(names[word & 255])

    remaining = 0
    for i, (op, word) in enumerate(zip(ops, code)):
        if remaining:
            if op != "RESULT":
                raise ValueError(f"missing RESULT at {i}")
            # The descriptor contains the register type in B and destination in C.
            if (word >> 8 & 255) or (word >> 16 & 255) not in (0, 1, 2, 3, 9, 17):
                raise ValueError(f"invalid RESULT descriptor at {i}")
            remaining -= 1
        elif op == "RESULT":
            raise ValueError(f"orphan RESULT at {i}")
        elif op in CALLS:
            remaining = word >> 24
            if remaining > MAX_RETURNS:
                raise ValueError(f"too many results at {i}")
        elif op == "JMP" or op in TESTS:
            dest = _destination(i, word) if op == "JMP" else i + 2
            if not 0 <= dest < len(code) or ops[dest] == "RESULT":
                raise ValueError(f"invalid jump target {dest} at {i}")
    if remaining:
        raise ValueError("missing RESULT at end of function")
    return ops


def _relocate(code, ops, names, edits, compare):
    """Apply target instruction-selection changes while preserving branch destinations."""
    if not isinstance(edits, dict) or not edits:
        raise ValueError("expected nonempty ARM layout rules")
    changes, occupied = {}, set()
    for rule, starts in edits.items():
        if rule.count("->") != 1 or not isinstance(starts, list) or not starts:
            raise ValueError(f"malformed ARM layout rule {rule!r}")
        old, new = [part.split() for part in rule.split("->")]
        if not old or not new or old == new:
            raise ValueError(f"invalid ARM replacement {rule!r}")
        for op in old + new:
            if op not in names:
                raise ValueError(f"unknown layout opcode {op}")
            if op in CONTROLS | TESTS | RETURNS | {"RESULT", "IJMP"}:
                raise ValueError(f"cannot edit control instruction {op}")
        # A comparison can change its addressing mode, but must still
        # consume the same following JMP on both sides of the edit.
        if (old[-1] in compare) != (new[-1] in compare):
            raise ValueError(f"ARM layout changes conditional branch in {rule!r}")
        for start in starts:
            if type(start) is not int or start < 0 or ops[start : start + len(old)] != old:
                raise ValueError(f"ARM layout mismatch at {start}: {rule}")
            span = range(start, start + len(old))
            if occupied.intersection(span):
                raise ValueError(f"overlapping ARM layout edits at {start}")
            occupied.update(span)
            changes[start] = len(old), [names.index(op) for op in new]

    result, offsets = [], {}
    i = 0
    while i < len(code):
        offsets[i] = len(result)
        if i in changes:
            size, replacement = changes[i]
            result.extend(replacement)
            i += size
        else:
            result.append(code[i])
            i += 1
    for index, op in enumerate(ops):
        if op != "JMP" and op not in TESTS:
            continue
        target = _destination(index, code[index]) if op == "JMP" else index + 2
        if target not in offsets:
            raise ValueError(f"ARM layout removes jump target {target}")
        source = offsets[index]
        delta = offsets[target] - source - 1
        if op in TESTS:
            if delta != 1:
                raise ValueError(f"ARM layout changes the skip distance at {index}")
        elif not -(1 << 23) <= delta < 1 << 23:
            raise ValueError(f"ARM branch out of range at {index}")
        else:
            result[source] = (code[index] & 255) | (delta & 0xFFFFFF) << 8
    return result


def _shape(code, ops):
    # Only JMP displacement and CALL result count affect the generated flow.
    return tuple(
        word if op == "JMP" else word & 0xFF0000FF if op in CALLS else word & 255
        for word, op in zip(code, ops)
    )


def _block(number, code, names, compare):
    ops = [names[word & 255] for word in code]
    labels = set()

    def target(pos):
        if not 0 <= pos < len(ops) or ops[pos] == "RESULT":
            raise ValueError(f"bad jump target {pos} in block {number}")
        labels.add(pos)
        return f"p{pos}"

    lines = []
    for i, op in enumerate(ops):
        call = f"o.do_{op}({i})"
        if op == "JMP":
            line = "goto " + target(_destination(i, code[i])) + ";"
        elif op in compare:
            if i + 1 >= len(ops) or ops[i + 1] != "JMP":
                raise ValueError(f"expected JMP after {op} at {i} in block {number}")
            yes = target(_destination(i + 1, code[i + 1]))
            line = f"if ({call}) {{ goto {yes}; }} goto {target(i + 2)};"
        elif op in TESTS:
            line = f"if ({call}) goto {target(i + 2)};"
        elif op in RETURNS:
            line = f"if (int n = {call}; n >= 0) return n;"
        elif op in ("RESULT", "NOP"):
            line = ";"
        else:
            line = call + ";"
        lines.append(line)
    body = "\n".join((f"p{i}: " if i in labels else "") + line for i, line in enumerate(lines))
    return f"static int block{number}(Context &o) {{\n{body}\nreturn 0;\n}}"


def generate(engine: Path, manifest: Path, output: Path, layout: Optional[Path] = None) -> dict:
    """Write one include and return coverage for the host and ARM instruction forms."""
    names, handlers, comparisons = _source(engine)
    records, counts, shapes = {}, Counter(), set()
    for line_no, line in enumerate(manifest.read_text(encoding="utf-8").splitlines(), 1):
        try:
            record = json.loads(line, object_pairs_hook=_unique)
            if not isinstance(record, dict) or not isinstance(record.get("name"), str):
                raise ValueError("expected a function name")
            name = record["name"]
            if not name or name in records:
                raise ValueError(f"empty or duplicate function name {name!r}")
            code = record.get("code")
            ops = _decode(code, names)
            records[name] = code, ops
            counts.update(ops)
            shapes.add(_shape(code, ops))
        except ValueError as error:
            raise ValueError(f"manifest line {line_no}: {error}") from error

    layouts = {} if layout is None else json.loads(
        layout.read_text(encoding="utf-8"), object_pairs_hook=_unique
    )
    if not isinstance(layouts, dict):
        raise ValueError("expected a map of function names to ARM layouts")
    for name, edits in layouts.items():
        if name not in records:
            raise ValueError(f"unknown ARM layout function {name}")
        code, ops = records[name]
        arm = _relocate(code, ops, names, edits, comparisons)
        shapes.add(_shape(arm, _decode(arm, names)))
    if not 1 <= len(shapes) <= 32767:
        raise ValueError("invalid native body count")

    used = sorted({names[word & 255] for code in shapes for word in code})
    methods = [_operation(name, handlers) for name in used if name not in {"JMP", "RESULT", "NOP"}]

    rows, blocks, opcodes, controls = [], [], [], []
    for i, code in enumerate(sorted(shapes, key=lambda s: (len(s), s))):
        rows.append(f"{{{len(code)},{len(opcodes)},{len(controls)},block{i}}},")
        opcodes.extend(word & 255 for word in code)
        controls.extend(word >> 8 for word in code if names[word & 255] in CONTROLS)
        blocks.append(_block(i, code, names, comparisons))
    result = [
        "// Generated from vmexec.h. See that file for the license and copyright.",
        "#ifdef LOD_ZS_METHODS",
        *methods,
        "#else",
        *blocks,
        "static const unsigned char opcodes[] = {" + ",".join(map(str, opcodes)) + "};",
        "static const unsigned controls[] = {" + ",".join(map(str, controls or [0])) + "};",
        "static const Entry entries[] = {",
        *rows,
        "};",
        "#endif",
        "",
    ]
    output.parent.mkdir(parents=True, exist_ok=True)
    output.write_text("\n".join(result), encoding="utf-8")
    return {
        "functions": len(records),
        "instructions": sum(counts.values()),
        "shapes": len(shapes),
        "arm_layouts": len(layouts),
        "operations": used,
        "operation_counts": {name: counts[name] for name in used},
    }

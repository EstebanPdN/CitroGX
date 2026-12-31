"""Compile compact ACSe objects into the native include used by the 3DS port.

Supply a trusted external GZDoom tree and a PK3. The generated file contains
private module bytes and engine operations. Keep it in the local build tree.
The public tool contains neither. Unknown encodings fail at generation time.
"""

import re
import struct
import zipfile
from collections import Counter
from pathlib import Path


# Each entry gives the inline operand format and the stack inputs and outputs.
# The engine numbers the opcodes. Do not infer the width of a new operation.
OPS = {}


def _ops(names, fmt="", pops=0, pushes=0):
    for name in names.split():
        OPS[name] = (struct.Struct("<" + fmt), pops, pushes)


_ops("NOP BEGINPRINT MOREHUDMESSAGE TERMINATE")
_ops("ADD ANDLOGICAL CHECKACTORFLOORTEXTURE EQ GT LT NE ORLOGICAL", "", 2, 1)
_ops("CHANGEFLOOR CHANGESKY SETLINEBLOCKING TAKEINVENTORY", "", 2)
_ops("CHECKINVENTORY GETACTORX GETACTORY GETACTORZ NEGATELOGICAL TAGSTRING UNARYMINUS", "", 1, 1)
_ops("DELAY DROP PRINTNUMBER PRINTSTRING SETFONT", "", 1)
_ops("ENDHUDMESSAGEBOLD", "", 6)
_ops("GETSECTORFLOORZ", "", 3, 1)
_ops("PLAYERNUMBER SAVESTRING", "", 0, 1)
_ops("SETACTORPOSITION", "", 5, 1)
_ops("SETLINETEXTURE", "", 4)
_ops("SETMUSIC", "", 3)
_ops("ASSIGNGLOBALVAR ASSIGNMAPVAR ASSIGNSCRIPTVAR LSPEC1", "B", 1)
_ops("ASSIGNMAPARRAY ASSIGNSCRIPTARRAY LSPEC2", "B", 2)
_ops("LSPEC3", "B", 3)
_ops("PUSHGLOBALVAR PUSHMAPVAR PUSHSCRIPTVAR PUSHBYTE", "B", 0, 1)
_ops("PUSHMAPARRAY PUSHSCRIPTARRAY", "B", 1, 1)
_ops("PUSH2BYTES", "BB", 0, 2)
_ops("PUSH3BYTES", "BBB", 0, 3)
_ops("PUSH4BYTES", "BBBB", 0, 4)
_ops("PUSHNUMBER", "i", 0, 1)
_ops("CALLFUNC", "Bh", None, 1)  # operand 0 gives the argument count
_ops("GOTO", "I")
_ops("IFGOTO IFNOTGOTO", "I", 1)

BRANCHES = {"GOTO", "IFGOTO", "IFNOTGOTO"}
IMMEDIATES = {"PUSHNUMBER", "PUSHBYTE", "PUSH2BYTES", "PUSH3BYTES", "PUSH4BYTES"}


def _objects(archive):
    seen = set()
    for info in sorted(archive.infolist(), key=lambda item: item.filename):
        name = info.filename
        path = name.replace("\\", "/").lower()
        library = path.startswith("acs/") and path.endswith(".o")
        level = path.startswith("maps/") and path.endswith(".wad")
        if not (library or level):
            continue
        if path in seen:
            raise ValueError(f"duplicate module path {name}")
        seen.add(path)
        data = archive.read(info)
        if library:
            yield name, data
            continue

        if len(data) < 12 or data[:4] not in (b"PWAD", b"IWAD"):
            raise ValueError(f"{name}: invalid WAD header")
        count, directory = struct.unpack_from("<II", data, 4)
        if directory < 12 or directory + 16 * count > len(data):
            raise ValueError(f"{name}: invalid WAD directory")
        for index in range(count):
            off, size, lump = struct.unpack_from("<II8s", data, directory + index * 16)
            if size and (off < 12 or off + size > len(data)):
                raise ValueError(f"{name}: invalid WAD lump {index}")
            if lump.upper() == b"BEHAVIOR":
                yield name, data[off : off + size]


def _header(data):
    if len(data) < 32 or data[:4] != b"ACS\0":
        raise ValueError("expected a compact ACSe object")
    directory, = struct.unpack_from("<I", data, 4)
    if not 24 <= directory <= len(data) or data[directory - 4 : directory] != b"ACSe":
        raise ValueError("invalid ACSe directory or signature")
    end = directory - 8
    limit, = struct.unpack_from("<I", data, end)
    if not 8 <= limit <= end:
        raise ValueError("invalid code range")
    entries = set()
    found_scripts = False
    pos = limit
    while pos < end:
        if end - pos < 8:
            raise ValueError("truncated chunk header")
        tag, size = struct.unpack_from("<4sI", data, pos)
        pos += 8
        if pos + size > end:
            raise ValueError("truncated chunk")
        if tag == b"SPTR":
            if found_scripts:
                raise ValueError("duplicate SPTR chunk")
            found_scripts = True
            if size % 8:
                raise ValueError("incomplete SPTR record")
            for _, _, _, offset in struct.iter_unpack("<hBBI", data[pos : pos + size]):
                entries.add(offset)
        if tag == b"FUNC" and size:
            raise ValueError("unsupported ACS function table")
        pos += size
    if not entries and limit != 8:
        raise ValueError("code without a script entry")
    return limit, entries


def _decode(data, opcodes):
    limit, entries = _header(data)
    code = {}
    pos = 8
    while pos < limit:
        start = pos
        number = data[pos]
        pos += 1
        if number >= 240:
            if pos == limit:
                raise ValueError(f"truncated extended opcode at {start}")
            number = 240 + (number - 240) * 256 + data[pos]
            pos += 1
        if number >= len(opcodes):
            raise ValueError(f"unknown opcode {number} at {start}")
        op = opcodes[number]
        if op not in OPS:
            raise ValueError(f"unsupported operation {op} at {start}")
        fmt = OPS[op][0]
        if pos + fmt.size > limit:
            raise ValueError(f"truncated operands for {op} at {start}")
        operands = fmt.unpack_from(data, pos)
        # Bounds from the supported engine's p_acs.h. Array operands also
        # select their storage through a map variable.
        if op.endswith(("MAPARRAY", "MAPVAR")) and operands[0] >= 128:
            raise ValueError(f"invalid map variable at {start}")
        if op.endswith("GLOBALVAR") and operands[0] >= 64:
            raise ValueError(f"invalid global variable at {start}")
        pos += fmt.size
        code[start] = op, operands, pos

    # Verify both branch paths. A jump must land on an instruction, and
    # each merge must have the same stack depth on all incoming paths.
    depths = {}
    pending = [(entry, 0) for entry in entries]
    while pending:
        offset, depth = pending.pop()
        if offset not in code:
            raise ValueError(f"invalid target {offset}")
        if offset in depths:
            if depths[offset] != depth:
                raise ValueError(f"inconsistent stack depth at {offset}")
            continue
        depths[offset] = depth
        op, args, after = code[offset]
        _, pops, pushes = OPS[op]
        if pops is None:
            pops = args[0]
        if depth < pops:
            raise ValueError(f"stack underflow at {offset} ({op})")
        depth += pushes - pops
        if depth > 4096:
            raise ValueError(f"stack overflow at {offset}")
        if op in BRANCHES:
            pending.append((args[0], depth))
        if op not in ("GOTO", "TERMINATE"):
            pending.append((after, depth))
        if op == "DELAY":
            # A new RunScript invocation starts with an empty operand stack.
            entries.add(after)
            pending.append((after, 0))
        elif op.startswith("LSPEC") and not depth:
            # A line special can suspend the script that runs it. ACS_Execute
            # then continues after the special with an empty operand stack.
            entries.add(after)
    return entries, {p: code[p] for p in sorted(depths)}


# Preserve literal text in emitted code and ignore comments, strings and
# character literals when locating C++ switch labels and braces.
_LEX = re.compile(r"""("(?:\\.|[^"\\])*"|'(?:\\.|[^'\\])*')|//[^\n]*|/\*.*?\*/""", re.S)


def _engine(path):
    if path.is_dir():
        path = path / "src/playsim/p_acs.cpp"
    source = _LEX.sub(lambda m: m[1] or "", path.read_text(encoding="utf-8"))
    masked = _LEX.sub(lambda m: " " * len(m[0]), source)
    table = re.search(r"\benum\s*(?:\w+\s*)?\{([^{}]*?)\bPCODE_COMMAND_COUNT\b", masked)
    if not table:
        raise ValueError("missing ACS opcode enumeration")
    fields = [item.strip() for item in table[1].split(",")]
    if fields[-1] == "":
        fields.pop()
    if (not fields or len(set(fields)) != len(fields)
            or any(not re.fullmatch(r"PCD_\w+", item) for item in fields)):
        raise ValueError("expected sequential ACS opcode enumeration")
    opcodes = [field[4:] for field in fields]
    run = re.search(r"\bint\s+DLevelScript::RunScript\s*\(\s*\)\s*\{", masked)
    switch = re.compile(r"\bswitch\s*\(\s*pcd\s*\)\s*\{").search(masked, run.end()) if run else None
    if not switch:
        raise ValueError("missing DLevelScript::RunScript opcode switch")

    cases = {}
    labels = []
    start = switch.end()
    depth = 1
    tokens = re.compile(r"[{}]|\bcase\s+PCD_(\w+)\s*:|\bdefault\s*:")
    for token in tokens.finditer(masked, start):
        if token[0] == "{":
            depth += 1
            continue
        if token[0] == "}":
            depth -= 1
            if depth:
                continue
        if depth > 1:
            continue
        body = source[start : token.start()].strip()
        if body:
            for label in labels:
                if label in cases:
                    raise ValueError(f"duplicate engine case {label}")
                cases[label] = body
            labels.clear()
        if not depth:
            return opcodes, cases
        if token[1]:
            labels.append(token[1])
        else:
            labels.clear()
        start = token.end()
    raise ValueError("unterminated ACS opcode switch")


def _lower(op, args, cases):
    if op in IMMEDIATES:
        return " ".join(f"PushToStack({value});" for value in args)
    # A case may put its terminal break just inside an enclosing block.
    body = cases.get(op, "")
    final = re.search(r"\bbreak\s*;(\s*\})?$", body)
    if not final:
        raise ValueError(f"missing engine case or terminal break for {op}")
    body = body[:final.start()].rstrip() + (final[1] or "")
    if re.search(r"\b(pc|goto|continue|return|NEXTWORD)\b|case\s+PCD_", body):
        raise ValueError(f"cannot lower {op} without a runtime instruction stream")
    body = re.sub(r"\bpcd\b", "PCD_" + op, body)
    reads = re.findall(r"\bNEXT(?:BYTE|SHORT)\b", body)
    expected = {"<B": ["NEXTBYTE"], "<Bh": ["NEXTBYTE", "NEXTSHORT"]}
    if reads != expected.get(OPS[op][0].format, []):
        raise ValueError(f"unexpected operand reads for {op}")
    values = iter(args)
    return re.sub(r"\bNEXT(?:BYTE|SHORT)\b", lambda _: str(next(values)), body)


def _module(index, entries, code, cases):
    def label(offset):
        return f"acs_{index}_{offset}"

    lines = [f"case {index}: {{", "switch (activeBehavior->PC2Ofs(pc)) {"]
    for offset in sorted(entries):
        lines.append(f"case {offset}: goto {label(offset)};")
    lines += ["default: break;", "}", "break;"]
    targets = entries | {args[0] for op, args, _ in code.values() if op in BRANCHES}
    for offset, (op, args, after) in code.items():
        if offset in targets:
            lines.append(label(offset) + ":")
        lines.append("if (++runaway > 2000000) goto acs_native_runaway;")
        if op == "GOTO":
            lines.append(f"goto {label(args[0])};")
        elif op in ("IFNOTGOTO", "IFGOTO"):
            condition = "!" if op == "IFNOTGOTO" else ""
            lines.append(f"if ({condition}Stack[--sp]) goto {label(args[0])};")
        else:
            lines.append("{\n" + _lower(op, args, cases) + "\n}")
            if op == "TERMINATE":
                lines.append("goto acs_native_done;")
            else:
                lines.append("if (state != SCRIPT_Running) { pc = activeBehavior->Ofs2PC("
                             + str(after) + "); goto acs_native_done; }")
    lines.append("}")
    return "\n".join(lines)


def generate(engine: Path, pk3: Path, output: Path) -> dict:
    """Write one private C++ include and return JSON-compatible coverage.

    The caller supplies a source root or p_acs.cpp. Use LOD3DS_ACS_MATCH for
    the byte matcher, then include again in the native RunScript switch.
    """
    opcodes, cases = _engine(Path(engine))
    modules, matches, counts = [], [], []
    coverage = Counter()
    try:
        with zipfile.ZipFile(pk3) as archive:
            for name, data in _objects(archive):
                try:
                    entries, code = _decode(data, opcodes)
                    if not code:  # A map may only import libraries.
                        continue
                    index = len(modules) + 1
                    modules.append(_module(index, entries, code, cases))
                except ValueError as error:
                    raise ValueError(f"{name}: {error}") from error
                coverage.update(op for op, _, _ in code.values())
                counts.append({"name": name, "entries": len(entries), "instructions": len(code)})
                raw = ",".join(map(str, data))
                matches.append(f"if (length == {len(data)}) {{\n"
                               f"static const uint8_t expected[] = {{{raw}}};\n"
                               f"if (!memcmp(bytes, expected, sizeof(expected))) return {index};\n}}")
    except (zipfile.BadZipFile, NotImplementedError, RuntimeError) as error:
        raise ValueError(f"invalid PK3: {error}") from error
    if not modules:
        raise ValueError("no executable ACS modules found")
    # Retain the port's existing generated-file header for byte comparisons.
    result = ["// Generated by compile-acs.py. Build output only.",
              "#ifdef LOD3DS_ACS_MATCH", *matches, "#else", *modules, "#endif", ""]
    output = Path(output)
    output.parent.mkdir(parents=True, exist_ok=True)
    output.write_bytes("\n".join(result).encode("utf-8"))
    return {
        "modules": len(modules),
        "entries": sum(item["entries"] for item in counts),
        "instructions": sum(coverage.values()),
        "operations": sorted(coverage),
        "operation_counts": dict(sorted(coverage.items())),
        "supported": sorted(OPS),
        "module_counts": counts,
    }

#!/usr/bin/env python3
"""Generate C++ functions from Lua 5.0 prototype shapes. See docs/lua50-aot.md."""

import argparse
import json
from pathlib import Path

# Lua 5.0, six-bit opcode. The numeric order is part of the input contract.
OPCODES = tuple("OP_" + name for name in (
    "MOVE LOADK LOADBOOL LOADNIL GETUPVAL GETGLOBAL GETTABLE SETGLOBAL SETUPVAL "
    "SETTABLE NEWTABLE SELF ADD SUB MUL DIV POW UNM NOT CONCAT JMP EQ LT LE TEST "
    "CALL TAILCALL RETURN FORLOOP TFORLOOP TFORPREP SETLIST SETLISTO CLOSE CLOSURE"
).split())
REGISTER_LIMIT = 250
FORMAT = "lua50-shapes-v1"


def fingerprint(words):
    """Search key only. Match the metadata and every word before running a body."""
    value = 0
    for word in words:
        value = (value * 33 + word) & 0xffffffff
    return value


def op(word):
    code = word & 63
    if code >= len(OPCODES):
        raise ValueError(f"Unknown opcode {code}")
    return OPCODES[code][3:]


def jump(pos, word):
    return pos + 1 + ((word >> 6) & 262143) - 131071


def validate(source):
    """Return a validated, hashable prototype shape. The input must come from a trusted parser."""
    if not isinstance(source, (tuple, list)) or len(source) < 8:
        raise ValueError("Expected a prototype with seven fields and at least one instruction")
    if any(type(v) is not int or v < 0 or v > 0xffffffff for v in source):
        raise ValueError("Shape fields must be unsigned 32-bit integers")
    nups, params, vararg, stack, nk, children, length, *words = source
    if nups > 32 or length != len(words) or length > 0x7fffffff:
        raise ValueError("Invalid upvalue or instruction count")
    if not 1 <= stack <= REGISTER_LIMIT or params + vararg > stack or vararg > 1:
        raise ValueError("Invalid stack or parameter count")
    if max(nk, children) > 65535:
        raise ValueError("Constant or child count exceeds the entry format")

    def register(r):
        if r >= stack:
            raise ValueError(f"Register {r} exceeds the stack at pc {pos}")

    def register_or_constant(r):
        if r < REGISTER_LIMIT:
            register(r)
        elif r - REGISTER_LIMIT >= nk:
            raise ValueError(f"Missing constant at pc {pos}")

    for pos, word in enumerate(words):
        name = op(word)
        a, b, c = word >> 24, (word >> 15) & 511, (word >> 6) & 511
        bx = (word >> 6) & 262143
        if name in ("LT", "LE", "EQ"):
            if a > 1:
                raise ValueError(f"Invalid comparison at pc {pos}")
            register_or_constant(b)
            register_or_constant(c)
        elif name != "JMP":
            register(a)
        if name in ("MOVE", "LOADNIL", "GETTABLE", "TEST", "UNM", "NOT", "SELF", "CONCAT"):
            register(b)
        if name in ("LOADK", "GETGLOBAL", "SETGLOBAL", "CLOSURE"):
            if bx >= (children if name == "CLOSURE" else nk):
                raise ValueError(f"Invalid pool index for {name} at pc {pos}")
        if name in ("SETTABLE", "ADD", "SUB", "MUL", "DIV", "POW"):
            register_or_constant(b)
            register_or_constant(c)
        if name in ("GETTABLE", "SELF"):
            register_or_constant(c)
        if name == "SELF":
            register(a + 1)
        if name in ("GETUPVAL", "SETUPVAL") and b >= nups:
            raise ValueError(f"Missing upvalue at pc {pos}")
        if name == "CONCAT":
            register(c)
            if b >= c:
                raise ValueError(f"CONCAT needs at least two registers at pc {pos}")
        if name in ("TFORPREP", "TFORLOOP"):
            register(a + 2)
        if name == "TFORLOOP":
            # Lua 5.0 puts its call frame above all C+1 result slots.
            register(a + c + 5)
        if name in ("EQ", "LE", "LT", "TEST", "TFORLOOP"):
            if pos + 2 >= length or op(words[pos+1]) != "JMP":
                raise ValueError(f"Missing jump or fall-through after {name} at pc {pos}")
        if name in ("JMP", "FORLOOP", "TFORPREP") and not 0 <= jump(pos, word) < length:
            raise ValueError(f"Invalid jump at pc {pos}")
        if name == "TFORPREP":
            target = words[jump(pos, word)]
            if op(target) != "TFORLOOP" or target >> 24 != a:
                raise ValueError(f"TFORPREP must target its own TFORLOOP at pc {pos}")
        if name == "LOADNIL" and a > b:
            raise ValueError(f"Reversed LOADNIL at pc {pos}")
        if (name == "LOADBOOL" and (b > 1 or c > 1)) or (name == "TEST" and c > 1):
            raise ValueError(f"Invalid boolean at pc {pos}")
        if name in ("CALL", "TAILCALL"):
            if b:
                register(a + b - 1)
            if c > 1:
                register(a + c - 2)
            if c == 0:
                if pos + 1 >= length:
                    raise ValueError(f"Missing open result consumer at pc {pos}")
                consumer = op(words[pos+1])
                open_b = ((words[pos+1] >> 15) & 511) == 0
                if consumer != "SETLISTO" and not (open_b and consumer in ("CALL", "TAILCALL", "RETURN")):
                    raise ValueError(f"Invalid open result consumer at pc {pos}")
        if name == "RETURN" and b > 1:
            register(a + b - 2)
        if name == "FORLOOP":
            register(a + 2)
        if name == "SETLIST":
            register(a + (bx & 31) + 1)
        if name == "SETLISTO":
            if (not pos or op(words[pos-1]) not in ("CALL", "TAILCALL")
                    or (words[pos-1] >> 6) & 511 or words[pos-1] >> 24 <= a):
                raise ValueError(f"SETLISTO needs open call results above the table at pc {pos}")
    if op(words[-1]) != "RETURN":
        raise ValueError("Missing final return")
    return tuple(source)


def _forest(shapes):
    # Resolve each child before deduplication. Body order and child order
    # have different meanings. The input may contain more than one root.
    counts = [[] for _ in shapes]
    parents = []
    for i, shape in enumerate(shapes):
        if parents:
            parent = parents[-1]
            counts[parent].append(shape[0])
            if len(counts[parent]) == shapes[parent][5]:
                parents.pop()
        elif shape[0]:
            raise ValueError(f"Root {i} has no enclosing upvalues")
        if shape[5]:
            parents.append(i)
    if parents:
        raise ValueError("Incomplete preorder tree")
    by_shape = {}
    for shape, children in zip(shapes, counts):
        arity = tuple(children)
        if by_shape.setdefault(shape, arity) != arity:
            raise ValueError("Identical parent words have different capture layouts")
    return by_shape


def _captures(shape, child_upvalues):
    # The words after CLOSURE describe bindings. Never emit them as executable
    # MOVE/GETUPVAL instructions. Preserve the original PCs for continuation IDs.
    if (len(child_upvalues) != shape[5] or
            any(type(n) is not int or not 0 <= n <= 32 for n in child_upvalues)):
        raise ValueError("Invalid child upvalue counts")
    words = shape[7:]
    captures, data = {}, set()
    for pos, word in enumerate(words):
        if pos in data or op(word) != "CLOSURE":
            continue
        count = child_upvalues[(word >> 6) & 262143]
        if pos + count + 1 >= len(words):
            raise ValueError(f"Truncated closure at pc {pos}")
        sources = []
        for pc in range(pos + 1, pos + count + 1):
            kind = op(words[pc])
            if kind not in ("MOVE", "GETUPVAL"):
                raise ValueError(f"Invalid capture at pc {pc}")
            index = (words[pc] >> 15) & 511
            sources.append(index if kind == "MOVE" else -1 - index)
            data.add(pc)
        if sources:
            captures[pos] = sources
    return captures, data


def lower(index, shape, child_upvalues=None):
    """Emit one function. Supply each direct child's capture count in child order."""
    if type(index) is not int or index < 0:
        raise ValueError("Invalid function index")
    shape = validate(shape)
    if child_upvalues is None:
        child_upvalues = (0,) * shape[5]  # original interface for capture-free trees
    return _lower(index, shape, child_upvalues)


def _lower(index, shape, child_upvalues):
    _, _, _, _, _, _, n, *words = shape
    captures, data = _captures(shape, child_upvalues)
    out, labels, resumes = [], set(), set()

    def dest(target):
        if target < 0 or target >= n or target in data:
            raise ValueError(f"Invalid branch in shape {index} at pc {pos}")
        labels.add(target)
        return f"P{target}"

    def rk(r):
        # Use nonnegative values for registers and -(index+1) for constants.
        return r if r < REGISTER_LIMIT else REGISTER_LIMIT - 1 - r

    for pos, word in enumerate(words):
        name = op(word)
        a, b, c = word >> 24, (word >> 15) & 511, (word >> 6) & 511
        bx = (word >> 6) & 262143
        prefix = f"f,{pos+1}"
        if pos in data:
            out.append("")
            continue
        if pos in captures:
            sources = ",".join(map(str, captures[pos]))
            code = (f"{{ static constexpr int bindings[]={{{sources}}};"
                    f"aoCLOSURE({prefix},{a},{bx},bindings,{len(captures[pos])}); }}")
        elif name in ("LOADK", "GETGLOBAL", "SETGLOBAL", "CLOSURE"):
            code = f"ao{name}({prefix},{a},{bx});"
        elif name in ("MOVE", "LOADNIL", "NEWTABLE", "GETTABLE", "SETTABLE", "SELF",
                      "GETUPVAL", "SETUPVAL", "UNM", "NOT", "CONCAT", "POW",
                      "ADD", "SUB", "MUL", "DIV", "SETLIST"):
            if name in ("MOVE", "LOADNIL", "GETUPVAL", "SETUPVAL", "UNM", "NOT"):
                args = f"{a},{b}"
            elif name == "SETLIST":
                args = f"{a},{bx & ~31},{(bx & 31) + 1}"
            elif name in ("NEWTABLE", "CONCAT"):
                args = f"{a},{b},{c}"
            else:
                args = f'{a},{b if name in ("GETTABLE", "SELF") else rk(b)},{rk(c)}'
            code = f"ao{name}({prefix},{args});"
        elif name == "CLOSE":
            code = f"aoCLOSE({prefix},{a});"
        elif name == "SETLISTO":
            code = f"aoSETLISTO({prefix},{a},{bx & ~31});"
        elif name == "TFORPREP":
            code = f"aoTFORPREP({prefix},{a});goto {dest(jump(pos,word))};"
        elif name == "TFORLOOP":
            code = (f"if(aoTFORLOOP({prefix},{a},{c+1}))goto {dest(jump(pos+1,words[pos+1]))};"
                    f"goto {dest(pos+2)};")
        elif name == "LOADBOOL":
            code = f"aoLOADBOOL({prefix},{a},{b});"
            if c:
                code += f"goto {dest(pos+2)};"
        elif name == "JMP":
            code = f"aoStep({prefix});goto {dest(jump(pos,word))};"
        elif name in ("EQ", "LT", "LE", "TEST"):
            if pos + 1 >= n or op(words[pos+1]) != "JMP":
                raise ValueError(f"Missing jump after {name} at pc {pos}")
            args = f"{a},{b},{c}" if name == "TEST" else f"{a},{rk(b)},{rk(c)}"
            code = (f"if(ao{name}({prefix},{args}))goto {dest(jump(pos+1,words[pos+1]))};"
                    f"goto {dest(pos+2)};")
        elif name == "FORLOOP":
            code = f"if(aoFORLOOP({prefix},{a}))goto {dest(jump(pos,word))};"
        elif name in ("CALL", "TAILCALL"):
            resumes.add(pos+1)
            dest(pos+1)
            code = f"if(ao{name}({prefix},{a},{b},{c-1}))return f.action;"
        elif name == "RETURN":
            code = f"return aoRETURN({prefix},{a},{b});"
        else:
            raise ValueError(f"No native lowering for {name}, shape {index}, pc {pos}")
        out.append(code)
    lines = [f"static int aoBody{index}(AoFrame &f,int start) {{"]
    if resumes:
        lines += ["if(start) switch(start){"]
        lines += [f"case {p}: goto P{p};" for p in sorted(resumes)]
        lines += ["default:return AO_BAD_PC;}"]
    else:
        lines += ["if(start)return AO_BAD_PC;"]
    lines += [(f"P{p}: " if p in labels else "") + code for p, code in enumerate(out)]
    return "\n".join(lines + ["}"])


def compile_shapes(shapes):
    """Return (C++ source, ordered unique shapes). The row index is the body index."""
    unique = _forest([validate(shape) for shape in shapes])
    if not unique:
        raise ValueError("No prototype shapes supplied")
    ordered = sorted(unique, key=lambda s: (fingerprint(s[7:]), s))
    buf, table, offset = [], [], 0
    for i, shape in enumerate(ordered):
        buf.append(_lower(i, shape, unique[shape]))
        meta = ",".join(str(x) for x in shape[:7])
        table.append(f"{{{fingerprint(shape[7:])}u,{offset},{meta},aoBody{i}}},")
        offset += shape[6]
        if offset > 0xffffffff:
            raise ValueError("Instruction bank exceeds 32-bit offsets")
    buf.append("static const unsigned aoPattern[]={")
    for shape in ordered:
        buf.append("".join(str(w) + "u," for w in shape[7:]))
    buf += ["};", "static const AoEntry aoEntries[]={", *table, "};"]
    return "\n".join(buf) + "\n", ordered


def emit(shapes):
    """Return the generated C++ source for an iterable of prototype shapes."""
    return compile_shapes(shapes)[0]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("input", type=Path, help="JSON file with format and shapes")
    parser.add_argument("--out", required=True, type=Path, help="generated C++ include")
    args = parser.parse_args()
    try:
        data = json.loads(args.input.read_text(encoding="utf-8"))
        if (not isinstance(data, dict) or data.get("format") != FORMAT
                or not isinstance(data.get("shapes"), list)):
            raise ValueError(f"Expected {FORMAT} and a shapes array")
        code, ordered = compile_shapes(data["shapes"])
        if args.input.resolve() == args.out.resolve():
            raise ValueError("Input and output must use different files")
        args.out.parent.mkdir(parents=True, exist_ok=True)
        args.out.write_text(code, encoding="utf-8")
    except (OSError, ValueError) as error:
        parser.error(str(error))
    print(f"Generated {len(ordered)} bodies for {len(data['shapes'])} prototypes")


if __name__ == "__main__":
    main()

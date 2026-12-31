"""Build a small, original script package. No engine or game files required."""

import json
from pathlib import Path
import struct
import sys
import tempfile
import zipfile

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools/doom"))
from compile import compile_package

# Test word layout: operation in the low byte, followed by three operands.
NOP, LI, TEST, JMP, RET, CALL, RESULT, IJMP = range(8)
BRANCH = [LI | 2 << 16, TEST, JMP | 1 << 8, LI | 4 << 16, RET | 128 << 8]
DELAY = bytes([2, 7, 3, 1])
SPECIAL = bytes([2, 5, 5, 81]) + DELAY  # Special 81 suspends the script.


def module(code=DELAY):
    limit = 8 + len(code)
    directory = struct.pack("<4sIhBBII4s", b"SPTR", 8, 1, 0, 0, 8, limit, b"ACSe")
    return struct.pack("<4sI", b"ACS\0", limit + 24) + code + directory


def inputs(root, code=BRANCH, data=None, others=()):
    vm = root / "src/common/scripting/vm"
    vm.mkdir(parents=True, exist_ok=True)
    names = "NOP LI TEST JMP RET CALL RESULT IJMP".split()
    (vm / "vmops.h").write_text("".join(f"xx({op}, example)\n" for op in names))
    (vm / "vmexec.h").write_text("""
OP(LI):
    value = BC;
    NEXTOP;
OP(TEST):
    if (alternate) { pc++; }
    NEXTOP;
OP(RET):
    return value;
    NEXTOP;
OP(CALL):
    pc += C;
    NEXTOP;
OP(NOP):
    NEXTOP;
""")
    playsim = root / "src/playsim"
    playsim.mkdir(parents=True, exist_ok=True)
    (playsim / "p_acs.cpp").write_text("""
enum { PCD_NOP, PCD_TERMINATE, PCD_PUSHBYTE, PCD_DELAY, PCD_GOTO, PCD_LSPEC1, PCODE_COMMAND_COUNT };
int DLevelScript::RunScript() {
    switch (pcd) {
    case PCD_NOP: break;
    case PCD_TERMINATE: state = SCRIPT_PleaseRemove; break;
    case PCD_DELAY: ticks = Stack[--sp]; state = SCRIPT_Delayed; break;
    case PCD_LSPEC1: --sp; special(NEXTBYTE, Stack[sp]); break;
    }
}
""")
    manifest = root / "functions.jsonl"
    manifest.write_text(json.dumps({"name": "example", "code": code}) + "\n")
    archive = root / "example.pk3"
    with zipfile.ZipFile(archive, "w") as pk3:
        pk3.writestr("acs/example.o", module() if data is None else data)
        for index, other in enumerate(others):
            pk3.writestr(f"acs/other{index}.o", other)
    return manifest, archive


if __name__ == "__main__":
    dest = Path(sys.argv[1])
    with tempfile.TemporaryDirectory() as tmp:
        source = Path(tmp)
        manifest, archive = inputs(source, others=[module(SPECIAL)])
        compile_package(source, manifest, archive, dest)
        # Keep the inputs independent of the generated matching tables.
        (dest / "fixture.inc").write_text(
            "static constexpr VMOP words[] = {" + ",".join(map(str, BRANCH)) + "};\n"
            "static unsigned char bytes[] = {" + ",".join(map(str, module())) + "};\n"
            "static unsigned char special[] = {" + ",".join(map(str, module(SPECIAL))) + "};\n")

"""Run with python3 -IB tests/lua50_aot.py. No SDK or Lua installation required."""

import json
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import lua50_aot as compiler

DEMO = ROOT / "examples/lua50/demo.json"
SHAPES = json.loads(DEMO.read_text(encoding="utf-8"))["shapes"]
SAMPLE = SHAPES[1]


def abc(name, a=0, b=0, c=0):
    return compiler.OPCODES.index("OP_" + name) | (a << 24) | (b << 15) | (c << 6)


def prototype(*instructions):
    return (0, 0, 0, 3, 1, 0, len(instructions), *instructions)


RETURN = abc("RETURN", b=1)


class GeneratorTest(unittest.TestCase):
    def test_reproducible(self):
        other = prototype(RETURN)
        code, rows = compiler.compile_shapes([SAMPLE, other, SAMPLE])
        self.assertEqual(len(rows), 2)
        self.assertEqual(code, compiler.emit([other, SAMPLE]))
        self.assertIn(compiler.lower(rows.index(tuple(SAMPLE)), SAMPLE), code)
        self.assertIn("aoADD(f,6,2,0,-3)", code)
        self.assertIn("case 7: goto P7", code)
        self.assertIn("if(aoLT(f,1,0,0,-1))goto P4", code)
        self.assertNotIn("GET_OPCODE", code)

    def test_distinct_metadata(self):
        first = prototype(RETURN)
        second = (0, 1, *first[2:])
        self.assertEqual(compiler.fingerprint(first[7:]), compiler.fingerprint(second[7:]))
        _, rows = compiler.compile_shapes([first, second])
        self.assertEqual(len(rows), 2)

    def test_rejected_inputs(self):
        bad_inputs = [
            (), (0, 0, 0, 1, 0, 0, 2, RETURN), (1, *SAMPLE[1:]),
            (0, 4, *SAMPLE[2:]), (0, 1, 0, 4, 65536, 0, 1, RETURN),
            prototype(-1, RETURN), prototype(1 << 32, RETURN), prototype(True, RETURN),
            prototype(63, RETURN), prototype(abc("POW"), RETURN), prototype(abc("MOVE")),
            prototype(abc("MOVE", b=3), RETURN), prototype(abc("LOADK", c=1), RETURN),
            prototype(abc("LOADNIL", a=2, b=1), RETURN), prototype(abc("LOADBOOL", b=2), RETURN),
            prototype(abc("EQ"), RETURN), prototype(abc("JMP"), RETURN),
            prototype(abc("SETTABLE", c=251), RETURN), prototype(abc("CALL", b=4), RETURN),
            prototype(abc("RETURN", b=5)), prototype(abc("FORLOOP", a=1), RETURN),
            prototype(abc("CLOSURE"), RETURN), prototype(abc("SETLIST", c=3), RETURN),
        ]
        for shape in bad_inputs:
            with self.subTest(shape=shape), self.assertRaises(ValueError):
                compiler.emit([shape])
        with self.assertRaises(ValueError):
            compiler.emit([])

    def test_command_line(self):
        with tempfile.TemporaryDirectory(prefix="lua50-test-") as folder:
            output = Path(folder) / "bank.inc"
            command = [sys.executable, "-IB", ROOT / "tools/lua50_aot.py"]
            subprocess.run([*command, DEMO, "--out", output], check=True, capture_output=True)
            self.assertEqual(output.read_text(encoding="utf-8"), compiler.emit(SHAPES))
            invalid = Path(folder) / "bad.json"
            invalid.write_text('{"format":"wrong","shapes":[]}', encoding="utf-8")
            duplicate = Path(folder) / "input.json"
            duplicate.write_bytes(DEMO.read_bytes())
            for path, target in ((invalid, output), (duplicate, duplicate)):
                result = subprocess.run([*command, path, "--out", target], capture_output=True)
                self.assertNotEqual(result.returncode, 0)
            self.assertEqual(duplicate.read_bytes(), DEMO.read_bytes())
            self.assertEqual(output.read_text(encoding="utf-8"), compiler.emit(SHAPES))


if __name__ == "__main__":
    unittest.main()

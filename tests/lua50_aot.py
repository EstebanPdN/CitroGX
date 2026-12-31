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
FLOW = json.loads((ROOT / "tests/lua50_flow.json").read_text(encoding="utf-8"))["shapes"]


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
            prototype(63, RETURN), prototype(abc("POW", c=251), RETURN), prototype(abc("MOVE")),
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

    def test_captures_and_iterator(self):
        source, shapes = compiler.compile_shapes(FLOW)
        self.assertEqual(len(shapes), 5)
        self.assertIn("bindings[]={0}", source)
        self.assertIn("bindings[]={-1,0}", source)
        self.assertIn("aoTFORPREP(f,4,2);goto P5", source)
        self.assertIn("if(aoTFORLOOP(f,6,2,2))goto P4;goto P7", source)
        self.assertIn("aoSETLISTO(f,10,3,0)", source)
        self.assertIn("aoSELF(f,8,7,0,-2)", source)
        middle = compiler.lower(0, FLOW[1], [2])
        self.assertNotIn("aoMOVE(", middle)
        self.assertNotIn("aoGETUPVAL(", middle)
        self.assertIn("aoRETURN(f,4,1,2)", middle)

    def test_all_opcodes_lower(self):
        # The two source fixtures plus isolated valid register layouts.
        zero_offset = 131071 << 6
        bank = SHAPES + FLOW + [
            prototype(abc("LOADBOOL", b=1), abc("GETTABLE"), abc("SETTABLE"), RETURN),
            prototype(abc("SUB"), abc("MUL"), abc("DIV"), RETURN),
            prototype(abc("SETLIST"), abc("FORLOOP") | zero_offset, RETURN),
        ]
        for name in ("EQ", "LE", "TEST"):
            bank.append(prototype(abc(name), abc("JMP") | zero_offset, RETURN))
        words = [w for row in bank for w in row[7:]]
        self.assertEqual(set(w & 63 for w in words), set(range(35)))
        code = compiler.emit(bank)
        for name in compiler.OPCODES:
            helper = "aoStep" if name == "OP_JMP" else "ao" + name[3:]
            self.assertIn(helper + "(", code)

    def test_invalid_captures(self):
        with self.assertRaises(ValueError):
            compiler.emit(FLOW[:-1])
        with self.assertRaises(ValueError):
            compiler.lower(0, FLOW[1], [])
        for word in (abc("LOADK"), abc("MOVE", b=2), abc("GETUPVAL", b=1)):
            with self.subTest(word=word), self.assertRaises(ValueError):
                compiler.lower(0, (*FLOW[1][:8], word, *FLOW[1][9:]), [2])
        # Neither a raw jump nor a LOADBOOL skip can enter capture metadata.
        for first in (abc("JMP") | (131072 << 6), abc("LOADBOOL", c=1)):
            shape = (0, 0, 0, 2, 0, 1, 4, first, abc("CLOSURE"), abc("MOVE"), RETURN)
            with self.assertRaises(ValueError):
                compiler.lower(0, shape, [1])
        parent = (0, 0, 0, 2, 0, 1, 3, abc("CLOSURE"), abc("MOVE"), RETURN)
        with self.assertRaises(ValueError):
            compiler.emit([parent, prototype(RETURN), parent, (1, *prototype(RETURN)[1:])])

    def test_invalid_operands(self):
        for word in (abc("GETUPVAL"), abc("SETUPVAL"), abc("SELF", a=2),
                     abc("UNM", b=3), abc("NOT", b=3), abc("CONCAT", b=2, c=1),
                     abc("SETLISTO"), abc("CLOSE", a=3), abc("TFORPREP"),
                     abc("TFORLOOP"), abc("CALL", c=0)):
            with self.subTest(word=word), self.assertRaises(ValueError):
                compiler.emit([prototype(word, RETURN)])
        short_stack = list(FLOW[3])
        short_stack[3] = 8
        with self.assertRaises(ValueError):
            compiler.emit([short_stack])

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

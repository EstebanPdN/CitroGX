"""Keep the public GX mapping, executable call sites and Lua instruction IDs in sync."""

from collections import Counter
from pathlib import Path
import re
import sys
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import lua50_aot as compiler


def read(name):
    return (ROOT / name).read_text(encoding="utf-8")


class Inventory(unittest.TestCase):
    def test_gx_entry_points(self):
        header = read("include/citrogx/gx/context.hpp")
        methods = set(re.findall(r"\b(GX\w+)\(", header))
        exercised = set(re.findall(r"\bc\.(GX\w+)\(", read("tests/gx_context_contract.hpp")))
        page = read("docs/gx.md")
        documented = re.findall(r"^\| `(\w+)` \| (\w+) \|", page, re.M)
        counts = re.findall(r"^\| (\w+) \| (\d+) \|", page, re.M)
        self.assertEqual(len(methods), 85)
        self.assertEqual(methods, exercised)
        self.assertCountEqual(methods, [name for name, route in documented])
        self.assertEqual(Counter(route for name, route in documented),
                         {route: int(n) for route, n in counts})

    def test_lua50_instruction_ids(self):
        rows = re.findall(r"^\| (\d+) \| ([A-Z]+) \|", read("docs/lua50-aot.md"), re.M)
        self.assertEqual(len(compiler.OPCODES), 35)
        self.assertEqual([(int(i), "OP_" + name) for i, name in rows],
                         list(enumerate(compiler.OPCODES)))


if __name__ == "__main__":
    unittest.main()

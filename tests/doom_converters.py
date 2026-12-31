"""Build-only rejection checks for the fixed-package generators, using synthetic inputs."""
import json
from pathlib import Path
import sys
import tempfile
import unittest
import zipfile

sys.path.insert(0, str(Path(__file__).resolve().parent))
import doom_fixture as fixture
import check_elf
from compile import compile_package


class CompileTests(unittest.TestCase):
    def setUp(self):
        workspace = tempfile.TemporaryDirectory()
        self.addCleanup(workspace.cleanup)
        self.root = Path(workspace.name)
        self.out = self.root / "output"

    def generate(self, code=fixture.BRANCH, data=None, edits=None):
        manifest, archive = fixture.inputs(self.root, code, data)
        layout = None
        if edits:
            layout = self.root / "layout.json"
            layout.write_text(json.dumps(edits))
        return compile_package(self.root, manifest, archive, self.out, layout)

    def test_summary_and_relocation(self):
        report = self.generate(edits={"example": {"LI -> LI LI": [3]}})
        self.assertEqual(report["zscript_decorate"]["shapes"], 2)
        self.assertEqual(report["acs"]["entries"], 2)
        self.assertEqual(report["acs"]["operations"], ["DELAY", "PUSHBYTE", "TERMINATE"])
        self.assertIn("goto p5;", (self.out / "lod_zs_native.inc").read_text())

    def test_suspending_special(self):
        report = self.generate(data=fixture.module(fixture.SPECIAL))
        self.assertEqual(report["acs"]["entries"], 3)
        # With a value on the stack, a continuation could not be the same script.
        report = self.generate(data=fixture.module(bytes([2, 1, 2, 5, 5, 81, 3, 1])))
        self.assertEqual(report["acs"]["entries"], 2)

    def test_bad_layout(self):
        for edits in ({"RET -> LI": [0]}, {"LI -> LI LI": [0, 0]}, {"LI -> JMP": [0]}):
            with self.subTest(edits=edits), self.assertRaises(ValueError):
                self.generate(edits={"example": edits})

    def test_word_validation(self):
        for code in ([True], [-1], [2**32], [255], [fixture.JMP], [fixture.IJMP],
                     [fixture.RESULT], [fixture.CALL | 1 << 24], [fixture.TEST]):
            with self.subTest(code=code), self.assertRaises(ValueError):
                self.generate(code=code)

    def test_bad_module_invalidates_receipt(self):
        self.generate()
        for data in (b"bad", fixture.module(bytes([255])), fixture.module(bytes([2])),
                     fixture.module(bytes([4, 9, 0, 0, 0])), fixture.module(bytes([3, 1]))):
            with self.subTest(data=data), self.assertRaises(ValueError):
                self.generate(data=data)
            self.assertFalse((self.out / "doom-coverage.json").exists())

    def test_unlowered_operation(self):
        manifest, archive = fixture.inputs(self.root)
        source = self.root / "src/common/scripting/vm/vmexec.h"
        source.write_text(source.read_text().replace("value = BC;", "VMExec();"))
        with self.assertRaises(ValueError):
            compile_package(self.root, manifest, archive, self.out)

    def test_malformed_map(self):
        manifest, archive = fixture.inputs(self.root)
        with zipfile.ZipFile(archive, "a") as package:
            package.writestr("maps/example.wad", b"PWAD")
        with self.assertRaises(ValueError):
            compile_package(self.root, manifest, archive, self.out)

    def test_link_contract(self):
        sample = "\n".join("00100000 T " + name for name in
                           (*check_elf.REQUIRED, "lodnative::block0(Context&)", "VMExec_Unchecked::DoFLOP()"))
        check_elf.check(sample, 1)
        with self.assertRaises(ValueError):
            check_elf.check(sample, 2)
        for symbol in ("VMExec", "VMExec_Checked::Exec()", "VMExec_Unchecked::ExecScriptFunc()",
                       "T_RunScript()", "DFraggleThinker::Tick()", "JitCompile()"):
            with self.subTest(symbol=symbol), self.assertRaises(ValueError):
                check_elf.check(sample + "\n00100000 T " + symbol, 1)


if __name__ == "__main__":
    unittest.main()

#!/usr/bin/env python3
"""Compile a fixed GZDoom package and report its native operation coverage."""

import argparse
import json
import os
from pathlib import Path
import re
import sys
import tempfile

# Support Python's isolated mode. Resolve the two local modules relative to this file.
sys.path.insert(0, str(Path(__file__).resolve().parent))
import acs
import zscript


def compile_package(engine, manifest, archive, out, layout=None):
    """Stage both headers and publish a receipt only for a complete conversion."""
    out.mkdir(parents=True, exist_ok=True)
    receipt = out / "doom-coverage.json"
    receipt.unlink(missing_ok=True)
    with tempfile.TemporaryDirectory(dir=out) as tmp:
        work = Path(tmp)
        zs = work / "lod_zs_native.inc"
        maps = work / "lod_acs_native.inc"
        report = {
            "format": 1,
            "zscript_decorate": zscript.generate(engine, manifest, zs, layout),
            "acs": acs.generate(engine, archive, maps),
        }
        # Operation helpers can read operands, but no instruction dispatch
        # or calls back to a VM executor may survive the lowering.
        for include in (zs, maps):
            source = include.read_text(encoding="utf-8")
            active = re.sub(r"//[^\n]*|/\*.*?\*/", "", source, flags=re.S)
            if re.search(r"\b(?:VMExec|ExecScriptFunc|NEXTOP|NEXTBYTE|NEXTWORD|NEXTSHORT)\b"
                         r"|\bgoto\s*\*|\bswitch\s*\(\s*(?:pcd|pc->op)\s*\)", active):
                raise ValueError(f"{include.name}: instruction dispatch remains")
        summary = work / receipt.name
        summary.write_text(json.dumps(report, indent=2, sort_keys=True) + "\n", encoding="utf-8")
        for file in (zs, maps, summary):
            os.replace(file, out / file.name)
    return report


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--engine", type=Path, required=True, help="trusted GZDoom source tree")
    parser.add_argument("--manifest", type=Path, required=True, help="compiled function JSONL")
    parser.add_argument("--archive", type=Path, required=True, help="local game PK3 with ACSe objects")
    parser.add_argument("--layout", type=Path, help="target-specific instruction selection rules")
    parser.add_argument("--out", type=Path, required=True, help="private build directory")
    args = parser.parse_args()
    try:
        result = compile_package(args.engine, args.manifest, args.archive, args.out, args.layout)
    except (OSError, ValueError) as error:
        parser.error(str(error))
    zs, maps = result["zscript_decorate"], result["acs"]
    print(f"ZScript/DECORATE: {zs['functions']} functions, {zs['shapes']} native bodies, "
          f"{len(zs['operations'])} operations")
    print(f"ACS: {maps['modules']} modules, {maps['instructions']} reachable instructions, "
          f"{len(maps['operations'])} operations")


if __name__ == "__main__":
    main()

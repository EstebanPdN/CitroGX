#!/usr/bin/env python3
"""Check an unstripped ARM ELF for the GZDoom adapter's native-only link contract."""

import argparse
import json
from pathlib import Path
import re
import subprocess

# Match the actual execution entry points. Typed arithmetic helpers such as
# VMExec_Unchecked::DoFLOP are ordinary C++ functions and remain permitted.
FORBIDDEN = re.compile(
    r"^(?:VMExec$|VMExec_(?:Checked|Unchecked)::Exec(?:ScriptFunc)?\("
    r"|T_RunScript\(|DFraggleThinker::|DFsScript::ParseScript\(|JitCompile\()"
)
REQUIRED = ("lodnative::Run(", "NativeACSModules", "citrogx::start", "citrogx::endOffscreenStep(")


def check(symbols, count):
    names = []
    for line in symbols.splitlines():
        match = re.match(r"^\s*[0-9a-fA-F]+\s+\w\s+(.+)$", line)
        if match:
            names.append(match[1])
    forbidden = sorted(name for name in names if FORBIDDEN.search(name))
    if forbidden:
        raise ValueError("excluded executor linked: " + ", ".join(forbidden))
    for prefix in REQUIRED:
        if not any(name.startswith(prefix) for name in names):
            raise ValueError(f"missing native symbol: {prefix}")
    numbers = {int(match[1]) for name in names
               if (match := re.match(r"lodnative::block(\d+)\(", name))}
    if type(count) is not int or not 0 < count <= 32767 or numbers != set(range(count)):
        raise ValueError(f"expected native bodies 0 through {count!r} (exclusive), found {len(numbers)}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("elf", type=Path)
    parser.add_argument("--coverage", type=Path, required=True)
    parser.add_argument("--nm", default="arm-none-eabi-nm")
    args = parser.parse_args()
    try:
        report = json.loads(args.coverage.read_text(encoding="utf-8"))
        count = report["zscript_decorate"]["shapes"]
        result = subprocess.run([args.nm, "-C", str(args.elf)], text=True, capture_output=True, check=True)
        check(result.stdout, count)
    except (KeyError, OSError, ValueError, subprocess.CalledProcessError) as error:
        parser.error(str(error))
    print(f"Verified {count} native bodies and the GZDoom link contract")


if __name__ == "__main__":
    main()

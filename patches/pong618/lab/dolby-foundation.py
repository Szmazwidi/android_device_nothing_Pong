#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Prepare Pong AC4 and DDP for the v33 Dolby base in an Android checkout.
Run from the root of the Android source tree after applying the service patch.
No binaries are distributed. Requires the matching original prebuilts.
"""
from pathlib import Path
import argparse, hashlib, subprocess, tempfile
pairs = {
    "libcodec2_soft_ac4dec": ("1f285a5f27362629cb3689e483e9a73e58b128bd9773355f8aa813982e6ae502",
                             "778a3b719f0db43900a909f7d574124c9cc4f118681c2fd6e360aafac3659279"),
    "libcodec2_soft_ddpdec": ("b81d25317f8ee904e685b738e34d1ec4230e349f8de23d828c48b84ff96d46c1",
                             "1297f527682d1a027c4333bea3fd54331ca9d303e9e0ac2474c55c2879b4cc28"),
}
def digest(data):
    return hashlib.sha256(data).hexdigest()

def prepare(top, out):
    root = top / "hardware/dolby"
    tool = top / "prebuilts/extract-tools/linux-x86/bin/patchelf-0_18"
    if digest(tool.read_bytes()) != "b699cb82300dfd08ea6c895d8829b46bea970cfa737fa34188d8256ca89404e5":
        raise ValueError("Unexpected patchelf version")
    bp = root / "Android.bp"
    text = bp.read_text()
    result = {}
    for module, (before, after) in pairs.items():
        lib = root / "proprietary/vendor/lib64" / (module + ".so")
        if lib.is_symlink() or bp.is_symlink() or lib.resolve() != lib:
            raise ValueError("Expected regular inputs")
        key = 'name: "' + module + '"'
        if text.count(key) != 1:
            raise ValueError(key)
        start = text.index(key)
        stop = text.index("\n}", start)
        stanza = text[start:stop]
        fixed = stanza.replace('"libstagefright_foundation"', '"libstagefright_foundation-v33"')
        if fixed.count('"libstagefright_foundation-v33"') != 1:
            raise ValueError("Missing or repeated foundation dependency")
        text = text[:start] + fixed + text[stop:]
        old = lib.read_bytes()
        if digest(old) == after:
            continue
        if digest(old) != before:
            raise ValueError("Unrecognized input for " + module)
        output = out / (module + ".so")
        subprocess.run([tool, "--replace-needed", "libstagefright_foundation.so",
                        "libstagefright_foundation-v33.so", "--output", output, lib], check=True)
        data = output.read_bytes()
        if digest(data) != after:
            raise ValueError("Unexpected output for " + module)
        result[lib] = (old, data)
    if bp.read_bytes() != text.encode():
        result[bp] = (bp.read_bytes(), text.encode())
    return result

def run():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--out", type=Path, required=True, help="New directory outside the source tree")
    top = Path.cwd().resolve()
    target = parser.parse_args().out.resolve()
    if target.is_relative_to(top) or target.exists():
        raise ValueError("Supply a new output directory outside the source tree")
    target.mkdir(mode=0o700)
    with tempfile.TemporaryDirectory(dir=target) as out:
        changes = prepare(top, Path(out))
    for path, (old, new) in changes.items():
        dest = target / path.relative_to(top)
        dest.parent.mkdir(parents=True, exist_ok=True)
        with dest.open("xb") as f:
            f.write(new)
        print(path.name, digest(old), digest(new))
    print(len(changes), "outputs. Inputs unchanged.")
if __name__ == "__main__":
    run()

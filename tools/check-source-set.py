#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Check selected Pong source files against the reference build inputs."""

import argparse
import hashlib
import json
from pathlib import Path


DEVICE = Path(__file__).resolve().parents[1]
REFERENCE = DEVICE / "docs" / "source-set-61866.json"
DISPLAY = "docs/display-61866.json"


def verify(root, name, expected):
    path = root / name
    actual = hashlib.sha256(path.read_bytes()).hexdigest()
    if actual != expected:
        raise ValueError(f"{path} has SHA-256 {actual}, expected {expected}")


def check_modules(args, ref):
    verify(args.modules, DISPLAY, ref["display_index_sha256"])
    display = json.loads((args.modules / DISPLAY).read_bytes())
    for key in ("kernel", "recovery_source"):
        if display[key] != ref[key]:
            raise ValueError(f"Different {key} in {DISPLAY}")

    def check(root, profile, extra, expected):
        files = display["common_inputs"].copy()
        files.update(display["profiles"][profile]["inputs"])
        files.update(extra)
        if len(files) != expected:
            raise ValueError(f"Incomplete source list for {profile}")
        for name, digest in files.items():
            verify(root, name, digest)
        return f"{profile} {len(files)}"

    rows = [check(args.modules, "first-tx" if args.first_tx else "android", ref["goodix"], 353)]
    if args.recovery:
        rows.append(check(args.recovery, "recovery", {}, 338))
    return rows


def check_android(args, ref):
    count = 0
    selected = []
    for option in ("hwui", "skia", "ultrahdr"):
        project = ref["android"][option]
        if (len(project["original"]) != 2 or project["original"].keys() != project["patched"].keys()
                or len(project["patches"]) != (3 if option == "skia" else 1)):
            raise ValueError(f"Incomplete reference for {option}")
        for patch, digest in project["patches"].items():
            verify(DEVICE, patch, digest)
        profile = "patched" if option in args.hdr else "original"
        for name, digest in project[profile].items():
            verify(args.android, project["path"] + "/" + name, digest)
            count += 1
        selected.append(f"{option}={profile}")
    return f"Android {count} ({', '.join(selected)})"


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--modules", type=Path, help="modules checkout containing input381")
    parser.add_argument("--first-tx", action="store_true", help="expect the optional first-frame patch")
    parser.add_argument("--recovery", type=Path, help="separate PANEL178 modules checkout")
    parser.add_argument("--android", type=Path, help="Android source root containing external and frameworks")
    parser.add_argument("--hdr", nargs="+", choices=("hwui", "skia", "ultrahdr"), default=[],
                        help="expect these optional patches, leave the other HDR inputs unchanged")
    args = parser.parse_args()
    if not (args.android or args.modules):
        parser.error("provide --modules or --android")
    if (args.first_tx or args.recovery) and not args.modules:
        parser.error("--first-tx and --recovery require --modules")
    if args.hdr and not args.android:
        parser.error("--hdr requires --android")
    rows = []
    try:
        ref = json.loads(REFERENCE.read_bytes())
        if args.modules:
            rows.extend(check_modules(args, ref))
        if args.android:
            rows.append(check_android(args, ref))
    except (OSError, KeyError, TypeError, ValueError) as error:
        parser.error(str(error))
    print("Matching source files: " + ", ".join(rows))


if __name__ == "__main__":
    main()

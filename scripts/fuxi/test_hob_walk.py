#!/usr/bin/env python3
"""Compile the production HOB walker against EDK2 types and sanitizer checks."""

import argparse
import os
from pathlib import Path
import subprocess
import tempfile


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--edk2-root", required=True, type=Path, help="mu_aloha_platforms tree")
    parser.add_argument("--cc", default="cc")
    args = parser.parse_args()
    root = Path(__file__).resolve().parents[2]
    source = root / "src_overlay/Silicon/QC/Sm8550/QcomPkg/PlatformPei/PlatformPeiLib.c"
    text = source.read_text(encoding="utf-8")
    start = text.index("STATIC\nEFI_STATUS\nBuildMemHobForFv (")
    end = text.index("\nSTATIC GUID gEfiInfoBlkHobGuid", start)
    implementation = text[start:end]
    harness = Path(__file__).with_suffix(".c").read_text(encoding="utf-8")
    marker = "/* PLATFORM_HOB_IMPLEMENTATION */"
    assert harness.count(marker) == 1
    library = args.edk2_root / "MU_BASECORE/EmbeddedPkg/Library/PrePiHobLib/Hob.c"
    legacy = library.read_text(encoding="utf-8")
    legacy_start = legacy.index("VOID *\nEFIAPI\nGetNextHob (")
    legacy_end = legacy.index("\n/**", legacy_start)
    legacy = legacy[legacy_start:legacy_end].replace("GetNextHob (", "LegacyGetNextHob (", 1)
    harness = harness.replace("/* LEGACY_HOB_IMPLEMENTATION */", legacy)
    with tempfile.TemporaryDirectory(prefix="fuxi_hob_test_") as temp:
        folder = Path(temp)
        unit = folder / "hob_walk.c"
        binary = folder / "hob_walk"
        unit.write_text(harness.replace(marker, implementation), encoding="utf-8")
        command = [
            args.cc, "-std=c11", "-O1", "-g", "-Wall", "-Wextra", "-Werror",
            "-fshort-wchar", "-fsanitize=address,undefined", "-fno-omit-frame-pointer",
        ]
        for include in (
            "MU_BASECORE/MdePkg/Include",
            "MU_BASECORE/MdePkg/Include/X64",
            "MU_BASECORE/ArmPkg/Include",
            "Platforms/AndromedaPkg/Include",
        ):
            command.extend(["-I", str(args.edk2_root / include)])
        command.extend([str(unit), "-o", str(binary)])
        subprocess.run(command, check=True, timeout=60)
        environment = dict(os.environ, ASAN_OPTIONS="detect_leaks=1:halt_on_error=1")
        subprocess.run([str(binary)], check=True, env=environment, timeout=60)
        try:
            subprocess.run(
                [str(binary), "--legacy-zero-length"], check=True,
                env=environment, capture_output=True, timeout=1,
            )
        except subprocess.TimeoutExpired:
            print("PASS upstream GetNextHob reproduced a zero-length loop on synthetic input")
        else:
            raise AssertionError("Expected the upstream zero-length walk to stall")


if __name__ == "__main__":
    main()

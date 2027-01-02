#!/usr/bin/env python3
# SPDX-License-Identifier: LicenseRef-PABL-FB-NonCommercial
"""Run battery regressions on a host with cc, clang or zig. No firmware or ADB needed."""
import unittest
import os
import subprocess
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[3]
LIB = ROOT / "src_overlay/Platforms/QcomModulePkg/Library"
SHIM = ROOT / "tools/fastboot_ui_sim/shim/include"


def function(file, signature):
    source = (LIB / "BootLib" / file).read_text(encoding="utf-8")
    start = source.index("\n" + signature) + 1
    return source[start:source.index("\n}", start) + 2] + "\n"


def fixture(strict):
    result = function("PablUiModel.c", "VOID\nPablUiFormatBatteryInfo (")
    if strict:
        board = POWER / "PablBoardPowerLib.c"
        result += "\n".join(line for line in board.read_text().splitlines()
                            if not line.startswith("#include")) + "\n"
    else:
        default = LIB / "PablBoardPowerLibNull"
        for name in ("ChargerEx.c", "PablBoardPowerLibNull.c"):
            result += "\n".join(line for line in (default / name).read_text().splitlines()
                                if not line.startswith("#include")) + "\n"
    result += function("UpdateCmdLine.c", "BOOLEAN\nTargetBatterySocOk (")
    # Keep only the decision block; never include a command handler or transport.
    src = (LIB / "FastbootLib/FastbootCmds.c").read_text(encoding="utf-8")
    pos = src.index("\nAcceptCmd (IN UINT64 Size, IN CHAR8 *Data)")
    flag = src.index("STATIC BOOLEAN IsFirstEraseFlash", pos)
    start = src.index("  if (FixedPcdGetBool (EnableBatteryVoltageCheck))", flag)
    end = src.index("\n  for (cmd = cmdlist;", start)
    result += "static void CheckBeforeDispatch(const char *Data) {\nUINT32 BatteryVoltage = 0;\n"
    result += src[flag:src.index(";", src.index("PowerPolicyInitialized", flag)) + 1] + "\n" + src[start:end] + "\n}\n"
    return result


POWER = ROOT / "src_overlay/Platforms/PakalaPkg/Device/xiaomi-yupei/Library/PablBoardPowerLib"


class BatteryTests(unittest.TestCase):
    def test_board_and_default(self):
        cc = os.environ.get("CC", "cc")
        compiler = [cc, "cc"] if Path(cc).stem.lower() == "zig" else [cc]
        with tempfile.TemporaryDirectory() as temp:
            out = Path(temp)
            exe = out / ("battery.exe" if os.name == "nt" else "battery")
            for strict in (0, 1):
                with self.subTest(strict=strict):
                    (out / "battery_functions.inc").write_text(fixture(strict), encoding="utf-8")
                    subprocess.run([*compiler, "-std=c11", "-I", SHIM, "-I", POWER, "-I", out,
                                    "-I", LIB.parent / "Include", f"-DTEST_BOARD={strict}",
                                    HERE / "battery.c", "-o", exe], check=True)
                    subprocess.run([exe], check=True, timeout=15)


if __name__ == "__main__":
    unittest.main()

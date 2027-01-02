#!/usr/bin/env python3
# SPDX-License-Identifier: LicenseRef-PABL-FB-NonCommercial
import subprocess
import tempfile
import unittest
from pathlib import Path


class YupeiVoltage(unittest.TestCase):
    def test_voltage(self):
        self.run_meter("yupei_voltage_mock.c")

    def test_adc(self):
        self.run_meter("yupei_adc_mock.c")

    def run_meter(self, source):
        root = Path(__file__).resolve().parents[4]
        pkg = root / "src_overlay/Platforms/QcomModulePkg"
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "gauge"
            subprocess.run(["cc", "-std=gnu11", "-fshort-wchar",
                            "-I", root / "tools/fastboot_ui_sim/shim/include",
                            "-I", pkg / "Include", "-I", pkg.parent / "PakalaPkg/Device/xiaomi-yupei/Library/PablBoardPowerLib",
                            Path(__file__).with_name(source), "-o", exe],
                           check=True)
            subprocess.run([exe], check=True, timeout=10)


if __name__ == "__main__":
    unittest.main()

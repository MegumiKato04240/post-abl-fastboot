# SPDX-License-Identifier: LicenseRef-PABL-FB-NonCommercial
"""Offline checks for the stock .12 NOSB profile."""
import runpy
from pathlib import Path


def verify(cfg, boot, outer, inner, ll_pe, extract_profile):
    hardware = runpy.run_path(str(Path(__file__).with_name("hardware.py")))
    hardware["profile"](cfg)
    if not extract_profile["intermediate_dtb_sha256_verified"]:
        raise ValueError("yupei requires the verified .12 intermediate DTB")
    for marker in (b"battery-vadc", b"VBATT", b"battery-charger-init",
                   b"battery-voltage-source", b"battery-voltage-boot", b"exfg", b" (XBL)"):
        assert marker in ll_pe, f"Missing board power marker {marker!r}"
    for marker in (b"Warning: unable to read charger flash status", b"Error battery voltage:",
                   b"Error battery check status:"):
        assert marker not in ll_pe, f"Unexpected default charger path {marker!r}"
    provisioning = "6442bcc0-bfdf-43fa-9564-7e8389af7b5b"
    assert all(entry["guid"].lower() != provisioning for entry in outer["files"] + inner["files"]), (
        "Unexpected SecureBootProvisioningDxe"
    )
    return {"yupei_hardware": hardware["verify_image"](boot, outer, inner)}

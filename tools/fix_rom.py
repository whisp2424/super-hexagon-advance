#!/usr/bin/env python3
"""Patch GBA ROM Nintendo logo (0x04..0x9F) and complement checksum (0xBD)
so the ROM boots cleanly on real GBA hardware with the genuine BIOS animation.
"""
import sys
from pathlib import Path

# Standard 156-byte compressed GBA BIOS boot logo (GBATEK / gbafix)
NINTENDO_LOGO = bytes.fromhex(
    "24ffae51699aa2213d84820a84e409ad11248b98c0817f21a352be199309ce20"
    "10464a4af82731ec58c7e83382e3cebf85f4df94ce4b09c194568ac01372a7fc"
    "9f844d73a3ca9a615897a327fc039876231dc7610304ae56bf38840040a70efd"
    "ff52fe036f9530f197fbc08560d68025a963be03014e38e2f9a234ffbb3e0344"
    "780090cb88113a9465c07c6387f03cafd625e48b380aac7221d4f807"
)

def patch_gba(path: Path) -> None:
    data = bytearray(path.read_bytes())
    if len(data) < 0xC0:
        raise ValueError(f"ROM too small: {len(data)} bytes")
    data[0x04:0xA0] = NINTENDO_LOGO
    chk = 0
    for i in range(0xA0, 0xBD):
        chk = (chk - data[i]) & 0xFF
    chk = (chk - 0x19) & 0xFF
    data[0xBD] = chk
    path.write_bytes(data)
    print(f"Patched {path} ({len(data)} bytes, BIOS logo embedded, checksum=0x{chk:02X})")

if __name__ == "__main__":
    patch_gba(Path(sys.argv[1]))

#!/usr/bin/env python3
"""Validate a compiled GBA ROM header and print ROM/audio budgets (32 MiB cartridge limit).

Usage: tools/check_rom.py build/super_hexagon.gba [--map build/super_hexagon.map]

Exits 0 only if every header check passes. The Nintendo logo and reserved bytes are
reported as warnings (the BIOS needs the logo, most emulators do not).
"""
import argparse
import re
import sys
from pathlib import Path

MAX_ROM_BYTES = 32 * 1024 * 1024
HEADER_SIZE = 0xC0

# Standard 156-byte compressed Nintendo logo (gbafix / GBATEK). Byte 0x9C may hold a debug flag.
NINTENDO_LOGO = bytes.fromhex(
    "24ffae51699aa2213d84820a84e409ad11248b98c0817f21a352be199309ce20"
    "10464a4af82731ec58c7e83382e3cebf85f4df94ce4b09c194568ac01372a7fc"
    "9f844d73a3ca9a615897a327fc039876231dc7610304ae56bf38840040a70efd"
    "ff52fe036f9530f197fbc08560d68025a963be03014e38e2f9a234ffbb3e0344"
    "780090cb88113a9465c07c6387f03cafd625e48b380aac7221d4f807"
)

GAME_CODE_RE = re.compile(r"[A-Z0-9]{4}")
MAKER_CODE_RE = re.compile(r"[A-Z0-9]{2}")
MAP_OBJ_LINE = re.compile(r"^(?:\.\S+\s+)?(0x[0-9A-Fa-f]+|\d+)\s+(0x[0-9A-Fa-f]+|\d+)\s+(\S+)$")


def expected_complement(data: bytes) -> int:
    """GBA header complement check over 0xA0..0xBC: -(0x19 + sum(bytes)) & 0xFF."""
    return (-sum(data[0xA0:0xBD]) - 0x19) & 0xFF


def ascii_text(raw: bytes) -> str | None:
    """Return printable ASCII up to the first NUL, trimming trailing spaces; None if empty/invalid."""
    head = raw.split(b"\x00", 1)[0].rstrip(b" ")
    if not head or any(b < 0x20 or b > 0x7E for b in head):
        return None
    return head.decode("ascii")


def audio_bytes_from_map(map_path: Path) -> int | None:
    """Sum input-section sizes of audio objects in a GNU ld map file (None if not found)."""
    total, found, in_memory_map = 0, False, False
    for line in map_path.read_text(encoding="utf-8", errors="replace").splitlines():
        if line.startswith("Linker script and memory map"):
            in_memory_map = True
            continue
        if not in_memory_map:
            continue  # skip "Discarded input sections" etc.
        match = MAP_OBJ_LINE.match(line.strip())
        if not match:
            continue
        obj_name = match.group(3).rsplit("/", 1)[-1].lower()
        if obj_name.endswith(".o") and "audio" in obj_name:
            try:
                total += int(match.group(2), 0)
            except ValueError:
                continue
            found = True
    return total if found else None


def check_rom(rom_path: Path, map_path: Path | None) -> bool:
    data = rom_path.read_bytes()
    size = len(data)
    print(f"GBA ROM header check: {rom_path}")
    print(f"  file size: {size:,} bytes ({size / 1024:.1f} KiB)")
    if size < HEADER_SIZE:
        print(f"  [FAIL] size: only {size} bytes; a full 0xC0-byte header is required")
        return False

    rows: list[tuple[str, str, str]] = []
    failed = 0

    def record(ok: bool, label: str, detail: str) -> None:
        nonlocal failed
        rows.append(("PASS" if ok else "FAIL", label, detail))
        if not ok:
            failed += 1

    # Size: more than a bare header, no larger than a 32 MiB cartridge.
    if size <= HEADER_SIZE:
        record(False, "size", f"{size:,} bytes; must be > 0xC0 ({HEADER_SIZE})")
    elif size > MAX_ROM_BYTES:
        record(False, "size", f"{size:,} bytes; exceeds 32 MiB ({MAX_ROM_BYTES:,})")
    else:
        record(True, "size", f"{size:,} bytes; <= 32 MiB ({size / MAX_ROM_BYTES * 100:.3f}% of budget)")

    # 0x00: ARM branch (B) opcode, condition bits = AL (1110), chunk = 101.
    entry = int.from_bytes(data[0x00:0x04], "little")
    if entry >> 24 == 0xEA:
        offset = entry & 0xFFFFFF
        if offset & 0x800000:
            offset -= 1 << 24
        target = 0x08000008 + (offset << 2)
        record(True, "0x00 entry point", f"0x{entry:08X}  b 0x{target:08X}")
    else:
        record(False, "0x00 entry point", f"0x{entry:08X} is not an ARM branch (expected 0xEAxxxxxx)")

    # 0x04..0x9F: Nintendo logo (warning only; byte 0x9C may carry the debug flag).
    logo = data[0x04:0xA0]
    logo_diffs = sum(
        1 for i, (actual, expected) in enumerate(zip(logo, NINTENDO_LOGO))
        if i != 0x9C - 0x04 and actual != expected
    )
    if logo_diffs == 0:
        rows.append(("INFO", "0x04 nintendo logo", "156 bytes match the standard logo"))
    else:
        rows.append(("WARN", "0x04 nintendo logo",
                     f"{logo_diffs} byte(s) differ from the standard logo (real BIOS rejects this)"))

    # 0xA0..0xAB: game title, NUL-padded uppercase ASCII.
    title_raw = data[0xA0:0xAC]
    title = ascii_text(title_raw)
    record(title is not None, "0xA0 game title", f'"{title}"' if title else f"empty or non-ASCII ({title_raw.hex()})")
    if title is not None and title_raw.partition(b"\x00")[2].strip(b"\x00"):
        rows.append(("WARN", "0xA0 title padding", "non-zero bytes after the NUL terminator"))

    # 0xAC..0xAF: 4-character game code.
    game_raw = data[0xAC:0xB0]
    game_code = ascii_text(game_raw)
    record(game_code is not None and GAME_CODE_RE.fullmatch(game_code) is not None,
           "0xAC game code",
           f'"{game_code}"' if game_code else "empty" if not any(game_raw) else f"non-ASCII ({game_raw.hex()})")

    # 0xB0..0xB1: 2-character maker code.
    maker_raw = data[0xB0:0xB2]
    maker_code = ascii_text(maker_raw)
    record(maker_code is not None and MAKER_CODE_RE.fullmatch(maker_code) is not None,
           "0xB0 maker code",
           f'"{maker_code}"' if maker_code else "empty" if not any(maker_raw) else f"non-ASCII ({maker_raw.hex()})")

    # 0xB2: fixed value 0x96.
    fixed = data[0xB2]
    record(fixed == 0x96, "0xB2 fixed value", f"0x{fixed:02X} (expected 0x96)")

    # 0xBD: complement checksum.
    actual_check, expected_check = data[0xBD], expected_complement(data)
    record(actual_check == expected_check, "0xBD complement check",
           f"0x{actual_check:02X} (expected 0x{expected_check:02X})")

    # Remaining header fields, informational.
    unit, device, version = data[0xB3], data[0xB4], data[0xBC]
    reserved = data[0xB5:0xBC] + data[0xBE:0xC0]
    rows.append(("INFO", "0xB3 misc fields", f"unit=0x{unit:02X} device=0x{device:02X} version=0x{version:02X}"))
    if any(reserved):
        rows.append(("WARN", "0xB5 reserved bytes", "non-zero reserved bytes in header"))

    width = max(len(label) for _, label, _ in rows)
    for status, label, detail in rows:
        print(f"  [{status}] {label:<{width}} : {detail}")

    # Budgets against the 32 MiB cartridge address space.
    print(f"\nBudget (32 MiB = {MAX_ROM_BYTES:,} bytes):")
    print(f"  ROM   : {size:>11,} B  {size / MAX_ROM_BYTES * 100:6.3f}%")
    audio = audio_bytes_from_map(map_path) if map_path else None
    if audio is None:
        why = f"no audio objects found in {map_path}" if map_path else "map file not found"
        print(f"  Audio : {'n/a':>11}   {'':>6}  ({why}; pass --map FILE to measure)")
    else:
        print(f"  Audio : {audio:>11,} B  {audio / MAX_ROM_BYTES * 100:6.3f}%  (from {map_path})")
    print(f"  Free  : {max(0, MAX_ROM_BYTES - size):>11,} B  {max(0, MAX_ROM_BYTES - size) / MAX_ROM_BYTES * 100:6.3f}%")

    total_checks = sum(1 for status, _, _ in rows if status in ("PASS", "FAIL"))
    if failed:
        print(f"\nRESULT: FAIL ({failed} of {total_checks} header checks failed)")
        return False
    print(f"\nRESULT: PASS ({total_checks}/{total_checks} header checks passed)")
    return True


def main() -> None:
    parser = argparse.ArgumentParser(
        description="Validate a compiled GBA ROM header and print ROM/audio budgets.",
        epilog=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter,
    )
    parser.add_argument("rom", type=Path, help="compiled .gba ROM")
    parser.add_argument("--map", dest="map_path", type=Path,
                        help="GNU ld map file with audio object sizes (default: <rom>.map if present)")
    args = parser.parse_args()

    if not args.rom.is_file():
        print(f"error: ROM not found: {args.rom}", file=sys.stderr)
        sys.exit(1)
    if args.map_path is not None and not args.map_path.is_file():
        print(f"error: map file not found: {args.map_path}", file=sys.stderr)
        sys.exit(1)
    map_path = args.map_path or args.rom.with_suffix(".map")
    if not map_path.is_file():
        map_path = None
    try:
        ok = check_rom(args.rom, map_path)
    except OSError as exc:
        print(f"error: {exc}", file=sys.stderr)
        sys.exit(1)
    sys.exit(0 if ok else 1)


if __name__ == "__main__":
    main()

#!/usr/bin/env python3
"""Extract audio and font assets from a local Super Hexagon installation for GBA.

Outputs (gitignored under assets/extracted/):
  - assets/extracted/audio/music1.pcm .. music5.pcm   (s8 mono, 18157 Hz, padded to 304B frames)
  - assets/extracted/audio/<sfx>.pcm                  (s8 mono, 18157 Hz, padded to 16B)
  - assets/extracted/audio_manifest.h                 (extern symbols, lengths, inline accessors)
  - assets/extracted/audio_data.S                     (.section .rodata, 4-byte aligned .incbin)
  - assets/extracted/font_data.h                      (small 8x8 and large 16x16 font declarations)
  - assets/extracted/font_data.c                      (1bpp + GBA 4bpp tile glyphs & metrics)
"""

from __future__ import annotations

import argparse
import os
import re
import subprocess
import sys
from pathlib import Path

try:
    import numpy as np
except ImportError:
    np = None

try:
    from PIL import Image, ImageDraw, ImageFont
except ImportError:
    Image = ImageDraw = ImageFont = None

DEFAULT_GAME_DIR = Path.home() / ".local/share/Steam/steamapps/common/Super Hexagon"

# Exact GBA Direct Sound TRUE STEREO timing:
#   CPU_CLK = 16,777,216 Hz
#   Timer 0 reload = -627 (0xFD8D) -> sample rate = 16777216 / 627 = 26757.92 Hz
#   VBlank frame = 280,896 cycles -> 280896 / 627 = 448 samples/frame EXACT (28 x 16B FIFO bursts)
#   DirectSound A -> LEFT speaker, DirectSound B -> RIGHT speaker (full Hexagoner stereo panning!)
#   music5.dat is music3.dat reversed (+1.307s lead-in silence), streamed backwards at runtime!
GBA_SAMPLE_RATE = 26758
GBA_TIMER0_RELOAD = -627
GBA_SAMPLES_PER_FRAME = 448
SFX_PAD_BYTES = GBA_SAMPLES_PER_FRAME

MUSIC_FILES = [f"music{i}.dat" for i in range(1, 5)]

# Crisp pixel fallback glyphs for characters missing from bumpitup.ttf
# (bumpitup.ttf returns broken 448px-wide tofu boxes for these 6 ASCII codes).
FALLBACK_GLYPHS_5X5: dict[str, list[str]] = {
    "<": [
        "..##.",
        ".##..",
        "##...",
        ".##..",
        "..##.",
    ],
    ">": [
        ".##..",
        "..##.",
        "...##",
        "..##.",
        ".##..",
    ],
    "[": [
        "###..",
        "#....",
        "#....",
        "#....",
        "###..",
    ],
    "\\": [
        "#....",
        ".#...",
        "..#..",
        "...#.",
        "....#",
    ],
    "]": [
        "..###",
        "....#",
        "....#",
        "....#",
        "..###",
    ],
    "^": [
        "..#..",
        ".#.#.",
        "#...#",
        ".....",
        ".....",
    ],
}

MISSING_IN_BUMPITUP = set(FALLBACK_GLYPHS_5X5.keys())


def detect_ffmpeg_soxr() -> bool:
    try:
        out = subprocess.check_output(
            ["ffmpeg", "-buildconf"], stderr=subprocess.STDOUT, text=True
        )
        return "--enable-libsoxr" in out
    except (OSError, subprocess.CalledProcessError):
        return False


def decode_audio_f32(
    src: Path, *, is_music: bool, has_soxr: bool, channels: int = 1
) -> "list[float] | np.ndarray":
    if is_music:
        # Crisp Game Boy square-wave presence (+1.5 dB shelf @ 4 kHz) + clean 12.6 kHz anti-alias LP
        hp = "highpass=f=30:poles=2"
        eq = "treble=g=1.5:f=4000:width_type=q:width=0.7"
        lp = "lowpass=f=12600:poles=2"
        chain = f"{hp},{eq},{lp}"
    else:
        hp = "highpass=f=50:poles=1"
        lp = "lowpass=f=12200:poles=2"
        chain = f"{hp},{lp}"

    resampler = (
        f"aresample={GBA_SAMPLE_RATE}:resampler=soxr:precision=28"
        if has_soxr
        else f"aresample={GBA_SAMPLE_RATE}"
    )
    af = f"{chain},{resampler}"

    cmd = [
        "ffmpeg",
        "-v",
        "error",
        "-i",
        str(src),
        "-ac",
        str(channels),
        "-af",
        af,
        "-f",
        "f32le",
        "-acodec",
        "pcm_f32le",
        "pipe:1",
    ]
    raw = subprocess.check_output(cmd)
    if np is not None:
        arr = np.frombuffer(raw, dtype="<f4").copy()
        if channels == 2:
            return arr.reshape(-1, 2)
        return arr
    import array

    arr = array.array("f")
    arr.frombytes(raw)
    if sys.byteorder != "little":
        arr.byteswap()
    return arr.tolist()


def soft_limit_array(x, knee: float = 0.72, ceiling: float = 0.94):
    """Transparent soft-knee limiter: completely linear below `knee`, smooth tanh rolloff to `ceiling`."""
    ax = np.abs(x)
    over = ax > knee
    if not np.any(over):
        return x
    span = ceiling - knee
    out = x.copy()
    out[over] = np.sign(x[over]) * (knee + span * np.tanh((ax[over] - knee) / span))
    return out


def quantize_s8_pcm(
    samples, *, target_peak: float, max_gain: float, pad_to: int, seed: int,
    forced_gain: float | None = None, soft_knee: float | None = None,
) -> tuple[bytes, int, float, float]:
    """Normalize cleanly, apply optional transparent soft-knee limiter,
    2nd-order psychoacoustic error-feedback noise shaping, and pad.

    Returns (pcm_bytes, orig_len, rms_norm, peak_norm).
    """
    if np is not None:
        x = np.asarray(samples, dtype=np.float32)
        if x.size == 0:
            return b"", 0, 0.0, 0.0
        x = x - float(np.mean(x))
        if forced_gain is not None:
            gain = forced_gain
        else:
            peak = float(np.max(np.abs(x)))
            gain = min(target_peak / peak, max_gain) if peak > 1e-6 else 1.0
        x = x * gain
        if soft_knee is not None:
            x = soft_limit_array(x, knee=soft_knee, ceiling=target_peak)
        # 2nd-order error-feedback noise shaping (1.35*e1 - 0.45*e2: rock-stable + sharp highs!)
        rng = np.random.default_rng(seed)
        scaled = (x * 125.0).astype(np.float64)
        dither = (rng.random(scaled.size) - rng.random(scaled.size)) * 0.40
        n = scaled.size
        e1 = 0.0
        e2 = 0.0
        s_list = scaled.tolist()
        d_list = dither.tolist()
        out = bytearray(n)
        for i in range(n):
            v = s_list[i]
            if -0.18 < v < 0.18 and -0.18 < e1 < 0.18 and -0.18 < e2 < 0.18:
                iv = 0
                e2 = 0.0
                e1 = 0.0
            else:
                t = v + 1.35 * e1 - 0.45 * e2
                iv = int(round(t + d_list[i]))
                if iv > 127:
                    iv = 127
                elif iv < -127:
                    iv = -127
                err = t - iv
                if err > 1.5:
                    err = 1.5
                elif err < -1.5:
                    err = -1.5
                e2 = e1
                e1 = err
            out[i] = iv & 0xFF
        orig_len = n
        rem = orig_len % pad_to
        if rem != 0:
            out.extend(b"\x00" * (pad_to - rem))
        q = np.frombuffer(out, dtype=np.int8)
        qf = q[:orig_len].astype(np.float32) / 127.0
        rms = float(np.sqrt(np.mean(qf ** 2)))
        qpeak = float(np.max(np.abs(qf)))
        return bytes(out), orig_len, rms, qpeak

    import math
    import random

    if not samples:
        return b"", 0, 0.0, 0.0
    mean = sum(samples) / len(samples)
    x = [s - mean for s in samples]
    peak = max(abs(s) for s in x)
    gain = min(target_peak / peak, max_gain) if peak > 1e-6 else 1.0
    norm_div = math.tanh(1.05)
    rng = random.Random(seed)
    out = bytearray()
    sq_sum = 0.0
    max_abs = 0
    for s in x:
        v = math.tanh(s * gain * 1.05) / norm_div
        sv = v * 127.0
        if abs(sv) > 0.25:
            sv += (rng.random() - rng.random()) * 0.35
        iv = max(-127, min(127, int(round(sv))))
        out.append(iv & 0xFF)
        sq_sum += (iv / 127.0) ** 2
        if abs(iv) > max_abs:
            max_abs = abs(iv)
    orig_len = len(out)
    rem = orig_len % pad_to
    if rem != 0:
        out.extend(b"\x00" * (pad_to - rem))
    rms = math.sqrt(sq_sum / orig_len)
    return bytes(out), orig_len, rms, max_abs / 127.0


def c_ident(name: str) -> str:
    return re.sub(r"[^a-zA-Z0-9_]", "_", name)


def render_glyph_bitmap(
    font,
    ch: str,
    cell_w: int,
    cell_h: int,
    *,
    scale_fallback: int,
    pad_top: int,
) -> list[list[int]]:
    """Return cell_h x cell_w matrix of 0/1 pixels, centered horizontally."""
    grid = [[0] * cell_w for _ in range(cell_h)]

    if ch == " ":
        return grid

    if ch in MISSING_IN_BUMPITUP or font is None:
        pat = FALLBACK_GLYPHS_5X5.get(ch)
        if pat:
            ph = len(pat) * scale_fallback
            pw = len(pat[0]) * scale_fallback
            ox = (cell_w - pw) // 2
            oy = (cell_h - ph) // 2
            for ry, row in enumerate(pat):
                for rx, px in enumerate(row):
                    if px == "#":
                        for sy in range(scale_fallback):
                            for sx in range(scale_fallback):
                                yy = oy + ry * scale_fallback + sy
                                xx = ox + rx * scale_fallback + sx
                                if 0 <= yy < cell_h and 0 <= xx < cell_w:
                                    grid[yy][xx] = 1
        return grid

    # Render generously to find exact inked bounding box, then place crisply.
    tmp_w = cell_w * 2
    tmp_h = cell_h * 2
    img = Image.new("L", (tmp_w, tmp_h), 0)
    draw = ImageDraw.Draw(img)
    draw.fontmode = "1"
    draw.text((2, 2), ch, fill=255, font=font)

    bbox = img.getbbox()
    if bbox is None:
        return grid

    bx0, by0, bx1, by1 = bbox
    gw = bx1 - bx0
    gh = by1 - by0

    # Clamp into cell if slightly oversized, otherwise center cleanly.
    cropped = img.crop(bbox)
    if gw > cell_w or gh > cell_h:
        cropped = cropped.resize((min(gw, cell_w), min(gh, cell_h)), Image.Resampling.NEAREST)
        gw, gh = cropped.size

    # Keep punctuation like '.' and ',' seated nicely near baseline.
    ascent, _ = font.getmetrics()
    if ch in ".,_":
        oy = min(cell_h - gh, max(0, pad_top + ascent - gh))
    elif ch in "'-":
        oy = (cell_h - gh) // 2
    else:
        oy = max(0, min(cell_h - gh, (cell_h - gh) // 2))

    # Avoid merging dots in ':' for small glyphs.
    if ch == ":" and cell_h == 8:
        ox = (cell_w - 2) // 2
        for dx in (0, 1):
            grid[2][ox + dx] = 1
            grid[5][ox + dx] = 1
        return grid

    ox = (cell_w - gw) // 2
    px_data = cropped.load()
    for y in range(gh):
        for x in range(gw):
            if px_data[x, y] > 127:
                yy = oy + y
                xx = ox + x
                if 0 <= yy < cell_h and 0 <= xx < cell_w:
                    grid[yy][xx] = 1
    return grid


def glyph_metrics(grid: list[list[int]], ch: str, cell_w: int, *, space_adv: int, gap: int) -> tuple[int, int, int]:
    """Return (min_x, ink_width, advance) for a rendered glyph cell."""
    if ch == " ":
        return 0, 0, space_adv
    min_x = cell_w
    max_x = -1
    for row in grid:
        for x, v in enumerate(row):
            if v:
                if x < min_x:
                    min_x = x
                if x > max_x:
                    max_x = x
    if max_x < min_x:
        return 0, 0, space_adv
    ink_w = max_x - min_x + 1
    adv = min(cell_w, ink_w + gap)
    return min_x, ink_w, adv


def pack_tile_4bpp(grid: list[list[int]], x0: int, y0: int, fg_index: int = 1) -> list[int]:
    """Pack an 8x8 region into 32 bytes of GBA 4bpp tile data (low nibble = left px)."""
    out = []
    for y in range(8):
        for x in range(0, 8, 2):
            p0 = fg_index if grid[y0 + y][x0 + x] else 0
            p1 = fg_index if grid[y0 + y][x0 + x + 1] else 0
            out.append((p0 & 0x0F) | ((p1 & 0x0F) << 4))
    return out


def pack_glyph_1bpp_8(grid: list[list[int]]) -> list[int]:
    rows = []
    for y in range(8):
        b = 0
        for x in range(8):
            if grid[y][x]:
                b |= 1 << (7 - x)
        rows.append(b)
    return rows


def pack_glyph_1bpp_16(grid: list[list[int]]) -> list[int]:
    rows = []
    for y in range(16):
        w = 0
        for x in range(16):
            if grid[y][x]:
                w |= 1 << (15 - x)
        rows.append(w)
    return rows


def format_bytes_c(data: list[int], indent: str = "    ", per_line: int = 16) -> str:
    lines = []
    for i in range(0, len(data), per_line):
        chunk = ", ".join(f"0x{b:02X}" for b in data[i : i + per_line])
        lines.append(f"{indent}{chunk},")
    return "\n".join(lines)


def format_words_c(data: list[int], indent: str = "    ", per_line: int = 8) -> str:
    lines = []
    for i in range(0, len(data), per_line):
        chunk = ", ".join(f"0x{w:04X}" for w in data[i : i + per_line])
        lines.append(f"{indent}{chunk},")
    return "\n".join(lines)


def extract_fonts(font_path: Path, out_dir: Path) -> dict[str, int]:
    if Image is None:
        raise RuntimeError(
            "Pillow is required to rasterize bumpitup.ttf (install python3-pillow)."
        )
    if not font_path.is_file():
        raise FileNotFoundError(f"Font not found: {font_path}")

    small_font = ImageFont.truetype(str(font_path), 5)
    large_font = ImageFont.truetype(str(font_path), 12)

    first_char = 32
    last_char = 95
    count = last_char - first_char + 1

    small_1bpp: list[list[int]] = []
    small_4bpp: list[list[int]] = []
    small_minx: list[int] = []
    small_width: list[int] = []
    small_adv: list[int] = []

    large_1bpp: list[list[int]] = []
    large_4bpp: list[list[int]] = []
    large_minx: list[int] = []
    large_width: list[int] = []
    large_adv: list[int] = []

    for code in range(first_char, last_char + 1):
        ch = chr(code)

        # Small 8x8 glyph (1 4bpp tile = 32 bytes)
        gs = render_glyph_bitmap(small_font, ch, 8, 8, scale_fallback=1, pad_top=1)
        small_1bpp.append(pack_glyph_1bpp_8(gs))
        small_4bpp.append(pack_tile_4bpp(gs, 0, 0, fg_index=1))
        smx, sw, sadv = glyph_metrics(gs, ch, 8, space_adv=4, gap=1)
        small_minx.append(smx)
        small_width.append(sw)
        small_adv.append(sadv)

        # Large 16x16 glyph (4 4bpp tiles in OBJ 2x2 order: TL, TR, BL, BR = 128 bytes)
        gl = render_glyph_bitmap(large_font, ch, 16, 16, scale_fallback=2, pad_top=2)
        large_1bpp.append(pack_glyph_1bpp_16(gl))
        tiles_l = (
            pack_tile_4bpp(gl, 0, 0, fg_index=1)
            + pack_tile_4bpp(gl, 8, 0, fg_index=1)
            + pack_tile_4bpp(gl, 0, 8, fg_index=1)
            + pack_tile_4bpp(gl, 8, 8, fg_index=1)
        )
        large_4bpp.append(tiles_l)
        lmx, lw, ladv = glyph_metrics(gl, ch, 16, space_adv=8, gap=2)
        large_minx.append(lmx)
        large_width.append(lw)
        large_adv.append(ladv)

    header = f"""#ifndef FONT_DATA_H
#define FONT_DATA_H

#include <stdint.h>

/* Generated from bumpitup.ttf by tools/extract_assets.py. Do not edit. */

#define FONT_FIRST_CHAR     {first_char}
#define FONT_LAST_CHAR      {last_char}
#define FONT_GLYPH_COUNT    {count}

#define FONT_SMALL_W        8
#define FONT_SMALL_H        8
#define FONT_SMALL_TILE_BYTES 32

#define FONT_LARGE_W        16
#define FONT_LARGE_H        16
#define FONT_LARGE_TILE_BYTES 128

/* 1bpp MSB-first row bitmaps (ideal for Mode 4 framebuffer rendering). */
extern const uint8_t  font_small_1bpp[FONT_GLYPH_COUNT][8];
extern const uint16_t font_large_1bpp[FONT_GLYPH_COUNT][16];

/* GBA-native 4bpp tile data (fg=index 1, bg=index 0 transparent).
 * Small: 1 tile (8x8 = 32B) per glyph.
 * Large: 4 tiles (16x16 = 128B) per glyph in OBJ 2x2 order: TL, TR, BL, BR.
 */
extern const uint8_t  font_small_4bpp[FONT_GLYPH_COUNT][FONT_SMALL_TILE_BYTES];
extern const uint8_t  font_large_4bpp[FONT_GLYPH_COUNT][FONT_LARGE_TILE_BYTES];

/* Per-glyph horizontal metrics for optional proportional spacing. */
extern const uint8_t  font_small_minx[FONT_GLYPH_COUNT];
extern const uint8_t  font_small_width[FONT_GLYPH_COUNT];
extern const uint8_t  font_small_advance[FONT_GLYPH_COUNT];

extern const uint8_t  font_large_minx[FONT_GLYPH_COUNT];
extern const uint8_t  font_large_width[FONT_GLYPH_COUNT];
extern const uint8_t  font_large_advance[FONT_GLYPH_COUNT];

/* Map ASCII character to glyph index [0..FONT_GLYPH_COUNT-1].
 * Lowercase 'a'..'z' maps to uppercase 'A'..'Z'; unknown chars map to space (0).
 */
static inline unsigned int font_char_index(char c) {{
    unsigned char uc = (unsigned char)c;
    if (uc >= 'a' && uc <= 'z') {{
        uc = (unsigned char)(uc - ('a' - 'A'));
    }}
    if (uc < FONT_FIRST_CHAR || uc > FONT_LAST_CHAR) {{
        return 0u;
    }}
    return (unsigned int)(uc - FONT_FIRST_CHAR);
}}

#endif /* FONT_DATA_H */
"""

    c_parts = [
        '#include "font_data.h"\n',
        "/* Generated from bumpitup.ttf by tools/extract_assets.py. Do not edit. */\n",
        "\nconst uint8_t font_small_1bpp[FONT_GLYPH_COUNT][8] = {\n",
    ]
    for idx, rows in enumerate(small_1bpp):
        ch = chr(first_char + idx)
        label = "'\\''" if ch == "'" else ("'\\\\'" if ch == "\\" else f"'{ch}'")
        c_parts.append(f"    {{ {', '.join(f'0x{b:02X}' for b in rows)} }}, /* {first_char + idx:2d} {label} */\n")
    c_parts.append("};\n\nconst uint16_t font_large_1bpp[FONT_GLYPH_COUNT][16] = {\n")
    for idx, rows in enumerate(large_1bpp):
        ch = chr(first_char + idx)
        label = "'\\''" if ch == "'" else ("'\\\\'" if ch == "\\" else f"'{ch}'")
        c_parts.append(f"    {{ /* {first_char + idx:2d} {label} */\n")
        c_parts.append(format_words_c(rows, indent="        ", per_line=8) + "\n")
        c_parts.append("    },\n")
    c_parts.append("};\n\n__attribute__((aligned(4)))\nconst uint8_t font_small_4bpp[FONT_GLYPH_COUNT][FONT_SMALL_TILE_BYTES] = {\n")
    for idx, tiles in enumerate(small_4bpp):
        ch = chr(first_char + idx)
        label = "'\\''" if ch == "'" else ("'\\\\'" if ch == "\\" else f"'{ch}'")
        c_parts.append(f"    {{ /* {first_char + idx:2d} {label} */\n")
        c_parts.append(format_bytes_c(tiles, indent="        ", per_line=16) + "\n")
        c_parts.append("    },\n")
    c_parts.append("};\n\n__attribute__((aligned(4)))\nconst uint8_t font_large_4bpp[FONT_GLYPH_COUNT][FONT_LARGE_TILE_BYTES] = {\n")
    for idx, tiles in enumerate(large_4bpp):
        ch = chr(first_char + idx)
        label = "'\\''" if ch == "'" else ("'\\\\'" if ch == "\\" else f"'{ch}'")
        c_parts.append(f"    {{ /* {first_char + idx:2d} {label} */\n")
        c_parts.append(format_bytes_c(tiles, indent="        ", per_line=16) + "\n")
        c_parts.append("    },\n")
    c_parts.append("};\n\n")

    def emit_u8_array(name: str, vals: list[int]) -> str:
        lines = [f"const uint8_t {name}[FONT_GLYPH_COUNT] = {{"]
        for i in range(0, len(vals), 16):
            lines.append("    " + ", ".join(str(v) for v in vals[i : i + 16]) + ",")
        lines.append("};\n")
        return "\n".join(lines) + "\n"

    c_parts.append(emit_u8_array("font_small_minx", small_minx))
    c_parts.append(emit_u8_array("font_small_width", small_width))
    c_parts.append(emit_u8_array("font_small_advance", small_adv))
    c_parts.append(emit_u8_array("font_large_minx", large_minx))
    c_parts.append(emit_u8_array("font_large_width", large_width))
    c_parts.append(emit_u8_array("font_large_advance", large_adv))

    (out_dir / "font_data.h").write_text(header, encoding="utf-8")
    (out_dir / "font_data.c").write_text("".join(c_parts), encoding="utf-8")

    return {
        "small_1bpp": count * 8,
        "large_1bpp": count * 32,
        "small_4bpp": count * 32,
        "large_4bpp": count * 128,
        "metrics": count * 6,
    }


def extract_audio(data_dir: Path, out_dir: Path, repo_root: Path) -> dict[str, int]:
    audio_dir = out_dir / "audio"
    audio_dir.mkdir(parents=True, exist_ok=True)
    has_soxr = detect_ffmpeg_soxr()
    print(f"ffmpeg libsoxr: {'yes' if has_soxr else 'no (using default resampler)'}")

    music_entries = []
    music_total = 0
    for idx, fname in enumerate(MUSIC_FILES, start=1):
        src = data_dir / "music" / fname
        if not src.is_file():
            raise FileNotFoundError(f"Music file not found: {src}")
        # Decode TRUE STEREO (preserves Hexagoner L/R Game Boy panning & removes mono phase cancel!)
        stereo = decode_audio_f32(src, is_music=True, has_soxr=has_soxr, channels=2)
        left = stereo[:, 0]
        right = stereo[:, 1]
        # Shared stereo gain matched to target RMS (-14.0 dBFS) with gentle soft-knee limiting
        # so music1..4 stay loud, consistent, and preserve 100% of L/R panning balance!
        left_c = left - float(np.mean(left))
        right_c = right - float(np.mean(right))
        rms_lr = float(np.sqrt(0.5 * (np.mean(left_c ** 2) + np.mean(right_c ** 2))))
        peak_lr = float(max(np.max(np.abs(left_c)), np.max(np.abs(right_c))))
        rms_gain = (0.20 / rms_lr) if rms_lr > 1e-6 else 1.0
        shared_gain = min(rms_gain, 2.2) if peak_lr > 1e-6 else 1.0
        pcm_l, orig_len, rms_l, peak_l = quantize_s8_pcm(
            left_c,
            target_peak=0.94,
            max_gain=2.2,
            pad_to=GBA_SAMPLES_PER_FRAME,
            seed=100 + idx * 2,
            forced_gain=shared_gain,
            soft_knee=0.70,
        )
        pcm_r, _orig_r, rms_r, peak_r = quantize_s8_pcm(
            right_c,
            target_peak=0.94,
            max_gain=2.2,
            pad_to=GBA_SAMPLES_PER_FRAME,
            seed=101 + idx * 2,
            forced_gain=shared_gain,
            soft_knee=0.70,
        )
        out_l = audio_dir / f"music{idx}_l.pcm"
        out_r = audio_dir / f"music{idx}_r.pcm"
        out_l.write_bytes(pcm_l)
        out_r.write_bytes(pcm_r)
        sym_l = f"audio_music{idx}_l"
        sym_r = f"audio_music{idx}_r"
        macro = f"AUDIO_MUSIC{idx}"
        rel_l = out_l.relative_to(repo_root).as_posix()
        rel_r = out_r.relative_to(repo_root).as_posix()
        music_entries.append((f"music{idx}", sym_l, sym_r, macro, rel_l, rel_r, len(pcm_l), orig_len))
        music_total += len(pcm_l) + len(pcm_r)
        print(
            f"  [music] {fname:12s} -> L+R stereo "
            f"{len(pcm_l)*2:8d} B ({orig_len / GBA_SAMPLE_RATE:6.2f}s)  "
            f"rms=({rms_l:.3f},{rms_r:.3f}) peak=({peak_l:.3f},{peak_r:.3f})"
        )

    sfx_dir = data_dir / "sounds"
    sfx_files = sorted(sfx_dir.glob("*.ogg"))
    if not sfx_files:
        raise FileNotFoundError(f"No SFX .ogg files found in: {sfx_dir}")

    sfx_entries = []
    sfx_total = 0
    for idx, src in enumerate(sfx_files):
        stem = src.stem
        ident = c_ident(stem)
        raw = decode_audio_f32(src, is_music=False, has_soxr=has_soxr, channels=1)
        # Preserve original PC relative SFX loudness instead of peak-boosting quiet clips
        # (prevents rankup/start/die/menuselect from drowning out music or clipping the mixer).
        raw_c = raw - float(np.mean(raw)) if np is not None else raw
        sfx_gain = 0.88
        if np is not None:
            raw_pk = float(np.max(np.abs(raw_c))) if raw_c.size else 0.0
            if raw_pk * sfx_gain > 0.82:
                sfx_gain = 0.82 / raw_pk
        pcm, orig_len, rms, peak = quantize_s8_pcm(
            raw_c,
            target_peak=0.80,  # headroom for dual-SFX + music mixing without hard clipping
            max_gain=1.0,
            pad_to=SFX_PAD_BYTES,
            seed=1000 + idx,
            forced_gain=sfx_gain if np is not None else None,
            soft_knee=0.66 if np is not None else None,
        )
        out_name = f"{stem}.pcm"
        out_path = audio_dir / out_name
        out_path.write_bytes(pcm)
        sym = f"audio_sfx_{ident}"
        macro = f"AUDIO_SFX_{ident.upper()}"
        enum_name = f"SFX_{ident.upper()}"
        rel_path = out_path.relative_to(repo_root).as_posix()
        sfx_entries.append((stem, sym, macro, enum_name, rel_path, len(pcm), orig_len))
        sfx_total += len(pcm)
        print(
            f"  [sfx]   {src.name:18s} -> {out_name:18s}  "
            f"{len(pcm):6d} B (orig {orig_len:6d}, {orig_len / GBA_SAMPLE_RATE:4.2f}s)  "
            f"rms={rms:.3f} peak={peak:.3f}"
        )

    # Emit audio_data.S (.section .rodata, 4-byte aligned, .incbin)
    asm_lines = [
        "/* Generated by tools/extract_assets.py. Do not edit. */",
        "/* Assemble from repository root so .incbin paths resolve cleanly. */",
        "",
        "    .section .rodata",
        "",
    ]
    for _name, sym_l, sym_r, _macro, rel_l, rel_r, length, _orig in music_entries:
        asm_lines += [
            "    .balign 4",
            f"    .global {sym_l}",
            f"    .global {sym_l}_end",
            f"    .type {sym_l}, %object",
            f"{sym_l}:",
            f'    .incbin "{rel_l}"',
            f"{sym_l}_end:",
            f"    .size {sym_l}, {length}",
            "",
            "    .balign 4",
            f"    .global {sym_r}",
            f"    .global {sym_r}_end",
            f"    .type {sym_r}, %object",
            f"{sym_r}:",
            f'    .incbin "{rel_r}"',
            f"{sym_r}_end:",
            f"    .size {sym_r}, {length}",
            "",
        ]
    for _name, sym, _macro, _enum, rel_path, length, _orig in sfx_entries:
        asm_lines += [
            "    .balign 4",
            f"    .global {sym}",
            f"    .global {sym}_end",
            f"    .type {sym}, %object",
            f"{sym}:",
            f'    .incbin "{rel_path}"',
            f"{sym}_end:",
            f"    .size {sym}, {length}",
            "",
        ]
    (out_dir / "audio_data.S").write_text("\n".join(asm_lines), encoding="utf-8")

    # Emit audio_manifest.h
    h_lines = [
        "#ifndef AUDIO_MANIFEST_H",
        "#define AUDIO_MANIFEST_H",
        "",
        "#include <stdint.h>",
        "",
        "/* Generated by tools/extract_assets.py. Do not edit. */",
        "",
        f"#define AUDIO_SAMPLE_RATE       {GBA_SAMPLE_RATE}u",
        f"#define AUDIO_TIMER0_RELOAD     ({GBA_TIMER0_RELOAD})",
        f"#define AUDIO_SAMPLES_PER_FRAME {GBA_SAMPLES_PER_FRAME}u",
        f"#define AUDIO_MUSIC_COUNT       {len(music_entries)}u",
        f"#define AUDIO_SFX_COUNT         {len(sfx_entries)}u",
        "",
        "typedef struct {",
        "    const char   *name;",
        "    const int8_t *data;     /* Left channel (or mono for SFX) */",
        "    const int8_t *data_r;   /* Right channel (NULL for mono SFX) */",
        "    uint32_t      len;      /* padded per-channel byte/sample length (x448) */",
        "    uint32_t      orig_len; /* unpadded sample count */",
        "} AudioClip;",
        "",
        "typedef enum {",
    ]
    for idx, (_name, _sl, _sr, _macro, _rl, _rr, _len, _orig) in enumerate(music_entries):
        h_lines.append(f"    MUSIC_{idx + 1} = {idx},")
    h_lines += [
        f"    MUSIC_COUNT = {len(music_entries)}",
        "} MusicId;",
        "",
        "typedef enum {",
    ]
    for idx, (_name, _sym, _macro, enum_name, _rel, _len, _orig) in enumerate(sfx_entries):
        h_lines.append(f"    {enum_name} = {idx},")
    h_lines += [
        f"    SFX_COUNT = {len(sfx_entries)}",
        "} SfxId;",
        "",
        f"/* Planar stereo music tracks (signed 8-bit PCM @ {GBA_SAMPLE_RATE} Hz in ROM .rodata) */",
    ]
    for _name, sym_l, sym_r, macro, _rl, _rr, length, orig in music_entries:
        h_lines += [
            f"extern const int8_t {sym_l}[];",
            f"extern const int8_t {sym_l}_end[];",
            f"extern const int8_t {sym_r}[];",
            f"extern const int8_t {sym_r}_end[];",
            f"#define {macro}_LEN      {length}u",
            f"#define {macro}_ORIG_LEN {orig}u",
            f"#define {macro}_FRAMES   {length // GBA_SAMPLES_PER_FRAME}u",
        ]
    h_lines += [
        "",
        f"/* Mono sound effects (signed 8-bit PCM @ {GBA_SAMPLE_RATE} Hz in ROM .rodata) */",
    ]
    for _name, sym, macro, _enum, _rel, length, orig in sfx_entries:
        h_lines += [
            f"extern const int8_t {sym}[];",
            f"extern const int8_t {sym}_end[];",
            f"#define {macro}_LEN      {length}u",
            f"#define {macro}_ORIG_LEN {orig}u",
        ]

    h_lines += [
        "",
        "static inline AudioClip audio_get_music(int id) {",
        "    switch (id) {",
    ]
    for idx, (name, sym_l, sym_r, macro, _rl, _rr, _len, _orig) in enumerate(music_entries):
        h_lines.append(
            f'        case MUSIC_{idx + 1}: {{ AudioClip c = {{ "{name}", {sym_l}, {sym_r}, {macro}_LEN, {macro}_ORIG_LEN }}; return c; }}'
        )
    h_lines += [
        "        default: { AudioClip c = { 0, 0, 0, 0u, 0u }; return c; }",
        "    }",
        "}",
        "",
        "static inline AudioClip audio_get_sfx(int id) {",
        "    switch (id) {",
    ]
    for name, sym, macro, enum_name, _rel, _len, _orig in sfx_entries:
        h_lines.append(
            f'        case {enum_name}: {{ AudioClip c = {{ "{name}", {sym}, 0, {macro}_LEN, {macro}_ORIG_LEN }}; return c; }}'
        )
    h_lines += [
        "        default: { AudioClip c = { 0, 0, 0, 0u, 0u }; return c; }",
        "    }",
        "}",
        "",
        "#endif /* AUDIO_MANIFEST_H */",
        "",
    ]
    (out_dir / "audio_manifest.h").write_text("\n".join(h_lines), encoding="utf-8")

    return {
        "music_bytes": music_total,
        "music_count": len(music_entries),
        "sfx_bytes": sfx_total,
        "sfx_count": len(sfx_entries),
    }


def resolve_data_dir(path: Path) -> Path:
    """Accept either a Super Hexagon install dir (with data/) or the data/ dir itself."""
    if (path / "data" / "music").is_dir():
        return path / "data"
    if (path / "music").is_dir():
        return path
    return path / "data"


def extract_beat_tables(data_dir: Path, out_dir: Path) -> int:
    """Compute 60Hz beat-pulse envelopes directly from data/music/music1..3.dat!

    Works on ANY build/platform of Super Hexagon (no Linux/Windows binary required).
    Matches the original envelope shapes & exact GBA frame cadence (448 samples/frame):
      - song1 (Courtesy):    0..80 kick+full-band envelope
      - song2 (Otis):        0..60 (orig 100 * 0.6) bass-weighted envelope
      - song3 (Focus):       0..100 punchy envelope
      - song4 (The Void):    exact 30..60..30 triangle wave (0.0 diff vs original)
      - song5 (Ending):      78 silent frames + reversed song3 (exact rev-music3 match)
    """
    music_dir = data_dir / "music"
    specs = [
        ("song1", "music1.dat", 80.0, 0.45, 0.55),
        ("song2", "music2.dat", 60.0, 0.70, 0.30),
        ("song3", "music3.dat", 100.0, 0.45, 0.55),
    ]

    tables: list[tuple[str, list[int]]] = []
    song3_vals: list[int] = [0]

    for name, fname, out_max, w_bass, w_full in specs:
        src = music_dir / fname
        if not src.is_file():
            raise FileNotFoundError(f"Music file not found: {src}")
        if np is not None:
            raw_full = subprocess.check_output([
                "ffmpeg", "-v", "error", "-i", str(src),
                "-ac", "1", "-ar", str(GBA_SAMPLE_RATE), "-f", "f32le", "-"
            ])
            raw_bass = subprocess.check_output([
                "ffmpeg", "-v", "error", "-i", str(src),
                "-ac", "1", "-ar", str(GBA_SAMPLE_RATE),
                "-af", "lowpass=f=320:poles=2", "-f", "f32le", "-"
            ])
            xf = np.frombuffer(raw_full, dtype="<f4")
            xb = np.frombuffer(raw_bass, dtype="<f4")
            n = min(len(xf), len(xb)) // GBA_SAMPLES_PER_FRAME
            hop = GBA_SAMPLES_PER_FRAME
            rf = np.sqrt(np.mean(xf[:n * hop].reshape(n, hop) ** 2, axis=1))
            rb = np.sqrt(np.mean(xb[:n * hop].reshape(n, hop) ** 2, axis=1))
            pf = float(np.percentile(rf, 99.5)) + 1e-6
            pb = float(np.percentile(rb, 99.5)) + 1e-6
            env = np.clip(w_bass * (rb / pb) + w_full * (rf / pf), 0.0, 1.0)
            # Slight dynamic curve so kick hits pop cleanly without flatlining
            env = np.power(env, 1.15) * out_max
            out_vals = [int(max(0, min(255, round(v)))) for v in env.tolist()]
        else:
            out_vals = [20]
        if name == "song3":
            song3_vals = out_vals
        tables.append((name, out_vals))
        print(f"  [beat]  {name}: {len(out_vals):5d} frames (max={max(out_vals)}, audio-derived)")

    # song4 (The Void): exact 30..60..30 triangle wave (60-frame period)
    tri_len = len(song3_vals)
    song4_vals = [30 + (k % 60 if (k % 60) <= 30 else 60 - (k % 60)) for k in range(tri_len)]
    tables.append(("song4", song4_vals))
    print(f"  [beat]  song4: {len(song4_vals):5d} frames (exact 30..60 triangle)")

    # song5 (Secret Ending): 78 silent lead-in frames + reversed song3
    song5_vals = [0] * 78 + list(reversed(song3_vals))
    tables.append(("song5", song5_vals))
    print(f"  [beat]  song5: {len(song5_vals):5d} frames (78 lead-in + rev song3)")

    h_lines = [
        "#ifndef BEAT_DATA_H",
        "#define BEAT_DATA_H",
        "#include <stdint.h>",
        "/* 60Hz beat-pulse envelopes derived directly from the music files. Do not edit. */",
        "",
    ]
    for name, vals in tables:
        h_lines.append(f"extern const uint8_t g_beat_{name}[{len(vals)}];")
        h_lines.append(f"#define BEAT_{name.upper()}_LEN {len(vals)}u")
    h_lines += [
        "",
        "static inline uint8_t beat_get_raw(int track_1to5, uint32_t idx) {",
        "    switch (track_1to5) {",
    ]
    for i, (name, _vals) in enumerate(tables, start=1):
        h_lines.append(f"        case {i}: return g_beat_{name}[idx % BEAT_{name.upper()}_LEN];")
    h_lines += [
        "        default: return 0;",
        "    }",
        "}",
        "#endif /* BEAT_DATA_H */",
        "",
    ]
    (out_dir / "beat_data.h").write_text("\n".join(h_lines), encoding="utf-8")

    c_parts = ['#include "beat_data.h"\n\n']
    total = 0
    for name, vals in tables:
        total += len(vals)
        c_parts.append(f"const uint8_t g_beat_{name}[{len(vals)}] = {{\n")
        for i in range(0, len(vals), 24):
            c_parts.append("    " + ",".join(str(v) for v in vals[i : i + 24]) + ",\n")
        c_parts.append("};\n\n")
    (out_dir / "beat_data.c").write_text("".join(c_parts), encoding="utf-8")
    return total


def main() -> int:
    parser = argparse.ArgumentParser(
        description="Extract Super Hexagon audio and font assets for GBA."
    )
    parser.add_argument(
        "game_dir",
        nargs="?",
        default=os.environ.get("SUPER_HEXAGON_DIR", str(DEFAULT_GAME_DIR)),
        help="Path to Super Hexagon installation (env: SUPER_HEXAGON_DIR)",
    )
    parser.add_argument(
        "--out-dir",
        default=None,
        help="Output directory (default: <repo>/assets/extracted)",
    )
    args = parser.parse_args()

    repo_root = Path(__file__).resolve().parent.parent
    game_dir = Path(args.game_dir)
    out_dir = Path(args.out_dir) if args.out_dir else (repo_root / "assets" / "extracted")
    out_dir.mkdir(parents=True, exist_ok=True)

    if not game_dir.is_dir():
        print(f"ERROR: Super Hexagon directory not found: {game_dir}", file=sys.stderr)
        return 1

    data_dir = resolve_data_dir(game_dir)
    if not (data_dir / "music").is_dir() or not (data_dir / "sounds").is_dir():
        print(
            f"ERROR: Could not find music/ and sounds/ under {game_dir} or {data_dir}",
            file=sys.stderr,
        )
        return 1

    print(f"Assets: {data_dir}")
    print(f"Output: {out_dir}")
    print("\n--- Audio Extraction ---")
    audio_stats = extract_audio(data_dir, out_dir, repo_root)

    print("\n--- Font Rasterization ---")
    font_path = data_dir / "fonts" / "bumpitup.ttf"
    font_stats = extract_fonts(font_path, out_dir)
    font_total = sum(font_stats.values())
    for k, v in font_stats.items():
        print(f"  [font]  {k:12s}: {v:6d} B")

    print("\n--- Beat-Pulse Table Generation (audio-derived) ---")
    beat_total = extract_beat_tables(data_dir, out_dir)

    grand_total = audio_stats["music_bytes"] + audio_stats["sfx_bytes"] + font_total + beat_total
    limit_bytes = 31 * 1024 * 1024

    print("\n--- Summary ---")
    print(
        f"  Music ({audio_stats['music_count']} stereo): "
        f"{audio_stats['music_bytes']:10d} B ({audio_stats['music_bytes'] / (1024*1024):.2f} MiB)"
    )
    print(
        f"  SFX   ({audio_stats['sfx_count']:2d} clips):  "
        f"{audio_stats['sfx_bytes']:10d} B ({audio_stats['sfx_bytes'] / 1024:.2f} KiB)"
    )
    print(
        f"  Fonts (2 sizes):  "
        f"{font_total:10d} B ({font_total / 1024:.2f} KiB)"
    )
    print(
        f"  TOTAL ASSETS:     "
        f"{grand_total:10d} B ({grand_total / (1024*1024):.2f} MiB / 31.00 MiB budget)"
    )

    if grand_total >= limit_bytes:
        print("ERROR: Extracted assets exceed 31 MiB budget!", file=sys.stderr)
        return 2

    return 0


if __name__ == "__main__":
    raise SystemExit(main())

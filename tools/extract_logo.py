#!/usr/bin/env python3
"""
Extract crisp, PC-proportioned SUPER / HEXAGON title logo bitmaps from
the local Steam bumpitup.ttf font as ultra-fast RLE spans (y, x0, x1) into
assets/extracted/logo_data.h (gitignored).
"""
import os
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont

REPO = Path(__file__).resolve().parent.parent
DEFAULT_GAME_DIR = Path.home() / ".local/share/Steam/steamapps/common/Super Hexagon"
GAME_DIR = Path(os.environ.get("SUPER_HEXAGON_DIR", str(DEFAULT_GAME_DIR)))
FONT_PATH = (
    GAME_DIR / "data" / "fonts" / "bumpitup.ttf"
    if (GAME_DIR / "data" / "fonts" / "bumpitup.ttf").is_file()
    else GAME_DIR / "fonts" / "bumpitup.ttf"
)
OUT_PATH = REPO / "assets" / "extracted" / "logo_data.h"

def render_word(word: str, target_w: int, target_h: int, spacing: int) -> Image.Image:
    f = ImageFont.truetype(str(FONT_PATH), 24)
    widths = []
    glyphs = []
    for ch in word:
        im = Image.new("L", (40, 36), 0)
        ImageDraw.Draw(im).text((2, 2), ch, fill=255, font=f)
        bb = im.getbbox()
        g = im.crop(bb) if bb else Image.new("L", (16, 24), 0)
        if ch == "X":
            gw, gh = g.size
            for y in range(gh):
                t = abs(y - (gh - 1) / 2.0) / (gh / 2.0)
                if t > 0.35:
                    for x in range(int(gw * 0.34), int(gw * 0.66)):
                        g.putpixel((x, y), 0)
        glyphs.append(g)
        widths.append(g.size[0])
    total_w = sum(widths) + spacing * (len(word) - 1)
    max_h = max(g.size[1] for g in glyphs)
    canvas = Image.new("L", (total_w, max_h), 0)
    x = 0
    for g in glyphs:
        canvas.paste(g, (x, max_h - g.size[1]))
        x += g.size[0] + spacing
    return canvas.resize((target_w, target_h), Image.Resampling.NEAREST)

def emit_rle(name: str, im: Image.Image) -> list[str]:
    w, h = im.size
    spans = []
    for y in range(h):
        run = None
        for x in range(w):
            on = im.getpixel((x, y)) > 127
            if on and run is None:
                run = x
            elif not on and run is not None:
                spans.append((y, run, x - 1))
                run = None
        if run is not None:
            spans.append((y, run, w - 1))
    lines = [
        f"#define {name}_SPAN_COUNT {len(spans)}",
        f"static const u8 g_{name.lower()}_spans[{len(spans)}][3] = {{",
    ]
    for i in range(0, len(spans), 6):
        chunk = ", ".join(f"{{{y},{x0},{x1}}}" for y, x0, x1 in spans[i:i+6])
        lines.append(f"    {chunk},")
    lines.append("};")
    return lines

def render_advance_badge_text() -> Image.Image:
    """Compact 5px-tall blocky uppercase ADVANCE matching bumpitup.ttf style."""
    glyphs = {
        "A": [
            ".####.",
            "#....#",
            "######",
            "#....#",
            "#....#",
        ],
        "D": [
            "#####.",
            "#....#",
            "#....#",
            "#....#",
            "#####.",
        ],
        "V": [
            "#....#",
            "#....#",
            "#....#",
            ".#..#.",
            "..##..",
        ],
        "N": [
            "#....#",
            "##...#",
            "#.#..#",
            "#..###",
            "#....#",
        ],
        "C": [
            ".#####",
            "#.....",
            "#.....",
            "#.....",
            ".#####",
        ],
        "E": [
            "######",
            "#.....",
            "#####.",
            "#.....",
            "######",
        ],
    }
    word = "ADVANCE"
    gap = 2
    gw = 6
    gh = 5
    canvas = Image.new("L", (gw * len(word) + gap * (len(word) - 1), gh), 0)
    ox = 0
    for ch in word:
        rows = glyphs[ch]
        for y, row in enumerate(rows):
            for x, px in enumerate(row):
                if px == "#":
                    canvas.putpixel((ox + x, y), 255)
        ox += gw + gap
    return canvas


def main() -> None:
    OUT_PATH.parent.mkdir(parents=True, exist_ok=True)
    super_im = render_word("SUPER", 132, 23, spacing=3)
    hex_im = render_word("HEXAGON", 142, 16, spacing=3)
    adv_im = render_advance_badge_text()
    lines = [
        "#ifndef LOGO_DATA_H",
        "#define LOGO_DATA_H",
        "",
        '#include "gba.h"',
        "",
    ]
    lines += emit_rle("LOGO_SUPER", super_im)
    lines.append("")
    lines += emit_rle("LOGO_HEXAGON", hex_im)
    lines.append("")
    lines += emit_rle("LOGO_ADVANCE", adv_im)
    lines += ["", "#endif", ""]
    OUT_PATH.write_text("\n".join(lines))
    print(f"Wrote {OUT_PATH}: SUPER={super_im.size}, HEXAGON={hex_im.size}, ADVANCE={adv_im.size}")

if __name__ == "__main__":
    main()

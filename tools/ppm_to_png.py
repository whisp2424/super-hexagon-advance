#!/usr/bin/env python3
"""Convert libretro_runner binary PPM (P6) screenshots to scaled PNGs or a labeled contact sheet.

Examples:
  tools/ppm_to_png.py shots/title.ppm shots/title.png
  tools/ppm_to_png.py shots/*.ppm --scale 3
  tools/ppm_to_png.py shots/*.ppm --out-dir shots/png --scale 3
  tools/ppm_to_png.py shots/*.ppm --sheet shots/contact.png --cols auto

Requires ffmpeg in PATH; no third-party Python packages are used.
"""
import argparse
import math
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

BG_COLOR = "0x101018"
FONT_CANDIDATES = (
    "/usr/share/fonts/truetype/dejavu/DejaVuSansMono-Bold.ttf",
    "/usr/share/fonts/truetype/dejavu/DejaVuSansMono.ttf",
    "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",
    "/usr/share/fonts/truetype/liberation/LiberationMono-Regular.ttf",
    "/usr/share/fonts/truetype/liberation2/LiberationMono-Regular.ttf",
    "/usr/share/fonts/TTF/DejaVuSansMono.ttf",
    "/usr/share/fonts/dejavu/DejaVuSansMono.ttf",
)


def die(message: str) -> None:
    print(f"error: {message}", file=sys.stderr)
    sys.exit(1)


def run_ffmpeg(args: list[str], cwd: Path | None = None) -> None:
    ffmpeg = shutil.which("ffmpeg")
    if ffmpeg is None:
        die("ffmpeg not found in PATH")
    proc = subprocess.run(
        [ffmpeg, "-y", "-hide_banner", "-loglevel", "error", *args],
        cwd=cwd, text=True, capture_output=True,
    )
    if proc.returncode != 0:
        raise RuntimeError(proc.stderr.strip() or f"ffmpeg exited with status {proc.returncode}")


def read_ppm_size(path: Path) -> tuple[int, int]:
    """Validate a binary P6 PPM file and return its (width, height)."""
    data = path.read_bytes()
    if not data.startswith(b"P6"):
        raise ValueError("not a binary PPM (missing P6 magic)")
    tokens: list[int] = []
    pos, size = 2, len(data)
    while len(tokens) < 3:
        if pos >= size:
            raise ValueError("truncated PPM header")
        byte = data[pos:pos + 1]
        if byte.isspace():
            pos += 1
        elif byte == b"#":
            newline = data.find(b"\n", pos)
            pos = size if newline < 0 else newline + 1
        else:
            start = pos
            while pos < size and not data[pos:pos + 1].isspace() and data[pos:pos + 1] != b"#":
                pos += 1
            tokens.append(int(data[start:pos]))
    if pos >= size or not data[pos:pos + 1].isspace():
        raise ValueError("malformed PPM header")
    pos += 1  # exactly one whitespace byte separates the header from the raster
    width, height, maxval = tokens
    if width <= 0 or height <= 0:
        raise ValueError("invalid PPM dimensions")
    if maxval != 255:
        raise ValueError(f"unsupported PPM maxval {maxval} (expected 255)")
    expected = width * height * 3
    if size - pos < expected:
        raise ValueError(f"truncated PPM raster ({size - pos} < {expected} bytes)")
    return width, height


def convert_one(src: Path, dst: Path, width: int, height: int, scale: int) -> None:
    dst.parent.mkdir(parents=True, exist_ok=True)
    run_ffmpeg([
        "-i", str(src.resolve()),
        "-vf", f"scale={width * scale}:{height * scale}:flags=neighbor",
        "-frames:v", "1", "-update", "1", str(dst.resolve()),
    ])


def find_font() -> Path | None:
    for candidate in FONT_CANDIDATES:
        if Path(candidate).is_file():
            return Path(candidate)
    fc_match = shutil.which("fc-match")
    if fc_match:
        proc = subprocess.run([fc_match, "-f", "%{file}", "monospace"], text=True, capture_output=True)
        if proc.returncode == 0:
            path = Path(proc.stdout.strip())
            if path.is_file():
                return path
    return None


def make_sheet(items: list[tuple[Path, int, int]], out: Path, scale: int, cols: int, labels: bool) -> tuple[int, int]:
    count = len(items)
    cols = max(1, min(cols, count))
    rows = math.ceil(count / cols)
    widths = {w * scale for _, w, _ in items}
    heights = {h * scale for _, _, h in items}
    if len(widths) != 1 or len(heights) != 1:
        raise ValueError("all screenshots in a contact sheet must have the same dimensions")
    cell_w, cell_h = widths.pop(), heights.pop()
    out.parent.mkdir(parents=True, exist_ok=True)
    out = out.resolve()

    with tempfile.TemporaryDirectory(prefix="ppm_to_png_") as tmp:
        tmpdir = Path(tmp)
        font_ok = False
        if labels:
            font = find_font()
            if font is None:
                print("warning: no font found; contact sheet will be unlabeled", file=sys.stderr)
            else:
                shutil.copyfile(font, tmpdir / "font.ttf")
                font_ok = True

        filters: list[str] = []
        for index, (src, width, height) in enumerate(items):
            tile = f"tile{index}.png"
            convert_one(src, tmpdir / tile, width, height, scale)
            chain = (
                f"[{index}:v]scale={cell_w}:{cell_h}:force_original_aspect_ratio=decrease:flags=neighbor,"
                f"pad={cell_w}:{cell_h}:(ow-iw)/2:(oh-ih)/2:color={BG_COLOR}"
            )
            if font_ok:
                (tmpdir / f"label_{index}.txt").write_text(src.stem, encoding="utf-8")
                font_size = max(12, min(cell_w, cell_h) // 28)
                chain += (
                    f",drawtext=fontfile=font.ttf:textfile=label_{index}.txt:expansion=none:"
                    f"fontcolor=white:fontsize={font_size}:box=1:boxcolor=black@0.65:"
                    f"boxborderw={max(4, font_size // 3)}:x={max(6, font_size // 2)}:y=h-th-{max(6, font_size // 2)}"
                )
            filters.append(f"{chain}[v{index}]")

        inputs: list[str] = []
        for index in range(count):
            inputs += ["-i", f"tile{index}.png"]

        if count == 1:
            graph = f"{filters[0]};[v0]null[out]"
        else:
            layout = "|".join(f"{(i % cols) * cell_w}_{(i // cols) * cell_h}" for i in range(count))
            sources = "".join(f"[v{i}]" for i in range(count))
            pad = (
                f",pad={cols * cell_w}:{rows * cell_h}:0:0:color={BG_COLOR}"
                if count < cols * rows else ""
            )
            graph = f"{';'.join(filters)};{sources}xstack=inputs={count}:layout={layout}:fill={BG_COLOR}{pad}[out]"

        run_ffmpeg([
            *inputs, "-filter_complex", graph, "-map", "[out]",
            "-frames:v", "1", "-update", "1", str(out),
        ], cwd=tmpdir)
    return cols, rows


def main() -> None:
    parser = argparse.ArgumentParser(
        description="Convert binary PPM screenshots to nearest-neighbor scaled PNGs via ffmpeg.",
        epilog=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter,
    )
    parser.add_argument("paths", nargs="+", metavar="INPUT [OUTPUT]",
                        help=".ppm file(s); with a single input, an optional OUTPUT .png path or directory")
    parser.add_argument("--scale", type=int, default=3, help="integer nearest-neighbor scale factor (default: 3 -> 720x480)")
    parser.add_argument("--out-dir", metavar="DIR",
                        help="directory for individual PNGs (default: next to each .ppm; with --sheet, also emit them)")
    parser.add_argument("--sheet", metavar="PNG", help="stitch all inputs into one labeled contact sheet")
    parser.add_argument("--cols", default="2", help="contact sheet columns, or 'auto' (default: 2)")
    parser.add_argument("--no-labels", action="store_true", help="omit filename labels from --sheet")
    args = parser.parse_args()

    if args.scale < 1:
        parser.error("--scale must be >= 1")
    if args.cols == "auto":
        cols = 0  # 'auto': resolved from the input count below
    else:
        try:
            cols = int(args.cols)
        except ValueError:
            parser.error("--cols must be a positive integer or 'auto'")
        if cols < 1:
            parser.error("--cols must be >= 1")

    inputs = [Path(p) for p in args.paths]
    single_out: Path | None = None
    if len(inputs) == 2 and inputs[1].suffix.lower() != ".ppm":
        single_out = inputs.pop()
    elif len(inputs) > 2 and inputs[-1].suffix.lower() != ".ppm":
        parser.error("use --out-dir DIR for multiple inputs (an OUTPUT path is only accepted after a single .ppm)")
    if not inputs:
        parser.error("no input .ppm files given")
    if args.sheet and single_out is not None:
        parser.error("OUTPUT cannot be combined with --sheet")

    for src in inputs:
        if not src.is_file():
            die(f"input not found: {src}")

    items: list[tuple[Path, int, int]] = []
    for src in inputs:
        try:
            width, height = read_ppm_size(src)
        except (OSError, ValueError) as exc:
            die(f"{src}: {exc}")
        items.append((src, width, height))

    try:
        write_individuals = not args.sheet or args.out_dir is not None
        if write_individuals:
            seen: set[Path] = set()
            for src, width, height in items:
                if single_out is not None:
                    dst = single_out if single_out.suffix.lower() == ".png" else single_out / f"{src.stem}.png"
                elif args.out_dir:
                    dst = Path(args.out_dir) / f"{src.stem}.png"
                else:
                    dst = src.with_suffix(".png")
                if dst.resolve() in seen:
                    die(f"duplicate output file {dst}; use --out-dir for inputs with identical names")
                seen.add(dst.resolve())
                convert_one(src, dst, width, height, args.scale)
                print(f"{src} -> {dst} ({width * args.scale}x{height * args.scale})")

        if args.sheet:
            sheet = Path(args.sheet)
            grid_cols = cols if cols else max(1, math.ceil(math.sqrt(len(items))))
            grid_cols, grid_rows = make_sheet(items, sheet, args.scale, grid_cols, not args.no_labels)
            print(f"Wrote contact sheet {sheet} ({len(items)} images, {grid_cols}x{grid_rows} grid, "
                  f"{grid_cols * items[0][1] * args.scale}x{grid_rows * items[0][2] * args.scale})")
    except (OSError, RuntimeError, ValueError) as exc:
        die(str(exc))


if __name__ == "__main__":
    main()

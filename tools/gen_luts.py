#!/usr/bin/env python3
"""Generate exact fixed-point sin and reciprocal LUTs for GBA ARM7TDMI."""
import math
from pathlib import Path

out = Path(__file__).resolve().parent.parent / "src" / "math_lut_data.c"

sin_vals = [int(round(math.sin(2.0 * math.pi * i / 512.0) * 4096.0)) for i in range(512)]
# 16.16 reciprocal for dy = 1..512 (fits cleanly in u16 for dy >= 2; dy=1 handled as 65536 or clamp)
rcp_vals = [0] + [min(65535, (1 << 16) // i) for i in range(1, 513)]

lines = [
    '#include "math_lut.h"',
    '',
    'IWRAM_DATA const s16 g_sin_lut[512] = {',
]
for i in range(0, 512, 8):
    chunk = ", ".join(f"{v:5d}" for v in sin_vals[i:i+8])
    lines.append(f"    {chunk},")
lines.append("};")
lines.append("")
lines.append("IWRAM_DATA const u16 g_rcp_lut[513] = {")
for i in range(0, 513, 8):
    chunk = ", ".join(f"{v:5d}" for v in rcp_vals[i:i+8])
    lines.append(f"    {chunk},")
lines.append("};")
lines.append("")

out.write_text("\n".join(lines))
print(f"Wrote {out}")

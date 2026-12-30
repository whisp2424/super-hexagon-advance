<div align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="docs/logo-dark.png" />
    <source media="(prefers-color-scheme: light)" srcset="docs/logo-light.png" />
    <img src="docs/logo-dark.png" alt="Super Hexagon Advance" width="420" />
  </picture>
  <br /><br />
  <p>A Game Boy Advance port of Terry Cavanagh's Super Hexagon. It includes all six stages, Hyper modes, the Secret Ending, the original stereo music, and the original voice clips. You build the ROM using files from your own copy of the game.</p>
</div>

---

<p align="center">
  <video src="docs/trailer.mp4" controls playsinline width="720">
    <a href="docs/trailer.mp4">Watch the 30-second gameplay trailer</a>
  </video>
</p>

> [!WARNING]
> **This port was built mostly with AI/LLMs.** Expect rough edges and small differences from the original game.

## Build and play

This repository does not include game assets. You need a legal copy of Super Hexagon, Python 3 with Pillow and NumPy, `ffmpeg`, and an `arm-none-eabi` toolchain placed in `.tools/sysroot/usr/bin/`.

1. Extract the assets from your copy of Super Hexagon:

   ```sh
   SUPER_HEXAGON_DIR="/path/to/Super Hexagon/data" make assets
   ```

   You can skip `SUPER_HEXAGON_DIR` if Steam installed the game in the default Linux location.

2. Build and check the ROM:

   ```sh
   make && make check
   ```

3. Open `build/super_hexagon.gba` in mGBA, RetroArch, or a GBA flashcart.

Hold `Select + L + R` on the title screen or stage select to unlock a 100% save and rewatch the Secret Ending from page 4 of the Credits menu.

Technical notes and build invariants for contributors and coding agents live in [AGENTS.md](AGENTS.md).

## License and credits

The original code, scripts, and documentation in this repository are released under the [0BSD license](LICENSE).

That license does not cover Super Hexagon assets, music, voice clips, fonts, trademarks, or game designs, which belong to Terry Cavanagh, Chipzel, Jenn Frank, and their respective owners.

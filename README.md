# Super Hexagon Advance

A Game Boy Advance port of Terry Cavanagh's Super Hexagon. It includes all six stages, Hyper modes, the Secret Ending, the original stereo music, and the original voice clips. You build the ROM using files from your own copy of the game.

<table>
  <tr>
    <td><img src="docs/screenshots/title.png" alt="Title screen" /></td>
    <td><img src="docs/screenshots/stage-select.png" alt="Stage select screen" /></td>
  </tr>
  <tr>
    <td><img src="docs/screenshots/gameplay-hyper-hexagon.png" alt="Hyper Hexagon gameplay" /></td>
    <td><img src="docs/screenshots/gameover.png" alt="Game over screen" /></td>
  </tr>
</table>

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

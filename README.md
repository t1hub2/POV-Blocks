# POV - Blocks

A small block-building game and editor with its own CPU ray tracer, written in plain C (no C runtime,
no libraries). It makes two Windows programs - **POV - Blocks Studio** (the editor) and **POV - Blocks**
(the player) - plus a single-file web/Android version.

Features: ray-traced blocks, spheres, models, water, hills and grass; scripting; GUI designer; terrain generator;
OBJ import with textures; a slow "Render" mode for one realistic picture; RGB colour picker; 4 languages
(English, Russian, Ukrainian, Slovak).

## Build (Linux or macOS, needs `clang`, `lld-link`, `llvm-dlltool`, `llvm-rc`, Python 3)

    cd engine && sh build.sh        # -> Studio.exe and Player.exe
    cd web && python3 build.py      # -> POV-Blocks-Android.html (needs wasm-ld)

Tests run on your own computer (not Windows):

    cd tests && clang -O1 -w -o /tmp/guitest guitest.c -I ../engine -lm && /tmp/guitest

Some tests need sample files that are not in the repo.

Note: the Windows windows (dialogs) are compiled with every release but the author has little
chance to test every Windows version - bug reports are welcome.

## Documentation
`docs/SCRIPTING.txt` - scripting, GUI, terrain, colours, rendering, textures.
Translations live in `i18n/` (edit the tables, run `python3 gen.py`).

## Layout
    engine/   the game and editor (core.h = ray tracer and game, win.c = Studio, client.c = player)
    web/      WebAssembly version
    assets/   example maps and models   tests/  host-side tests

## Licence
Code: MIT (`LICENSE`). Art, models, maps and logo: CC BY 4.0 (`LICENSE-ASSETS.txt`). Credits in `CREDITS.txt`.

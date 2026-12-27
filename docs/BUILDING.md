# Building from source

Players do not need this: get the ready-made version from [Releases](../../../releases).

## What you need

- Windows 10 or 11 (64-bit) or Linux
- Git, Python 3.11 or newer, CMake 3.20 or newer and Ninja
- Clang or GCC. Releases are built with Clang (MinGW-w64)
- On Linux also the X11 and OpenGL development packages, which SDL3 needs
- Your own European disc of the game (SLES-00766) as `.cue` + `.bin` or `.chd`

You do not need a PlayStation BIOS. The game uses OpenBIOS, which comes with PSXRecomp.

## Steps

```
git clone https://github.com/MrBrentSke/BattleChaseRemaster.git
cd BattleChaseRemaster
python setup.py
python psxrecomp/tools/title.py build --project-root . --mode release --cmake-arg=-DPSXRECOMP_BIOS_STEMS=OpenBIOS --disc "path/to/your/disc.cue"
```

`setup.py` downloads PSXRecomp and recomp-ui at the exact versions this project uses and puts our changed
files in place. The second command turns the code on your own disc into C and compiles the game. The result
is in `build/release`.

Then copy the two data folders next to the program:

- `data/shaders` to `build/release/shaders`
- `data/studio` to `build/release/studio`

Start the game, choose your look, and it makes the HD textures from your disc.

## Game code that loads later

A PlayStation game loads parts of its code while you play. The steps above cover the main program. The rest
runs through PSXRecomp's interpreter, which works but is slower. While you play, PSXRecomp writes those
parts to `overlay_captures.json`, and `psxrecomp/tools/compile_overlays.py` turns them into native code too.
Releases already include that step. The file holds code from the game, so it is not in this repository.

## Where is what?

| Folder | What is in it |
|---|---|
| `src/` | The remaster itself: debug menu, widescreen, 50 fps, lighting, freecam, model studio and HD texture maker |
| `engine/` | The PSXRecomp files we changed. See what changed in [engine-changes.patch](engine-changes.patch) |
| `ui/` | The one recomp-ui file we changed. See [ui-changes.patch](ui-changes.patch) |
| `data/shaders/` | Our screen effects |
| `data/studio/` | The recipe and small upscale network for making HD textures, plus menu pictures |
| `mods/` | The settings that switch on our mods |
| `seeds/` | Addresses where functions start in the original program |
| `package.py`, `packaging/` | Makes the release zip (Windows) and checks that no game files are in it |

| File in `src/` | What it does |
|---|---|
| `debug_menu.cpp` | The mod itself: menu, cheats, widescreen and hooks |
| `smooth.h` | In-between frames, up to 50 fps |
| `far.h` | Longer view distance |
| `seams.h` | Anti-aliasing and hiding seams |
| `light.h` | Lighting, bloom, shadows and filters |
| `freecam.h` | Free camera |
| `fun.h` | Big Head, Big Tire, Dance Mode and car size |
| `studio.h`, `studio_parts.inc` | 3D model viewer |
| `extras.h` | Cool Stuff on the title screen, credits and exports |
| `maker.h` | Makes HD textures, models and sounds from your own disc |
| `look.h` | The choice between remaster and PlayStation look |
| `direct.h` | Straight to the main menu |

Many comments in the code are in Dutch.

## Rules for this repository

No game files, ever: no disc images, no generated C code, no captures, no textures, models or sounds from
the game. `.gitignore` keeps the usual ones out.

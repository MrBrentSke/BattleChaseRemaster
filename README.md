<p align="center"><img src="logo.png" width="320" alt="MrBrentSke"></p>

# Mega Man: Battle & Chase Remaster

<a href="https://recomplauncher.com"><picture><source media="(prefers-color-scheme: dark)" srcset="https://recomplauncher.com/assets/press/launcher/badge-light.svg"><img alt="Get it on RecompLauncher" src="https://recomplauncher.com/assets/press/launcher/badge-dark.svg" height="48"></picture></a>

A native Windows version of the 1997 PlayStation racer, with HD textures, modern lighting and a big debug menu.
**Made possible by MrBrentSke.**

> **No game included.** You need your own copy of the European disc (SLES-00766).
> This is a free, unofficial fan project. It is not made, approved or supported by Capcom.

## Features

- HD textures, made on your own PC from your own disc
- 16:9 widescreen, higher resolution and steady 3D without the PS1 wobble
- Choose your look on the first start: the full remaster or the original PlayStation picture
- Up to 50 frames per second at the original game speed, with a far view distance
- Anti-aliasing made for this game, so edges stay smooth at lower resolutions too
- PBR lighting, reflections, bloom, contact shadows and fog
- Debug menu with cheats, freecam, no-clip, save slots and game speed
- Fun mode: Big Head, Big Tire, Dance Mode and giant or tiny cars
- 11 color filters such as night vision and thermal, plus wireframe
- Cool Stuff on the title screen: texture viewer, 3D model viewer with OBJ export and a sound player

## How to play

1. Download the zip from [Releases](../../releases) and unzip it to a normal folder, such as `C:\Games`.
2. Start `battlechase.exe`. If Windows shows a blue warning, click **More info** and then **Run anyway**. The program has no paid certificate.
3. Select your own disc (the `.cue` or `.chd` file) and press **PLAY**.
4. On the first start, choose your look: **Remaster** or **PlayStation**.
5. With Remaster, choose **Make HD textures**. This takes about 15 minutes and 600 MB, and only happens once.

**You need:** Windows 10 or 11 (64-bit), a graphics card with OpenGL 3.3, and your own copy of SLES-00766 as `.cue` + `.bin` or `.chd`. You do not need a PlayStation BIOS.

**With RecompLauncher:** pick your disc once. The launcher makes the HD textures and starts the game for you.

Saves, settings and HD textures stay in the game's own folder.

<details><summary>Start options for launchers and scripts</summary>

| Option | What it does |
|---|---|
| `--no-launcher --disc <path>` | Start the game straight away with this disc |
| `--prepare --game=<path>` | Make the HD textures without a window, with `progress` lines |

</details>

## Keys

| Key | What it does |
|---|---|
| M or F1 | Debug menu (controller: Select + right stick click) |
| V | Next color filter |
| B | Wireframe |
| L | PBR lighting on or off |
| N | No-clip during a race |
| P | Take a photo |
| Tab (hold) | Fast-forward |
| Alt + Enter | Fullscreen |

## Problems?

- **Too slow:** open the menu, go to IMAGE and lower the internal resolution.
- **Wrong disc:** only the European version works. The American and Japanese versions do not.
- **Something else:** open an [issue](../../issues) and say what you did and which graphics card you have. Never post game files.

## Source code

All the code of this remaster is in this repository:

- `src/`: the remaster itself
- `engine/` and `ui/`: the files we changed in PSXRecomp and recomp-ui
- [How to build it yourself](docs/BUILDING.md)

There are no game files in here. The game's own code is made on your PC, from your own disc.

## Credits

- Remaster: **MrBrentSke**
- [PSXRecomp](https://github.com/mstan/psxrecomp) by Matthew Stanley and contributors, which makes the native version possible
- OpenBIOS by the PCSX-Redux project
- The mod code, HD upscaler and this page were made with the help of Claude (AI)
- The original game, its characters and its name belong to Capcom

PSXRecomp is licensed under [PolyForm Noncommercial 1.0.0](https://polyformproject.org/licenses/noncommercial/1.0.0).
This remaster uses the same license: it is free and may not be sold. See [NOTICE.md](NOTICE.md) and the `licenses` folder of the download.

## 🎬 Watch the trailer

[![Battle & Chase Remaster trailer](https://img.youtube.com/vi/wkKgRYpiJh4/hqdefault.jpg)](https://youtu.be/wkKgRYpiJh4)

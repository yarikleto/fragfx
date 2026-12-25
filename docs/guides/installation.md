---
description: "Install FragFX, an HLAE (advancedfx) alternative, on an Apple Silicon or Intel Mac to record CS:GO demos."
---

# Installation

These steps are for macOS, the only platform that works today. The tool is built from source.

## Requirements

- An Apple Silicon Mac with Rosetta, or an Intel Mac
- Xcode command line tools: `xcode-select --install`
- Rust, installed with [rustup](https://rustup.rs)
- Steam, signed in, with Counter-Strike: Global Offensive installed (app 4465480, version 1.38.8.1)
- ffmpeg, for recording: `brew install ffmpeg`

::: info Rosetta
The macOS version of CS:GO is x86_64 only. If a future macOS drops Rosetta support for it, neither the game nor this tool will run on Apple Silicon.
:::

## Build

Run this in the project folder:

```bash
make
```

This creates the program `build/fragfx`, and next to it the library that it loads into the game. Keep the two files together.

`make test` runs the automatic tests. It does not open the game window.

## Check the setup

Start Steam and sign in, then run:

```bash
./build/fragfx doctor
```

It checks the game, Steam, Rosetta and ffmpeg, and says how to fix what is missing.

## Start the game

```bash
./build/fragfx launch
```

Open the game's console and type [`afx_version`](/commands/afx_version). If it prints a version, the tool is loaded. If the console does not open, switch on the developer console in the game settings.

No game files are changed. If you start CS:GO from Steam, it runs without the tool.

## If something goes wrong

| Message | What to do |
| --- | --- |
| `CS:GO not found in: …` | Set [`GAME_DIR`](/guides/command-line#environment-variables) to the game's folder |
| `… libafx.dylib is missing. …` | Build the tool with `make`, and keep `libafx.dylib` next to `fragfx` |
| `Rosetta is not installed. …` | Run `softwareupdate --install-rosetta` |
| `Start Steam and sign in first.` | Start Steam |
| `CS:GO is already running; close it first.` | Close the game and try again |
| `ffmpeg not found: …` | Install ffmpeg with `brew install ffmpeg`, or set [`AFX_FFMPEG`](/guides/command-line#environment-variables) |

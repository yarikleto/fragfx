---
description: "Install FragFX, an HLAE (advancedfx) alternative, on an Apple Silicon or Intel Mac to record CS:GO demos."
---

# Installation

These steps are for macOS, the only platform that works today.

## Requirements

- An Apple Silicon Mac with Rosetta, or an Intel Mac
- Steam, signed in, with Counter-Strike: Global Offensive installed (app 4465480, version 1.38.8.1)
- ffmpeg, for recording: `brew install ffmpeg`

::: info Rosetta
The macOS version of CS:GO is x86_64 only. If a future macOS drops Rosetta support for it, neither the game nor this tool will run on Apple Silicon.
:::

## Download

Run this in Terminal, in the folder where you want to keep the tool:

```bash
curl -L https://github.com/yarikleto/fragfx/releases/latest/download/fragfx-cli-macos.tar.gz | tar xz
cd fragfx
```

This creates the folder `fragfx` with the newest version. In it are the program `fragfx` and the library that it loads into the game. Keep the two files together. To update, run the same commands again.

Only the newest version is available for download. The SHA-256 checksums are on the [release page](https://github.com/yarikleto/fragfx/releases/latest).

## Check the setup

Start Steam and sign in, then run:

```bash
./fragfx doctor
```

It checks the game, Steam, Rosetta and ffmpeg, and says how to fix what is missing.

## Start the game

```bash
./fragfx launch
```

Open the game's console and type [`afx_version`](/commands/afx_version). If it prints a version, the tool is loaded. If the console does not open, switch on the developer console in the game settings.

No game files are changed. If you start CS:GO from Steam, it runs without the tool.

## Why does macOS warn me?

If you download the file with a browser instead of `curl`, macOS says that it cannot check the program for malware. Apple charges $99 a year to sign apps, and I am not ready to pay that for a free tool. If you want the warning gone, you can donate towards it :)

Until then, the commands above avoid the warning, because `curl` does not mark files as downloaded from the internet. If you already used a browser, unpack the file and remove the mark yourself:

```bash
xattr -dr com.apple.quarantine fragfx
```

Do this only with a file from the [release page](https://github.com/yarikleto/fragfx/releases/latest).

## Build it yourself

You need the Xcode command line tools (`xcode-select --install`) and Rust, installed with [rustup](https://rustup.rs). Run this in the project folder:

```bash
make
cd build
```

The program is now `build/fragfx`, and all other steps are the same. `make test` runs the automatic tests. It does not open the game window.

## If something goes wrong

| Message | What to do |
| --- | --- |
| `CS:GO not found in: …` | Set [`GAME_DIR`](/guides/command-line#environment-variables) to the game's folder |
| `… libafx.dylib is missing. …` | Download the tool again, and keep `libafx.dylib` next to `fragfx` |
| `Rosetta is not installed. …` | Run `softwareupdate --install-rosetta` |
| `Start Steam and sign in first.` | Start Steam |
| `CS:GO is already running; close it first.` | Close the game and try again |
| `ffmpeg not found: …` | Install ffmpeg with `brew install ffmpeg`, or set [`AFX_FFMPEG`](/guides/command-line#environment-variables) |

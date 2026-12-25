---
description: "Install the fragfx command on a Mac with Homebrew, or build it yourself, to start CS:GO and render demo clips from the terminal or from scripts."
---

# Install the CLI

::: tip Do you need this?
Probably not. The CLI is for people who like the terminal or write scripts. The [desktop app](/desktop/) does the same with a window.
:::

The CLI is one program, `fragfx`. Install it with Homebrew, or build it yourself. Steam with CS:GO is [required](/guides/installation#requirements) too.

## With Homebrew

```bash
brew tap yarikleto/fragfx https://github.com/yarikleto/fragfx
brew install yarikleto/fragfx/fragfx
```

This also installs ffmpeg. To update later:

```bash
brew update
brew upgrade fragfx
```

## Build it yourself

You need the Xcode command line tools (`xcode-select --install`), Rust, installed with [rustup](https://rustup.rs), and ffmpeg (`brew install ffmpeg`).

```bash
git clone https://github.com/yarikleto/fragfx
cd fragfx
make
```

The program is now `build/fragfx`. Keep `libafx.dylib` next to it. From this folder, type `build/fragfx` where this site says `fragfx`.

| Command | What it does |
| --- | --- |
| `make app` | Builds the desktop app in `build/cargo/release/bundle/macos`. This also needs [Node.js](https://nodejs.org) |
| `make test` | Runs the automatic tests. It does not open the game window |

## Check the setup

Start Steam and sign in, then run:

```bash
fragfx doctor
```

It checks the game, Steam, Rosetta and ffmpeg, and says how to fix what is missing.

## Start the game

```bash
fragfx launch
```

Open the game's console and type [`afx_version`](/commands/afx_version). If it prints a version, FragFX is loaded.

All commands and settings are in the [CLI reference](/cli/reference). To render many clips at once, write a [job file](/guides/render-jobs).

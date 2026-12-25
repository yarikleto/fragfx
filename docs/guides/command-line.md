---
description: "The fragfx command: start CS:GO, render clips, check the setup, and set environment variables."
---

# Command Line and Environment

`fragfx` is the program that you use outside the game. After [building](/guides/installation#build), it is `build/fragfx`. It works from any folder, as long as `libafx.dylib` stays next to it.

| Command | What it does |
| --- | --- |
| [`fragfx launch`](#fragfx-launch) | Starts CS:GO with the tool |
| [`fragfx render`](#fragfx-render) | Renders the clips of a job file |
| [`fragfx doctor`](#fragfx-doctor) | Checks the setup |
| `fragfx --version` | Shows the version |

## fragfx launch

Starts CS:GO with the tool loaded. Everything after `launch` goes to the game:

```bash
fragfx launch -windowed -w 1920 -h 1080
```

`-insecure` is always added. The tool refuses to load without it.

## fragfx render

Renders the clips of a job file. See [Rendering Clips from a Job File](/guides/render-jobs#options) for its options.

## fragfx doctor

Checks the game, the FragFX library, Rosetta, Steam and ffmpeg. Every problem is shown with a way to fix it. It does not start or change anything. The exit code is 0 if everything is ready, and 1 if there is a problem.

## Environment variables

Set these before you start `fragfx`, for example `GAME_DIR="/path/to/csgo legacy" fragfx launch`.

| Variable | Meaning | Default |
| --- | --- | --- |
| `GAME_DIR` | The game's folder, if it is in another Steam library | `~/Library/Application Support/Steam/steamapps/common/csgo legacy` |
| `AFX_OUTPUT_DIR` | Where relative file names of `afx_record` and `afx_path` are saved | `~/Movies` |
| `AFX_FFMPEG` | Path to the ffmpeg program | Found in `PATH`, `/opt/homebrew/bin`, `/usr/local/bin` or `/usr/bin` |

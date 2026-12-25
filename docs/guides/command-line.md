---
description: "Launch options and environment variables of FragFX."
---

# Command Line and Environment

## launch.sh

Starts CS:GO with the tool loaded. Extra arguments go to the game:

```bash
./launch.sh -windowed -w 1920 -h 1080
```

`-insecure` is always added. The tool refuses to load without it.

## render.sh

Renders the clips of a job file. See [Rendering Clips from a Job File](/guides/render-jobs#options) for its options.

## Environment variables

Set these before you start `./launch.sh` or `./render.sh`, for example `GAME_DIR="/path/to/csgo legacy" ./launch.sh`.

| Variable | Meaning | Default |
| --- | --- | --- |
| `GAME_DIR` | The game's folder, if it is in another Steam library | `~/Library/Application Support/Steam/steamapps/common/csgo legacy` |
| `AFX_OUTPUT_DIR` | Where relative file names of `afx_record` and `afx_path` are saved | `~/Movies` |
| `AFX_FFMPEG` | Path to the ffmpeg program | Found in `PATH`, `/opt/homebrew/bin`, `/usr/local/bin` or `/usr/bin` |

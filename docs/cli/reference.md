---
description: "The fragfx command: start CS:GO, render clips, check the setup, and set environment variables."
---

# CLI Reference

`fragfx` is the program that you use outside the game. [Install it](/cli/) with Homebrew, or build it yourself.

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

### After a crash

If CS:GO crashes while you record with [`afx_record`](/commands/afx_record), start it again with `fragfx launch` or `fragfx render`, or open [the desktop app](/desktop/guide#if-the-game-crashes). FragFX then does this:

- It saves what was recorded until the crash as a new video next to the old name, for example `clip (recovered).mp4`, and prints where it is. This video has no sound.
- It does the same with [layers](/commands/afx_layer), for example `clip players (recovered).mov`.
- Files that were complete already stay as they are.
- It removes the temporary files of that recording.

Sometimes the picture is damaged too. Then FragFX tells you that the recording is lost.

A clip that `fragfx render` did not finish is not kept. It is recorded again.

## fragfx render

Renders the clips of a [job file](/guides/render-jobs). It starts CS:GO, records every clip, closes the game and reports the result. Steam must be running, and CS:GO must be closed.

```bash
fragfx render job.json
```

| Option | Meaning |
| --- | --- |
| `--check` | Only check the job file. The game does not start. |
| `--result FILE` | Where to write the result. Default: `<job>.result.json`. Its folder must exist. |
| `--timeout SECONDS` | How long to wait without progress before giving up, at least 1. Default: 120. Saving a finished clip may take up to 30 minutes. |
| `--keep-display` | Never change the resolution of the display. Without it, FragFX does so while the job runs if [the video is larger than the display](/guides/render-jobs#videos-larger-than-your-display). |

### Result

The result file has a `status` for the job and for every clip, with the number of frames, the resolution, the duration, and an `error` or a `warning` if there was one. If a clip has [layers](/guides/render-jobs#layers), its `layers` list the `name` and the `file` of each. `files` lists everything that belongs to a finished clip: the video, other [formats](/guides/render-jobs#formats), layers and the WAV file.

| Exit code | Meaning |
| --- | --- |
| 0 | All clips are finished |
| 1 | At least one clip failed, or rendering could not start because ffmpeg is missing or CS:GO is already running |
| 2 | The job or an option is invalid; the game was not started |

If ffmpeg is missing or CS:GO is already running, no result file is written, and one from before stays as it is.

If the game crashes or makes no progress, the unfinished clips are tried once more. The game's output is then kept in `<job>.game.log`.

To stop a job, press <kbd>Ctrl</kbd>+<kbd>C</kbd>. The game closes, finished clips are kept, and the others have the error `cancelled` in the result.

## fragfx doctor

Checks the game, the FragFX library, Rosetta, Steam and ffmpeg. Every problem is shown with a way to fix it. It does not start or change anything. The exit code is 0 if everything is ready, and 1 if there is a problem.

## Environment variables

Set these before you start `fragfx`, for example `GAME_DIR="/path/to/csgo legacy" fragfx launch`.

| Variable | Meaning | Default |
| --- | --- | --- |
| `GAME_DIR` | The game's folder, if it is in another Steam library | The folder chosen in [the desktop app](/desktop/guide#start-cs-go), or `~/Library/Application Support/Steam/steamapps/common/csgo legacy` |
| `AFX_OUTPUT_DIR` | Where relative file names of `afx_record` and `afx_path` are saved. A relative folder starts where you run `fragfx` | `~/Movies` |
| `AFX_FFMPEG` | Path to the ffmpeg program | Found in `PATH`, `/opt/homebrew/bin`, `/usr/local/bin` or `/usr/bin` |

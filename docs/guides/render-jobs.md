---
description: "Render many clips from a CS:GO demo with one command. Reference of the job file, camera path files, options and results."
---

# Rendering Clips from a Job File

`fragfx render` renders clips without any typing in the game. It starts CS:GO, records every clip, closes the game and reports the result. Steam must be running, and CS:GO must be closed.

```bash
./build/fragfx render job.json
```

## Job file

```json
{
  "demo": "/path/to/match.dem",
  "width": 1280, "height": 720, "fps": 60, "preset": "h264",
  "clips": [
    { "start": 59000, "end": 60280, "player": "76561198000000000", "output": "clip1.mp4" }
  ]
}
```

Relative paths start at the job file's folder.

| Setting | Meaning | Values | Default |
| --- | --- | --- | --- |
| `demo` | The CS:GO demo | Path | Required |
| `width` | Width of the video | 640 to 7680 | 1280 |
| `height` | Height of the video | 480 to 4320 | 720 |
| `fps` | Frames per second | 24 to 2000 | 60 |
| `preset` | Video format | `h264` or `prores` | `h264` |
| `clips` | The clips to record | At least one | Required |

### Clip settings

| Setting | Meaning |
| --- | --- |
| `start`, `end` | Demo ticks. `start` must be more than two seconds after the start of the demo. |
| `player` | SteamID64 in quotes. The clip shows this player's own view. |
| `camera` | A [camera path file](#camera-path-files), instead of `player`. |
| `hud` | `full` (default), `killfeed` or `none`, as in [`afx_hud`](/commands/afx_hud). |
| `output` | The video file: `.mp4` for `h264`, `.mov` for `prores`. It must not exist yet. |

Every clip needs either `player` or `camera`, not both.

::: tip Finding a SteamID64
Use any valid SteamID64. If that player is not in the demo, the error lists all players who are.
:::

A clip shows the player's view while they are alive. When they are dead, the game chooses what to show. If that is already so at the start of the clip, the result has a warning.

## Camera path files

[`afx_path save`](/commands/afx_path) writes these files. You can also write them by hand or generate them:

```json
{ "points": [
  { "tick": 59000, "position": [-1553.5, 2324.6, 61.4], "angles": [9.5, -14.5, 0], "fov": 90 },
  { "tick": 59640, "position": [-1000, 2300, 100], "angles": [0, 350, -12], "fov": 45 }
] }
```

- At least two points, with ticks that increase from point to point.
- `angles` are pitch (down is positive), yaw and roll, from -360 to 360 degrees.
- `fov` is from 1 to 170.

## Options

| Option | Meaning |
| --- | --- |
| `--check` | Only check the job file. The game does not start. |
| `--result FILE` | Where to write the result. Default: `<job>.result.json`. |
| `--timeout SECONDS` | How long to wait without progress before giving up. Default: 120. |

## Result

The result file has a `status` for the job and for every clip, with the number of frames, the resolution, the duration, and an `error` or a `warning` if there was one.

| Exit code | Meaning |
| --- | --- |
| 0 | All clips are finished |
| 1 | At least one clip failed |
| 2 | The job is invalid; the game was not started |

If the game crashes or makes no progress, the unfinished clips are tried once more. The game's output is then kept in `<job>.game.log`.

To stop a job, press <kbd>Ctrl</kbd>+<kbd>C</kbd>. The game closes, finished clips are kept, and the others have the error `cancelled` in the result.

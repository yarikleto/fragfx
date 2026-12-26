---
description: "Render many clips from a CS:GO demo in one go: write a short list of moments, a job file, and FragFX records them all. With a full reference of the settings."
---

# Render Many Clips

Write a list of your moments, give it to FragFX and take a break. It starts CS:GO, records every clip and closes the game. The list is a small text file, called a job file.

::: tip You only want kills?
Then you do not need a job file. [Drop the demo into the app](/desktop/guide#choose-kills) and click the kills you like. Job files are for camera flights, for moments without a kill, and for your own programs.
:::

## Make your first job file

1. Open **TextEdit**, choose **File**, **New**, then **Format**, **Make Plain Text**.
2. Paste this:

   ```json
   {
     "demo": "match.dem",
     "width": 1920, "height": 1080, "fps": 60, "preset": "h264",
     "clips": [
       { "start": 59000, "end": 60280, "output": "clip1.mp4",
         "player": "76561198000000000" },
       { "start": 71200, "end": 72100, "output": "clip2.mp4",
         "player": "76561198000000000" }
     ]
   }
   ```

3. Put in your own values:

   | Part | What to write |
   | --- | --- |
   | `demo` | The name of your demo |
   | `start`, `end` | The first and the last tick of the clip. Ticks are how a demo counts its time. To find one, go to the place in [Studio](/desktop/guide#go-through-the-demo) and hold the mouse over the time |
   | `player` | Whose view you want to see, as a SteamID64: a long number that starts with 7656 |
   | `output` | A name for the video. Every clip needs its own |

4. Save it as `job.json` in the same folder as the demo. If TextEdit asks, choose **Use .json**.
5. Drop the file into the [FragFX app](/desktop/guide#job-files) and click **Render**. The videos appear next to the job file.

::: tip You do not know the SteamID64?
Leave the number from the example. FragFX then shows a list of all players in the demo with their numbers, and you copy the right one.
:::

Keep the quotes, commas and brackets as they are. There is a comma between two clips, but none after the last one. If something is wrong, FragFX tells you what before it starts the game. Correct the file, save it and drop it into the app again.

If you use the terminal, the [CLI](/cli/reference#fragfx-render) renders the same files.

## All settings

| Setting | Meaning | Values | Default |
| --- | --- | --- | --- |
| `demo` | The CS:GO demo. A name without a folder is searched next to the job file | Name or full path | Required |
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
| `camera` | A [camera path](#camera-path-files), instead of `player`: the name of its file, or the points themselves. |
| `hud` | `full` (default), `killfeed` or `none`, as in [`afx_hud`](/commands/afx_hud). |
| `slow` | How many times slower than the match the video plays: a whole number from 1 (default) to 10. `fps` times `slow` can be at most 2000. |
| `output` | The video file: `.mp4` for `h264`, `.mov` for `prores`. Names must not contain quotes. The CLI refuses a file that exists already; the app keeps it and shows the clip as finished. |

Every clip needs either `player` or `camera`, not both.

A clip shows the player's view while they are alive. When they are dead, the game chooses what to show. If that is already so at the start of the clip, the result has a warning.

### Slow motion

Write `"slow": 5` in a clip, and its video plays five times slower than the match. The game renders five times as many pictures, so the motion stays smooth, and you do not have to slow the clip down in your editor. Four seconds of the match become 20 seconds of video, and recording takes longer too.

The sound is slowed with the picture, so it also gets deeper. If you do not want it, mute the clip in your editor.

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

A clip can also hold the points itself. Write them where the file name would be:

```json
{ "start": 59000, "end": 59640, "output": "flight.mp4", "camera": { "points": [
  { "tick": 59000, "position": [-1553.5, 2324.6, 61.4], "angles": [9.5, -14.5, 0], "fov": 90 },
  { "tick": 59640, "position": [-1000, 2300, 100], "angles": [0, 350, -12], "fov": 45 }
] } }
```

## If a clip fails

The app shows the reason next to the clip. If the game crashes or makes no progress, FragFX tries the unfinished clips once more by itself. Finished clips always stay.

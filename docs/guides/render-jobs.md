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
| `preset` | [Video format](#formats), or a list of up to four | `h264`, `prores`, `hevc`, `prores4444`, `lossless`, `png` or one of `formats` | `h264` |
| `formats` | [Formats of your own](#formats) | A list | None |
| `crf` | Quality of `h264`: a small number gives a better picture and a larger file | 1 to 51 | 16 |
| `encoder_speed` | How much time `h264` takes to make the file smaller. The picture hardly changes | `ultrafast`, `superfast`, `veryfast`, `faster`, `fast`, `medium`, `slow`, `slower`, `veryslow` | `fast` |
| `blur` | [Motion blur](#motion-blur) for all clips that have none of their own | Numbers in curly brackets, or `off` | `off` |
| `sound` | Where the [sound](#sound) goes, for all clips that do not say it themselves | `video`, `file`, `both` or `off` | `video` |
| `layers` | [Layers](#layers) for all clips that have none of their own | A list | None |
| `clips` | The clips to record | At least one | Required |

### Clip settings

| Setting | Meaning |
| --- | --- |
| `start`, `end` | Demo ticks. `start` must be more than two seconds after the start of the demo. |
| `player` | SteamID64 in quotes. The clip shows this player's own view. |
| `camera` | A [camera path](#camera-path-files), instead of `player`: the name of its file, or the points themselves. |
| `hud` | `full` (default), `killfeed`, `crosshair` or `none`, as in [`afx_hud`](/commands/afx_hud). |
| `killfeed_player` | SteamID64 in quotes. The kill feed shows only the kills of this player, with a red frame. Without it, everybody's. |
| `killfeed_keep` | `true`: kills stay until the end of the clip. Kills from before the clip do not appear. |
| `killfeed_mark`, `killfeed_seconds`, `killfeed_own_seconds`, `killfeed_rules`, `killfeed_fakes` | See [Change the kill feed](#change-the-kill-feed). |
| `mute` | A list of kinds of sounds to leave out: `radio`, `announcer`, `music`, `voice`, as in [`afx_mute`](/commands/afx_mute). |
| `mute_sounds` | A list of single sounds to leave out, by a part of their names: `["weapons/awp/"]`. See [how to find a name](/commands/afx_mute#single-sounds). |
| `layers` | [Layers](#layers): parts of the picture that get files of their own. |
| `blur` | [Motion blur](#motion-blur) for this clip, or `off`. |
| `sound` | Where the [sound](#sound) of this clip goes. |
| `game_settings` | [Settings of the game](#game-settings) for this clip. |
| `slow` | How many times slower than the match the video plays: a whole number from 1 (default) to 10. `fps` times `slow` can be at most 2000. |
| `output` | The video file with the ending of the first format: `.mp4` for `h264`, `.mov` for `prores`. For pictures, the name of the folder. Names must not contain quotes. The CLI refuses a file that exists already. The app keeps it and shows the clip as finished, if all its other files are there too. |

Every clip needs either `player` or `camera`, not both.

A clip shows the player's view while they are alive. When they are dead, the game chooses what to show. If that is already so at the start of the clip, the result has a warning.

### Formats

With a list in `preset`, every clip gets several files:

```json
"preset": ["prores", "small"],
"formats": [
  { "name": "small", "ending": "mp4", "options": "-c:v libx264 -crf 26" }
]
```

The first format gives the name in `output`, for example `ace.mov`. The others add their own name: `ace small.mp4`. `formats` makes formats of your own, with a name, a file ending and options for ffmpeg. The [rules for them](/commands/afx_record#your-own-formats) are the same as in the console, and FragFX checks them before the game starts. [Which format do I need?](/guides/formats)

A layer can have a `format` too: `{ "kind": "players", "format": "png" }`.

### Motion blur

```json
"blur": { "samples": 8, "shutter": 180, "trail": 0 }
```

`samples` is how many drawings make one picture, from 2 to 64. `shutter` and `trail` can be left out. [Motion Blur](/guides/motion-blur) shows what they do. Beside `clips`, it is for all clips. In a clip, it is only for this one, and `"blur": "off"` records this clip without.

### Sound

`"sound": "file"` saves the sound as a WAV file next to a silent video, `"both"` saves it both ways, and `"off"` leaves it out.

### Clean clips

This clip shows only the kills of its player, keeps them until the end, and has no radio, announcer or music:

```json
{ "start": 59000, "end": 60280, "output": "clean.mp4",
  "player": "76561198000000000",
  "hud": "crosshair",
  "killfeed_player": "76561198000000000", "killfeed_keep": true,
  "mute": ["radio", "announcer", "music"],
  "game_settings": { "viewmodel_fov": 68 } }
```

::: tip The crosshair is missing or looks different?
The game shows the crosshair that the player in the demo has chosen, and some players have one that you hardly see. For your own crosshair, add `"cl_show_observer_crosshair": 0` to `game_settings`. Then settings such as `cl_crosshairsize` work too.
:::

### Change the kill feed

A clip can hide and change kills, and show some that did not happen:

```json
{ "start": 59000, "end": 60280, "output": "story.mp4",
  "player": "76561198000000000",
  "killfeed_mark": "76561198000000000",
  "killfeed_seconds": 3, "killfeed_own_seconds": 10,
  "killfeed_rules": [
    { "weapon": "knife*", "show": false },
    { "killer": "76561198000000000", "killer-name": "The One" }
  ],
  "killfeed_fakes": [
    { "tick": 59500, "killer": "76561198000000000", "victim": "76561198000000001", "weapon": "awp", "headshot": true }
  ],
  "mute_sounds": ["weapons/awp/"] }
```

| Setting | Meaning |
| --- | --- |
| `killfeed_mark` | SteamID64 in quotes. The kills of this player have a red frame, and those of others appear too. |
| `killfeed_seconds` | How many seconds of the match kills stay, from 0.1 to 3600. |
| `killfeed_own_seconds` | The same for kills with a red frame. |
| `killfeed_rules` | A list of rules. Each has the options that you know from [`afx_killfeed rule add`](/commands/afx_killfeed#rules), in quotes. For yes and no you can also write `true` and `false`. |
| `killfeed_fakes` | A list of [made-up kills](/commands/afx_killfeed#make-up-a-kill). Each needs a `tick` between `start` and `end`, a `victim` and a `weapon`. |

FragFX checks all of this before the game starts and tells you which clip and which rule has a mistake. The next clip begins with the usual kill feed and all sounds.

### Layers

A layer is a part of the picture in a file of its own, such as only the players or only the map. With them you can put a name behind a player in your editing program. [`afx_layer`](/commands/afx_layer) shows all kinds and what they are for.

```json
{ "start": 59000, "end": 60280, "output": "ace.mp4",
  "player": "76561198000000000",
  "layers": ["world", "players", { "kind": "depth", "far": 5000 }] }
```

This clip has four files next to each other: `ace.mp4`, `ace world.mp4`, `ace players.mov` and `ace depth.mov`. All have the same number of pictures.

Write the name of a kind, or curly brackets with a `kind`, a `name` if you want another one, and the [settings from `afx_layer`](/commands/afx_layer#settings). For `on` and `off` you can also write `true` and `false`.

#### Rules in layers

`rules` choose what a layer draws and how. Each rule has the options that you know from [`afx_layer rule add`](/commands/afx_layer#rules), and the first one that fits counts:

```json
"layers": [
  { "kind": "players", "name": "me", "rules": [
    { "player": "clip", "look": "show" },
    { "part": "figures", "look": "cover" }
  ] },
  { "kind": "clean", "name": "dark", "bloom": false, "rules": [
    { "part": "map", "color": "#000000" },
    { "part": "props", "color": "#000000" },
    { "part": "sky", "color": "#000000" }
  ] },
  { "kind": "clean", "name": "soft", "blur": true, "variables": { "r_drawdecals": 0 } }
]
```

The first layer has only the player of the clip, the second one shows everybody in front of black, and the third one is blurred in the distance and has no bullet holes.

`"player": "clip"` is the player whose number stands in the clip, so one list of layers fits all clips. A clip with a `camera` has no such player. Write a SteamID64 there. `variables` can be names and values in curly brackets, as here, or a text as in the console.

#### Effects in layers

Layers of the kinds `clean` and `world` can use [effects from a ReShade preset](/guides/reshade-effects):

```json
"layers": [
  { "kind": "clean", "name": "film", "effects": "film.ini",
    "effect_folders": ["effects"],
    "effect_changes": ["FilmGrain@FilmGrain.fx on", "Vignette.fx Amount -0.5"] }
]
```

| Setting | Meaning |
| --- | --- |
| `effects` | The file of the preset |
| `effect_folders` | Folders with effect files. FragFX also looks next to the preset |
| `effect_changes` | Changes for this layer, if you want some: an effect with its file and `on` or `off`, or an effect file, a setting and its value. The value of a switch is `on` or `off` |

A path that does not start with `/` begins at the folder of the job file. If the preset is missing, the CLI does not start the game and names the clip, and the app shows the clip as failed. If a single effect cannot be used, FragFX says so and records the clip without it. `fragfx render --check` tells you the same without rendering.

#### Layers for all clips

`layers` can also stand beside `clips`. Then it is for all clips, except those with a list of their own. `"layers": []` gives a clip none.

A clip is finished only when all its files are there. If something goes wrong, none of them stays.

### Game settings

`game_settings` changes settings that you know from the console of CS:GO, only for this clip. The next clip has your own settings again, and FragFX does not save the changes in your game.

Write the name of a setting and its value. A value is a number, or a text in quotes. Commands do not work here, only settings.

If the game does not know a setting or does not accept the value, the clip fails and tells you which one it was. Settings that FragFX needs itself, such as `host_framerate`, cannot be changed.

### Slow motion

Write `"slow": 5` in a clip, and its video plays five times slower than the match. The game renders five times as many pictures, so the motion stays smooth, and you do not have to slow the clip down in your editor. Four seconds of the match become 20 seconds of video, and recording takes longer too.

The sound is slowed with the picture, so it also gets deeper. If you do not want it, mute the clip in your editor.

## Videos larger than your display

The window of the game must fit on your display, or the video becomes smaller than you asked for. A MacBook, for example, often shows 1710 x 1107 points, too few for 1920 x 1080.

FragFX therefore changes the resolution of the main display while it records, if it has a mode that is large enough. Everything on it looks smaller for this time. When the job is done, stopped or has crashed, the display changes back by itself.

CS:GO notices the other resolution and saves it as your own. FragFX puts your video settings back after the game has closed, so the game starts next time as you left it.

If you do not want that, switch off **Fit the display to large videos** in the app, or use [`--keep-display`](/cli/reference#fragfx-render) in the CLI. The video then has the size that fits, and the result says so. The same happens if no mode is large enough, for example for 3840 x 2160 on most MacBooks.

## Camera path files

[`afx_path save`](/commands/afx_path) writes these files. You can also write them by hand or generate them:

```json
{ "points": [
  { "tick": 59000, "position": [-1553.5, 2324.6, 61.4], "angles": [9.5, -14.5, 0], "fov": 90 },
  { "tick": 59640, "position": [-1000, 2300, 100], "angles": [0, 350, -12], "fov": 45 }
] }
```

- At least two points, with ticks that increase from point to point. A tick can lie between two, such as 59000.5.
- `angles` are pitch (down is positive), yaw and roll, from -360 to 360 degrees.
- `fov` is from 1 to 170.

These settings can stand next to `points`. You can leave them out:

| Setting | Meaning |
| --- | --- |
| `smooth` | Straight lines instead of a curve, for `position`, `angles` or `fov`: `"smooth": { "position": "line" }` |
| `hold` | What the game does before the first and after the last point. A clip always stays at the nearest point, so this changes nothing in it |
| `offset` | By how many ticks the path [was shifted](/commands/afx_path#shift-the-whole-path). The points have their new times already, so this changes nothing in a clip |

A job file cannot use an XML file from HLAE directly. Open it in [Studio](/desktop/guide#make-a-camera-flight) or with [`afx_path load`](/commands/afx_path#files-from-hlae), and save it as `.json`.

A clip can also hold the points itself. Write them where the file name would be:

```json
{ "start": 59000, "end": 59640, "output": "flight.mp4", "camera": { "points": [
  { "tick": 59000, "position": [-1553.5, 2324.6, 61.4], "angles": [9.5, -14.5, 0], "fov": 90 },
  { "tick": 59640, "position": [-1000, 2300, 100], "angles": [0, 350, -12], "fov": 45 }
] } }
```

## If a clip fails

The app shows the reason next to the clip. If the game crashes or makes no progress, FragFX tries the unfinished clips once more by itself. Finished clips always stay.

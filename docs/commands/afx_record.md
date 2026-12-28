---
title: afx_record
description: "Record CS:GO demos on macOS to H.264, HEVC, ProRes, lossless video or PNG pictures, with sound and motion blur, at any frame rate."
summary: "Record video with sound"
usage:
  - args: "start <file> [fps] [formats] [slow] [crf]"
    text: "Start recording to a file, or to several with formats like prores,h264"
  - args: "stop"
    text: "Stop and finish the video"
  - args: "blur <samples> [shutter=<degrees>] [trail=<percent>]"
    text: "Record with motion blur, made from this many drawings for each picture"
  - args: "blur off"
    text: "Record without motion blur again"
  - args: "blur"
    text: "Show the motion blur"
  - args: "sound video|file|both|off"
    text: "Save the sound in the video, as a WAV file, both ways or not at all"
  - args: "sound"
    text: "Show where the sound goes"
  - args: "format list"
    text: "Show all formats with their options"
  - args: "format add <name> <ending> \"<options>\""
    text: "Make a format of your own"
  - args: "format edit <name> \"<options>\""
    text: "Give an own format other options"
  - args: "format edit <name> + \"<options>\""
    text: "Change or add single options, and keep the others"
  - args: "format remove <name>"
    text: "Remove an own format"
  - args: "set <variable> <value>|default"
    text: "Give a variable of the game another value while you record"
  - args: "set default"
    text: "Record with the values of the game again"
  - args: "set"
    text: "Show these variables with their values"
---

# afx_record

Records the game to a video file with sound.

<CommandUsage :name="$frontmatter.title" :usage="$frontmatter.usage" />

## Start recording

| Argument | Meaning | Default |
| --- | --- | --- |
| `file` | Name or path of the video. `{take}` in it becomes a [number](#take-numbers). Relative names are saved in `~/Movies`, or in [`AFX_OUTPUT_DIR`](/cli/reference#environment-variables). | Required |
| `fps` | Frames per second, from 1 to 2000 | 60 |
| `formats` | One [format](#formats), or up to four with commas between them | `h264` |
| `slow` | How many times slower than the game, from 1 to 10 | 1 |
| `crf` | Quality of `h264`, from 1 (best picture) to 51 (smallest file). The other formats do not use it | 16 |

Examples:

```
afx_record start clip.mp4
afx_record start edit.mov 60 prores
afx_record start slowmotion.mp4 60 h264 5
afx_record start small.mp4 60 h264 1 23
afx_record start both.mov 60 prores,h264
```

## Formats

| Format | File | Video | Sound |
| --- | --- | --- | --- |
| `h264` | `.mp4` | H.264, high quality | AAC, 320 kbit/s |
| `prores` | `.mov` | ProRes 422 HQ | Uncompressed |
| `hevc` | `.mp4` | HEVC with 10 bit. Smaller files than `h264`. Needs a Mac with Apple silicon | AAC, 320 kbit/s |
| `prores4444` | `.mov` | ProRes 4444, with the full color of every pixel | Uncompressed |
| `lossless` | `.mkv` | FFV1, exactly the colors that the game drew | Uncompressed |
| `png` | A folder | One picture for each frame: `clip/000001.png`, `clip/000002.png` | A WAV file next to the folder |

If you leave out the extension, the right one is added.

With several formats, the first one gives the video its usual name. The others add their own: `afx_record start clip 60 prores,h264` makes `clip.mov` and `clip h264.mp4`. All of them have the same pictures.

A recording can have up to 12 files, with those of the [layers](#layers).

[Which format do I need?](/guides/formats) The guide also shows how to make formats of your own.

### Your own formats

```
afx_record format add small mp4 "-c:v libx264 -crf 26 -preset slow"
afx_record start clip 60 small
```

A format has a name, a file ending and options for ffmpeg, the program that makes the video files.

- The name has up to 20 letters, digits, `-` and `_`, and begins with a letter.
- The ending is `mp4`, `mov` or `mkv`, or for a folder of pictures `png`, `tga`, `bmp` or `tiff`.
- The options must have `-c:v`, which chooses the encoder. Only options for quality are possible: `-c:v`, `-crf`, `-qp`, `-q:v`, `-b:v`, `-maxrate`, `-bufsize`, `-preset`, `-tune`, `-profile:v`, `-level`, `-pix_fmt`, `-g`, `-bf`, `-pred`, `-compression_level`, `-tag:v`, `-c:a` and `-b:a`. So a format from somebody else can never touch your other files.

`afx_record format edit small + "-crf 20"` changes only the quality and keeps the rest. Without the `+`, the new options take the place of all old ones.

FragFX tries each format before a recording starts. If ffmpeg does not accept it, the console shows why, and nothing is recorded.

The console forgets your formats when the game closes. The [app](/desktop/guide#formats) keeps them.

## Motion blur

```
afx_record blur 8
afx_record start clip.mov 60 prores
```

Fast movements get smooth like in a film. The game draws each picture of the video several times, at slightly different moments, and FragFX adds these drawings up.

| Argument | Meaning | Default |
| --- | --- | --- |
| `samples` | How many drawings make one picture, from 2 to 64. 8 is good, 16 is very good | Required |
| `shutter` | How long the camera sees, from 1 to 360 degrees. 180 is like a film camera, 360 is twice as much blur | 180 |
| `trail` | How much of the picture before stays, from 0 to 90 percent. Bright things then leave a line behind them | 0 |

Recording takes up to `samples` times as long. `afx_record blur off` ends it. [The guide shows the difference](/guides/motion-blur).

[Layers](#layers) have the same blur and still fit over each other.

## Sound

| Command | What you get |
| --- | --- |
| `afx_record sound video` | The sound is in the video. This is the default |
| `afx_record sound file` | The video is silent, and `clip.wav` is next to it |
| `afx_record sound both` | Both |
| `afx_record sound off` | No sound |

The WAV file has the same length as the video. If you record only pictures, there is no video that can hold the sound, so `video` makes the WAV file too.

## Take numbers

Write `{take}` where a number should be, and FragFX counts for you:

```
afx_record start "ace {take}" 60 prores
```

The first recording is `ace 1.mov`, the next one `ace 2.mov`. FragFX takes the smallest number for which none of the files exists.

## Slow motion

With `slow` at 5, two seconds of the game become ten seconds of video. It works as in [job files](/guides/render-jobs#slow-motion): the motion stays smooth, and the sound gets slower and deeper. Frames per second times `slow` can be at most 2000.

## Layers

If you have added [layers](/commands/afx_layer) such as `players` or `world`, `afx_record` saves each of them in a file of its own next to the video. A layer can have [formats of its own](/commands/afx_layer#settings).

## Values of the game

The game has many numbers that change its picture. They are called variables. `afx_record set` changes one only while you record, and the game gets its own value back at the end, also after an error:

```
afx_record set mat_postprocess_enable 0
afx_record start clip.mp4
afx_record stop
```

| Example | What it does |
| --- | --- |
| `mat_postprocess_enable 0` | No glow, no dark corners and no other color changes at the end |
| `mat_force_tonemap_scale 1` | Always the same brightness, instead of getting used to light and shadow |
| `r_drawdecals 0` | No bullet holes, blood and graffiti |

The value is for all recordings until you type `afx_record set mat_postprocess_enable default` or close the game. `afx_record set default` removes all of them.

Up to 16 variables are possible, with numbers as values and names that begin with `mat_`, `r_`, `fog_`, `cl_` or `glow_`. For a single layer, use [`variables` of `afx_layer`](/commands/afx_layer#picture-settings). In job files, use [`game_settings`](/guides/render-jobs).

## Stop recording

The file is ready when the console prints `saved` with its name, length and resolution. If you quit the game while recording, the video is completed first.

## Good to know

- Every rendered frame is recorded. If the computer is too slow, the game waits, and the video stays smooth.
- Recording is usually slower than real time: about 27 frames per second at 1710x1080 on an M5 Mac.
- Existing files are never overwritten.
- If the game crashes, the picture is not lost. [FragFX saves it](/cli/reference#after-a-crash) as `clip (recovered).mp4` next to where the video would have been, without sound.
- The video has the resolution of the game window, and the game limits that to the size of the display. [Job files and the app](/guides/render-jobs#videos-larger-than-your-display) can change the display for larger videos. Changing the resolution ends the recording with an error.
- Nothing is recorded as sound while the demo is paused.
- ffmpeg is required. If it is not found, set [`AFX_FFMPEG`](/cli/reference#environment-variables).

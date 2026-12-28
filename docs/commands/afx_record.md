---
title: afx_record
description: "Record CS:GO demos on macOS to H.264 or ProRes video with sound, at any frame rate."
summary: "Record video with sound"
usage:
  - args: "start <file> [fps] [h264|prores] [slow] [crf]"
    text: "Start recording to a file"
  - args: "stop"
    text: "Stop and finish the video"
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
| `file` | Name or path of the video. Relative names are saved in `~/Movies`, or in [`AFX_OUTPUT_DIR`](/cli/reference#environment-variables). | Required |
| `fps` | Frames per second, from 1 to 2000 | 60 |
| `h264` or `prores` | Video format | `h264` |
| `slow` | How many times slower than the game, from 1 to 10 | 1 |
| `crf` | Quality of `h264`, from 1 (best picture) to 51 (smallest file). `prores` has no choice | 16 |

Examples:

```
afx_record start clip.mp4
afx_record start edit.mov 60 prores
afx_record start slowmotion.mp4 60 h264 5
afx_record start small.mp4 60 h264 1 23
```

| Format | File | Video | Sound |
| --- | --- | --- | --- |
| `h264` | `.mp4` | H.264, high quality | AAC, 320 kbit/s |
| `prores` | `.mov` | ProRes 422 HQ | Uncompressed |

If you leave out the extension, the right one is added.

## Slow motion

With `slow` at 5, two seconds of the game become ten seconds of video. It works as in [job files](/guides/render-jobs#slow-motion): the motion stays smooth, and the sound gets slower and deeper. Frames per second times `slow` can be at most 2000.

## Layers

If you have added [layers](/commands/afx_layer) such as `players` or `world`, `afx_record` saves each of them in a file of its own next to the video.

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

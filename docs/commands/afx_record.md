---
title: afx_record
description: "Record CS:GO demos on macOS to H.264 or ProRes video with sound, at any frame rate."
summary: "Record video with sound"
usage:
  - args: "start <file> [fps] [h264|prores]"
    text: "Start recording to a file"
  - args: "stop"
    text: "Stop and finish the video"
---

# afx_record

Records the game to a video file with sound.

<CommandUsage :name="$frontmatter.title" :usage="$frontmatter.usage" />

## Start recording

| Argument | Meaning | Default |
| --- | --- | --- |
| `file` | Name or path of the video. Relative names are saved in `~/Movies`, or in [`AFX_OUTPUT_DIR`](/guides/command-line#environment-variables). | Required |
| `fps` | Frames per second, from 1 to 2000 | 60 |
| `h264` or `prores` | Video format | `h264` |

Examples:

```
afx_record start clip.mp4
afx_record start slowmotion.mp4 300
afx_record start edit.mov 60 prores
```

| Format | File | Video | Sound |
| --- | --- | --- | --- |
| `h264` | `.mp4` | H.264, high quality | AAC, 320 kbit/s |
| `prores` | `.mov` | ProRes 422 HQ | Uncompressed |

If you leave out the extension, the right one is added.

## Stop recording

The file is ready when the console prints `saved` with its name, length and resolution. If you quit the game while recording, the video is completed first.

## Good to know

- Every rendered frame is recorded. If the computer is too slow, the game waits, and the video stays smooth.
- Recording is usually slower than real time: about 27 frames per second at 1710x1080 on an M5 Mac.
- Existing files are never overwritten.
- The video has the resolution of the game window, and the game limits that to the size of the display. Changing the resolution ends the recording with an error.
- Nothing is recorded as sound while the demo is paused.
- ffmpeg is required. If it is not found, set [`AFX_FFMPEG`](/guides/command-line#environment-variables).

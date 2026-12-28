---
description: "Which video format to choose for CS:GO clips on macOS: H.264, HEVC, ProRes, ProRes 4444, lossless FFV1 or PNG pictures, and how to use your own FFmpeg options as in HLAE (advancedfx)."
---

# Video Formats

A format decides how the pictures of your recording are packed into a file. Some files are small, others keep every detail for your editing program.

## Which one do I need?

| You want to | In the app | In the console and in job files |
| --- | --- | --- |
| Cut the clip in Final Cut Pro, DaVinci Resolve or Premiere | **Editing** | `prores` |
| Send or upload the clip as it is | **Sharing** | `h264` |
| Save space at the same quality | **Small, high quality** | `hevc` |
| Change colors a lot, or cut out a color | **Editing, full color** | `prores4444` |
| Keep exactly what the game drew | **Lossless** | `lossless` |
| Work in Blender or After Effects with single pictures | **Pictures** | `png` |

If you are not sure, take **Editing**. You can always make a small file from it later, but not the other way round.

::: warning Lossless files need the right player
The `.mkv` files of **Lossless** do not open in QuickTime Player, and many editing programs do not read them. [VLC](https://www.videolan.org/vlc/) plays them. They are good for an archive, from which FFmpeg makes any other file.
:::

**Small, high quality** uses the video chip of your Mac and needs Apple silicon, that is an M1 or newer.

## Choose the format

1. Open **Export**, or **Recording** in the panel of Studio. Both show the same settings.
2. Choose under **Made for** what the clip is for. The line below says what kind of file you get.
3. Record or render as usual.

### Two files at once

Click **Add a second file** and choose another format. You record once and get both, for example a large file for editing and a small one to show a friend. Up to four are possible.

The first file has the usual name. The others have the name of their format at the end: `ace.mov` and `ace h264.mp4`.

### Another format for a layer

Open the settings of a [layer](/desktop/guide#layers) and choose under **Format**. A cut out layer, such as **Players**, needs a format that can be transparent. The others cannot be chosen there.

## Make a format of your own

1. Click **Make an own format**.
2. Type a short name, such as `small`.
3. Choose the encoder and the quality, and click **Save**.

If you know FFmpeg, the program that writes the files, open **Options for FFmpeg** and type them yourself. These are tried and work:

| For | Name | Ending | Options |
| --- | --- | --- | --- |
| Sharing in a messenger | `small` | `mp4` | `-c:v libx264 -crf 26 -preset slow -b:a 160k` |
| Uploading in high quality | `upload` | `mp4` | `-c:v libx264 -crf 14 -preset slow -bf 2 -g 30` |
| Editing on an older or full Mac | `light` | `mov` | `-c:v prores_ks -profile:v 1` |
| An archive with a small loss | `archive` | `mkv` | `-c:v libx265 -crf 12 -preset medium -c:a flac` |
| Pictures for older programs | `tga` | `tga` | `-c:v targa` |

Only [options for quality](/commands/afx_record#your-own-formats) are possible. FFmpeg can also read and write other files, and FragFX does not let a format do that. This way you can use a job file or a format from somebody else without worry.

FragFX tries each format before it records. If it does not work, you see the reason at once and not after an hour.

## The same in the console

```
afx_record start ace 60 prores,h264
afx_record format add small mp4 "-c:v libx264 -crf 26 -preset slow -b:a 160k"
afx_record start ace-small 60 small
afx_layer set players format png
```

All commands are on the page of [`afx_record`](/commands/afx_record#formats), and [job files](/guides/render-jobs#formats) can do the same.

---
description: "Record CS:GO clips with real motion blur on macOS: how many samples you need, what the shutter does and how long it takes. The FragFX counterpart of the sampler in HLAE's (advancedfx) mirv_streams settings."
---

# Motion Blur

A film camera does not see one sharp moment but everything that happens while its shutter is open. So fast things are blurred, and the movement looks smooth. A game draws only sharp moments. FragFX lets it draw several for each picture of your video and adds them up, as a camera would.

| Without | With motion blur, 16 drawings |
| --- | --- |
| ![A fast turn of the camera, every edge is sharp](/blur-off.webp) | ![The same moment, the picture is blurred smoothly along the turn](/blur-16.webp) |

## Switch it on

1. Open **Recording** in the panel of [Studio](/desktop/guide#studio), or go to **Export**.
2. Choose **Good** under **Motion blur**.
3. Record a short part first, and watch it. A paused picture shows more than the running video.

While you play the demo, the game looks as usual. The blur is only in the files.

## How many drawings?

All pictures below show the same moment of a very fast turn:

| 2 drawings | 4 drawings |
| --- | --- |
| ![Everything is there twice](/blur-2.webp) | ![Edges have steps](/blur-4.webp) |

| 8 drawings, **Good** | 16 drawings, **Very good** |
| --- | --- |
| ![Fine steps at bright edges](/blur-8.webp) | ![No steps](/blur-16.webp) |

- **2 and 4** are only for a quick look. You see things twice or in steps.
- **8** is enough for most clips.
- **16** is for very fast turns and flicks.
- **Own** goes up to 64. That helps only if you still see steps.

Each drawing takes time. This is how long a Mac with an M5 chip needed for 10 seconds of video with 1280 x 720 at 60 fps:

| Drawings | Time |
| --- | --- |
| Off | 15 seconds |
| 2 | 30 seconds |
| 4 | 1 minute |
| 8 | 1 minute 45 seconds |
| 16 | 3 minutes 25 seconds |

Larger pictures and [layers](/desktop/guide#layers) take longer.

## Shutter

**Shutter** says how long the camera sees, in degrees as with film cameras. More degrees mean more blur.

| Shutter | Looks like |
| --- | --- |
| 90° | Short blur, for fights where you want to see everything |
| 180° | A film camera. This is the usual choice |
| 360° | Long and soft blur, for camera flights |

## Trails

**Trails** keeps a part of the picture before, so bright things such as shots leave a line. It is an effect and not what a camera does. Start with 30 %.

## Slow motion

Motion blur works with slow motion too. Together they need many drawings: 5 times slower with 8 drawings at 60 fps are 2400 for each second of the match. If a combination is not possible, FragFX says so and names the most drawings that are.

## Good to know

- You can still read the HUD, because it stands still. Only what moves in it, such as the radar, is blurred too.
- Layers have the same blur and fit over each other, also players in front of the map.
- [Effects](/guides/reshade-effects) such as film grain come after the blur. They stay as strong as without it.
- Do not add motion blur in your editing program as well.

## In the console and in job files

```
afx_record blur 8
afx_record blur 16 shutter=360 trail=30
afx_record blur off
```

See [`afx_record`](/commands/afx_record#motion-blur) and [job files](/guides/render-jobs#motion-blur).

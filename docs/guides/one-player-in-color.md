---
description: "Show one player in color and everything else in black and white in a CS:GO clip on macOS: record one player as a file of its own, as with HLAE's (advancedfx) mirv_streams, and stack it in a free editing program."
---

# One Player in Color

The whole picture is black and white, and only one player keeps the colors. This page shows every step, from the demo to the finished video. <Badge type="warning" text="experimental" />

## How it works

FragFX records the same moment as two videos:

| File | What is in it |
| --- | --- |
| `take 1.mp4` | The usual video, with sound |
| `take 1 players.mov` | Only the one player with the weapon. Everything else is transparent, like glass |

In an editing program you take the color out of the usual video and put the player on top. If somebody stands in front of the player, the second file has a gap there, so both videos always fit.

## 1. Choose the view

You must see the player from outside. In the player's own view there are only hands and a weapon.

1. Drop your demo into [the app](/desktop/), and open the moment in **Studio**.
2. Switch on **Free camera**, or make a [camera flight](/desktop/guide#make-a-camera-flight). The player should be large in the picture.
3. Choose **None** under **HUD**. Otherwise the HUD becomes black and white too.

## 2. Record only this player

1. Open **Layers** on the right and check **Players**.
2. Click the button next to the eye. The settings of the layer open.
3. Under **Which players** choose the name of the player. Do not choose **Whoever is watched** here: with the free camera nobody is watched, and the file stays empty.
4. Click the eye at the top. The game's window shows the player in front of gray squares. The squares are the transparent part.
5. Go to the beginning of the moment and play the demo. Click **Record**, and click it again at the end.
6. Click **Show in Finder**. You see both files.

::: tip More than one player
Choose the next name under **Add another player**.
:::

## 3. Stack the videos

This example uses [Shotcut](https://shotcut.org) 26.11, which is free. Other programs work the same way; only the names of the buttons are different.

1. Open Shotcut. Under **New Project**, type a **Project name** and click **Start**. Leave **Video mode** on **Automatic**.
2. Click **Open File** and choose the usual video. Click **+** under the **Playlist** on the left. Do the same with the file of the player.
3. Drag the usual video from the playlist to the very left of the timeline. This makes the track **V1**.
4. Click an empty place in the timeline and press <kbd>⌘</kbd> <kbd>I</kbd>. This adds the empty track **V2** above. Drag the file of the player to the very left of it.
5. Click the usual video on the timeline, then click **Filters** at the top. Click **+**, type `Saturation` and choose it. Drag **Level** to 0. The picture is now black and white, and the player still has the colors.
6. Click **Export** at the top, then **Export Video/Audio**. Choose a place and click **Save**.

To let the color disappear slowly, use the keyframes of the filter: a high **Level** at the beginning, and 0 a second later.

## Other looks with the same two files

- **A dark or blurred background.** Add another filter to the usual video, such as **Brightness** or a blur.
- **The player as a flat shape.** In the settings of the layer, choose **One color** for the player.

## If something looks wrong

- **The file of the player is empty.** Look at **Which players**. The name must be a player of this demo, and the player must be in the picture.
- **The player has a bright outline.** The game draws it for spectators. Type `spec_show_xray 0` in the [console](/guides/first-recording) of the game before you record.
- **You see only the player on black.** Your program cannot read the transparency of ProRes 4444. Choose the green background in the settings of the layer, and record again. Then remove the green with the effect that is called chroma key or green screen.

## Next

- Read what else you can do with a layer: [Change what a layer shows](/desktop/guide#change-what-a-layer-shows).
- [Effects from ReShade Presets](/guides/reshade-effects) gives a layer film grain, other colors and more.
- [A Name Behind a Player](/guides/name-behind-a-player) uses the map as a third file.

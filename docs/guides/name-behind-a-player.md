---
description: "Put a name or a title behind a player in a CS:GO clip on macOS, step by step: record the players and the map as separate videos, like HLAE's (advancedfx) mirv_streams, and stack them in a free editing program."
---

# A Name Behind a Player

You have seen it in many frag movies: a big name stands in the map, and the player walks in front of it. This page shows every step, from the demo to the finished video. You need no experience with editing in layers.

## How it works

A normal video is one flat picture, so a text can only be on top of everything. FragFX can record the same moment as several videos:

| File | What is in it |
| --- | --- |
| `r07_kolt.mp4` | The usual video, with sound |
| `r07_kolt world.mp4` | Only the map |
| `r07_kolt players.mov` | Only the players and weapons. Everything else is transparent, like glass |

In an editing program you stack them like sheets of paper: the map at the bottom, the name on it, the players on top. All files have the same length and fit each other exactly.

## 1. Choose a moment

The effect works best when a player is large in the picture and moves in front of the place where the name will be.

1. Drop your demo into [the app](/desktop/). You see the moments of the match.
2. Click the kills that you want, and choose the settings of the clip on the right as usual.
3. Choose **None** or **Kill feed** under **HUD**. The layers **Map** and **Players** never have the HUD.

## 2. Switch on two layers

1. Open **Layers** in the same place.
2. Check **Map** and **Players**.
3. Click **Make clips**.

To see the layers before you record, open the moment in Studio instead. There, the eye next to a layer shows it in the game's window. [More about layers](/desktop/guide#layers)

## 3. Render

1. Click **Export** at the top, then **Render**. With layers this takes longer than usual, because the game draws every picture several times.
2. When the clip is ready, click **Show in Finder**. You see the three files.

## 4. Stack the videos

This example uses [Shotcut](https://shotcut.org) 26.11, which is free. Other programs work the same way; only the names of the buttons are different.

The **Timeline** is the area at the bottom. It has one row for each video, called a track. A higher track covers the tracks below it. At the end you have four:

| Track | What is on it |
| --- | --- |
| V4 | The players |
| V3 | The name |
| V2 | The map |
| V1 | The usual video. The map covers its picture, so it only gives the sound |

1. Open Shotcut. Under **New Project**, type a **Project name** and click **Start**. Leave **Video mode** on **Automatic**: the project then takes the size and the frame rate of your clip.
2. Click **Open File** and choose `r07_kolt.mp4`. It opens in the player. Click **+** under the **Playlist** on the left to put it into the list. Do the same with the other two files.
3. Drag `r07_kolt.mp4` from the playlist to the very left of the timeline. This makes the track **V1**.
4. Click an empty place in the timeline and press <kbd>⌘</kbd> <kbd>I</kbd>. This adds the empty track **V2** above. Drag `r07_kolt world.mp4` to the very left of it. You now see the map without players and without the HUD.
5. Click **Generate** > **Text**. Type the name and click **Add To Timeline**. Shotcut puts it on a new track, **V3**.
6. Click an empty place in the timeline and press <kbd>⌘</kbd> <kbd>I</kbd> again. Drag `r07_kolt players.mov` to the very left of the new track, **V4**. The players now stand in front of the name.
7. Click the name on the timeline, then click **Filters** at the top. Scroll down in the settings of the text and uncheck **Use font size**: the name now fills its frame. Drag the edges of the frame in the picture until the name has the right size and place. The settings have its font and color too.
8. The name is longer than the videos. Drag its right end on the timeline to the left until it is as long as they are.
9. Click **Export** at the top, then **Export Video/Audio**. Choose a place and click **Save**.

## If something looks wrong

- **The name is in front of the player.** The order of the tracks is wrong. From top to bottom it must be: players, name, map, usual video.
- **You see only the players on black.** Your program cannot read the transparency of ProRes 4444. Open the settings of the layer **Players** in FragFX, choose the green background, and render again. Then remove the green with the effect that is called chroma key or green screen.
- **You see bright outlines of players on the walls.** The game shows spectators where hidden players are, and these outlines belong to the layer **Players**. To make the clip without them, click **Kill feed, sounds, game settings** in **Export** before you render, and write `spec_show_xray 0` into **Game settings**. In Studio, type the same in the [console](/guides/first-recording) of the game and press Enter
- **There is a dark or bright line around the players.** See [Dark or bright edges](/commands/afx_layer#dark-or-bright-edges).
- **The weapon in the hands covers the name.** Open the settings of the layer **Players** and switch off **With the weapon in the hands**. The usual video still has it.

## Next

- Use the same way of stacking for [one player in color](/guides/one-player-in-color).
- Use **Distance** for fog or a blurred background: near is dark, and far is bright.
- Move the name together with the camera. Many editing programs call this motion tracking.
- Read about all kinds of layers and their files in [`afx_layer`](/commands/afx_layer).

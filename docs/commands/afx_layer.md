---
title: afx_layer
description: "Record the players, the map, the HUD and the depth of a CS:GO demo as separate videos on macOS. The FragFX counterpart of HLAE's (advancedfx) mirv_streams."
summary: "Record players, map, HUD and depth as files of their own"
usage:
  - args: "add <kind> [name]"
    text: "Add a layer. Without a name, it is called like its kind"
  - args: "remove <name>|all"
    text: "Remove a layer, or all of them"
  - args: "list"
    text: "Show all layers with their settings"
  - args: "move <name> <place>"
    text: "Move a layer to another place in the list"
  - args: "show <name>|all|none"
    text: "Show a layer in the game's window, all of them beside each other, or the usual picture"
  - args: "set <name> <setting> <value>"
    text: "Change a setting of a layer"
---

# afx_layer

Records parts of the picture as files of their own. A layer is one of these parts: only the players, only the map, only the HUD (everything the game draws on top, such as the health and the kill feed), or how far away everything is.

In an editing program you put the layers on top of each other and place something in between, for example a name that stands **behind** a player: [see every step](/guides/name-behind-a-player). Every layer has the same pictures at the same moments, so they fit exactly.

<CommandUsage :name="$frontmatter.title" :usage="$frontmatter.usage" />

## Your first layers

1. Open a demo, and go to the moment that you want to record.
2. Open the console. That is the game's window for typing commands. Type:

   ```
   afx_layer add world
   afx_layer add players
   afx_layer show all
   ```

   The window shows the map without players, and beside it the players alone. The gray squares behind them mean that nothing is there: this part of the video is transparent.
3. Type `afx_layer show none` to see the usual picture again. The layers are still there.
4. Record as usual with [`afx_record`](/commands/afx_record):

   ```
   afx_record start ace.mp4
   afx_record stop
   ```

You get three files: `ace.mp4` is the usual video with sound, `ace world.mp4` is the map, and `ace players.mov` has the players. Put `ace players.mov` over `ace world.mp4`, and you see the usual picture without the HUD.

`afx_layer remove all` removes the layers, and the next recording is a single video again.

## Kinds

| Kind | What it shows |
| --- | --- |
| `clean` | The usual picture without the HUD |
| `world` | The map without players, weapons and shells. Shadows of players stay |
| `players` | Only players and weapons, on a transparent background |
| `hud` | Only the HUD, on a transparent background |
| `mask` | Players and weapons white, everything else black |
| `depth` | How far away everything is: near is dark, far is bright |
| `world-depth` | The same for the map without players |
| `players-depth` | The same for players and weapons. Everything else is white |

Smoke, fire and walls cover players in `players` and `mask` just as in the usual picture.

The bright outlines that show players through walls belong to the players: `players` has them, `world` and `mask` do not. If you do not want them at all, type `spec_show_xray 0`, a command of the game. For clips, write it into [Game settings](/desktop/guide#render-clips).

You can have up to 8 layers, also several of one kind. Then give each a name of its own:

```
afx_layer add depth near
afx_layer add depth everything
```

## Settings

`afx_layer set players weapon off` leaves the weapon in your hands out of the layer `players`. These are all settings:

| Setting | Values | For | Default |
| --- | --- | --- | --- |
| `record` | `on`, `off`: leaves the layer out of recordings without removing it | all kinds | `on` |
| `weapon` | `on`, `off`: the weapon in the hands of the player whose view you see | `clean`, `players`, `mask`, `depth`, `players-depth` | `on` |
| `hud` | `on`, `off` | `clean`, `world` | `off` |
| `background` | `clear` (transparent), `black`, `white`, `green` | `players`, `hud` | `clear` |
| `alpha` | `straight`, `premultiplied`. See [Dark or bright edges](#dark-or-bright-edges) | `players`, `hud` | `straight` |
| `near`, `far` | The distances that are black and white, in units of the game. A player is 72 units tall | depth | `10`, `3000` |
| `curve` | `linear`, `log`, `inverse`. The last two show more differences near the camera | depth | `linear` |
| `as` | `video`, or `exr` for [exact distances](#exact-distances) | depth | `video` |

`afx_layer list` shows the settings of every layer. If you type a wrong one, the console tells you which ones are possible.

## Files

The files are next to the usual video and have its name, followed by the name of the layer.

| Layer | File |
| --- | --- |
| `clean`, `world` | The same format as the recording, H.264 or ProRes 422 HQ |
| `players`, `hud` | ProRes 4444 in `.mov`, with transparency |
| `players`, `hud` with another `background` | The same format as the recording |
| `mask` | The same format as the recording |
| Depth | ProRes 4444 in `.mov`, gray with 10 bits |
| Depth with `as exr` | A folder with an OpenEXR picture for each frame |

ProRes 4444 keeps transparency, which H.264 cannot. The files are large: see [Speed and size](#speed-and-size).

Only the usual video has sound. If one of the files exists already, nothing is recorded, and the console names the file.

### Exact distances

With `as exr`, each pixel is the distance from the camera in units of the game, not a shade of gray. Programs for effects, such as Blender, Nuke or After Effects, read these pictures. `near`, `far` and `curve` do not change them.

### Dark or bright edges

If you see a dark or bright line around the players or the HUD in your editing program, it expects the other way of storing half transparent pixels. Look for a setting called alpha in your program first: it should be **straight**. If there is none, type `afx_layer set players alpha premultiplied` and record again.

## Speed and size

The game draws each picture again for some layers. `afx_layer list` tells how many times. Layers with `record off` do not count, because they are not in a recording.

| Layers | Extra drawings |
| --- | --- |
| `clean`, `depth` | 0. With `weapon off`, `clean` needs 1 |
| `world`, `world-depth` | 1 for both together |
| `mask`, `players-depth` | 2 for both together |
| `players` | 3, and then `world` and `mask` cost nothing more |
| `hud` | 2 |

So a recording with layers takes longer. In our tests with 1280 x 720, `world` and `players` together took about three times as long as the usual video alone, and all eight kinds about ten times. The finished videos play smoothly all the same, and layers with `record off` cost nothing.

These are the sizes for one second of video with 1280 x 720 and 60 fps. With 1920 x 1080, expect a bit more than twice as much.

| File | Size of one second |
| --- | --- |
| `clean`, `world` in H.264 | 1 to 2 MB, like the usual video |
| `mask` in H.264 | Less than 1 MB |
| `players` | 2 to 17 MB. The larger the players and the weapon in the picture, the more |
| `hud` | 30 MB |
| `depth`, `world-depth`, `players-depth` | 2 to 5 MB |
| Depth with `as exr` | 160 MB |

## Good to know

- Layers work only while a demo plays.
- The usual video always has the usual picture, also while the window shows a layer.
- Colors in half transparent parts of the HUD can look a little different from the game when the layer is over another picture. Editing programs mix them in another way.
- If a layer cannot be written, the recording ends and the console says why. The other files keep what was recorded until then.
- A recording with layers also ends when less than 500 MB are free on the disk. All files keep what was recorded until then.
- If the game crashes, the pictures of all layers are saved [like those of the usual video](/cli/reference#after-a-crash).
- Layers last until you remove them or close the game. If [the app](/desktop/guide#layers) is open, it keeps them for the next start. You can do all of this there with the mouse too.

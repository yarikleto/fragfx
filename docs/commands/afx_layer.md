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
  - args: "rule add <name> <option>=<value> ..."
    text: "Choose how a layer draws something: hide it, color it, or show only one player"
  - args: "rule edit <name> <number> <option>=<value> ..."
    text: "Change a rule"
  - args: "rule move <name> <number> <number>"
    text: "Move a rule to another place in the list. The first rule that fits counts"
  - args: "rule remove <name> <number>"
    text: "Remove a rule"
  - args: "rule list|clear <name>"
    text: "Show all rules of a layer, or remove them"
  - args: "pick [<x> <y>]"
    text: "Name what is in the middle of the picture, or at another place"
  - args: "effect <layer> list"
    text: "Show the effects of a layer with their settings"
  - args: "effect <layer> <effect> on|off"
    text: "Switch an effect on or off"
  - args: "effect <layer> <effect> <setting> <value>|default"
    text: "Change a setting of an effect, or go back to the one in the preset"
  - args: "effect <layer> save <file>"
    text: "Save the effects with your changes as a new preset"
  - args: "effect folder add|remove <folder>"
    text: "Choose where FragFX looks for effect files"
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
| `format` | One or more [formats](/commands/afx_record#formats) with commas, such as `png` or `prores4444,png`. `default` is the format of the video, and `prores4444` for a transparent layer. A transparent layer needs a format that can keep it: `prores4444`, `lossless` or `png` | all kinds, not with `as exr` | `default` |
| `weapon` | `on`, `off`: the weapon in the hands of the player whose view you see | `clean`, `players`, `mask`, `depth`, `players-depth` | `on` |
| `hud` | `on`, `off` | `clean`, `world` | `off` |
| `background` | `clear` (transparent), `black`, `white`, `green` | `players`, `hud` | `clear` |
| `alpha` | `straight`, `premultiplied`. See [Dark or bright edges](#dark-or-bright-edges) | `players`, `hud` | `straight` |
| `near`, `far` | The distances that are black and white, in units of the game. A player is 72 units tall | depth | `10`, `3000` |
| `curve` | `linear`, `log`, `inverse`. The last two show more differences near the camera | depth | `linear` |
| `as` | `video`, or `exr` for [exact distances](#exact-distances) | depth | `video` |

The kinds `clean` and `world` have [more settings for the picture](#picture-settings).

`afx_layer list` shows the settings of every layer. If you type a wrong one, the console tells you which ones are possible.

## Rules

With rules you choose what a layer shows and in which color. This makes a layer with a black map, where only players and effects are left:

```
afx_layer add clean dark
afx_layer rule add dark part=map color=#000000
afx_layer rule add dark part=props color=#000000
afx_layer rule add dark part=sky color=#000000
afx_layer show dark
```

A rule says first **what it is for**, then **how that is drawn**. A rule that is for nothing in particular is for everything. If several rules fit the same thing, only the first one counts, so put exceptions at the top: `afx_layer rule move dark 3 1` makes the third rule the first.

The usual video never changes. Rules are only for their layer.

### What a rule is for

| Option | Meaning |
| --- | --- |
| `part` | A part of the picture, see [the list below](#parts) |
| `player` | One player with weapon and gloves: a SteamID64, `#5` for the number in the match, `key:4` for the key that shows this player, or `watched` for the player whose view you see. `afx_killfeed players` lists the numbers |
| `team` | `t` for terrorists, `ct` for counter-terrorists |
| `material`, `model`, `group`, `shader` | Names that the game uses. `*` stands for any text, as in `material=*metal*`. [`afx_layer pick`](#find-out-what-something-is-called) tells you these names |

If a rule has several of them, all must be true: `part=outlines team=t` is for the outlines of terrorists.

### How it is drawn

| Option | Meaning |
| --- | --- |
| `look=show` | As usual. Good for exceptions |
| `look=hide` | Not drawn. You see what is behind it |
| `look=cover` | Not drawn, but it still covers what is behind it. In `players` this leaves a gap |
| `color=#ff8000` | One flat color, without light and shadow. The six characters are the usual color code of editing programs |
| `tint=#ff8000` | The usual look, colored |
| `opacity=0.5` | Half transparent, from 0 to 1. A solid thing shows what the game has drawn before it: a player shows the wall behind, a wall mostly shows the sky |
| `swap=<material>` | Drawn with another material of the game. Ropes, sprites and particles stay as they are. A material that belongs to a map works only there |

`color` and `tint` cannot be in the same rule. In `mask` and depth layers, a rule can only show, hide or cover. A `hud` layer has no rules.

::: tip The color is not exactly mine
The game makes bright parts glow and changes all colors a little, for example at the start of a round. For the exact color, for keying in your editing program, type `afx_layer set dark bloom off`. A layer of the kind `players` always has these changes, so that it fits over the usual video. If you need exact colors there, use `clean` with `bloom off` and color everything else, as above.
:::

### One player alone

```
afx_layer add players one
afx_layer rule add one player=watched look=show
afx_layer rule add one part=figures look=cover
```

The first rule keeps the player whose view you see. The second one covers everybody else. Put `ace one.mov` over the usual video, and it fits exactly, also where another player stands in front.

For somebody else, use the number from `afx_killfeed players`, for example `player=#5`. [One player in color](/guides/one-player-in-color) shows every step in the app.

### Outlines in the colors of the teams

```
afx_layer add clean
afx_layer rule add clean part=outlines team=t color=#ff8000
afx_layer rule add clean part=outlines team=ct color=#3080ff
```

### Change rules

`afx_layer rule list one` shows the rules with their numbers. `afx_layer rule edit one 1 tint=#ff8000` changes only what you type. A minus takes something out of a rule: `afx_layer rule edit one 1 -tint`.

A layer can have up to 32 rules.

### Parts

| `part=` | What it is |
| --- | --- |
| `map` | Walls, floors and everything built into the map |
| `props` | Things that stand in the map and never move, such as cars and barrels |
| `sky` | The sky |
| `ropes` | Ropes and cables |
| `decals` | Marks on surfaces, such as bullet holes, blood and graffiti |
| `figures` | Players with their outlines and everything they carry |
| `players` | Only the bodies of players, with arms and gloves |
| `weapons` | Weapons |
| `stickers`, `stattrak` | Stickers and the kill counter on weapons |
| `shells`, `shell-smoke` | Shells that fly out of weapons, and their smoke |
| `outlines` | Bright outlines that show players through walls, and the lines behind thrown grenades. The lines belong to no player and no team |
| `models` | Other models that can move, such as doors and chickens |
| `particles` | Smoke, fire, explosions, sparks |
| `sprites` | The glow of lamps |
| `overlays` | Effects over the whole picture, and the ones the game calls effects, such as tracers |
| `screens` | Pictures and texts on screens in the map |
| `depth-only` | Things that you do not see, but that cover others |
| `missing` | Things whose material the game cannot find |
| `other` | Everything else |

### Find out what something is called

Pause the demo, and move the view until the thing is in the middle of the picture. Type `afx_layer pick`. The console lists everything at this point, from front to back:

```
From front to back:
  part=particles material=particle/vistasmokev1/vistasmokev1_smokegrenade group="Other textures" shader=Spritecard
  part=map material=decals/plaster011a group="World textures" shader=LightmappedGeneric
```

Copy what you need into a rule, for example `material=decals/plaster011a`. For another place, add how far it is from the left and from the top in percent: `afx_layer pick 25 60`.

If the window shows a layer, `pick` looks at this layer. Things that a rule hides are not in the list.

## Picture settings

These settings are for layers of the kinds `clean` and `world`:

| Setting | Values | Default |
| --- | --- | --- |
| `bloom` | `on`, `off`: the glow of bright parts, and the last changes of all colors | `on` |
| `blur` | `on`, `off`: blurs what is near or far, like a camera lens | `off` |
| `sharp-from`, `sharp-to` | Between these distances the picture is sharp, in units of the game. A player is 72 units tall | `0`, `500` |
| `blurred-until`, `blurred-from` | Nearer than the first and farther than the second distance, the blur is strongest | `0`, `2000` |
| `blur-size` | How strong the blur is, from 0 to 10 | `5` |
| `smoke-veil` | How gray the picture is while the camera is inside smoke, from 0 (not at all) to 1 (as usual). The clouds themselves are `part=particles` | `1` |
| `hidden-parts` | `on`, `off`: also draws parts of the map that the game leaves out, because the player cannot see them. Useful when a rule hides walls | `off` |
| `variables` | Values of the game only for this layer, such as `mat_postprocess_enable=0,r_drawdecals=0`, or `none` | `none` |

A sharp player in front of a blurred street:

```
afx_layer add clean film
afx_layer set film blur on
afx_layer set film sharp-to 300
afx_layer set film blurred-from 1200
afx_layer show film
```

Smoke is blurred like the things behind it.

`variables` takes up to 16 numbers, whose names begin with `mat_`, `r_`, `fog_`, `cl_` or `glow_`. The game has its own values again for all other pictures. To change a value for all pictures of a recording, use [`afx_record set`](/commands/afx_record#values-of-the-game). A few values, such as `cl_csm_enabled`, make the game work out all shadows again for each picture, which can take seconds.

## Effects

Layers of the kinds `clean` and `world` can use effects that were made for ReShade: film grain, other colors, sharpening, blur and many more. You need a **preset**, which is a file with a list of effects and their settings, and the effect files themselves. FragFX brings no effects of its own. [Effects from ReShade presets](/guides/reshade-effects) shows where to get them, and every step in the app.

```
afx_layer add clean film
afx_layer effect folder add "/Users/me/Movies/effects"
afx_layer set film effects "/Users/me/Movies/film.ini"
afx_layer show film
```

FragFX looks for effect files next to the preset, and in the folders that you add. Folders inside them count too. The layer now has the effects of the preset, in the same order and with the same settings. If the layer has the HUD (`hud on`), the effects change only the picture behind it. `afx_layer set film effects off` takes them all away.

If an effect cannot be used, the console names it and says why. The others still work. The same message comes at the start of a recording. FragFX leaves out effects that need compute shaders, a kind of program for the graphics card that the game's graphics on a Mac do not have.

### Change effects

`afx_layer effect film list` shows all effects of the layer:

```
Vignette@Vignette.fx, on
    Type Original (Original, New, TV style, Untitled 1, Untitled 2, Untitled 3, Untitled 4)
    Ratio 1 (0.15 to 6)
    Radius 2 (-1 to 3)
    Amount -0.5 * (-2 to 1)
    Slope 2 (2 to 16)
    Center 0.5,0.5 (0 to 1)
FilmGrain@FilmGrain.fx, off
```

A star marks what you have changed. After the name of a setting come its value and what is possible.

| Type | What happens |
| --- | --- |
| `afx_layer effect film FilmGrain on` | Switches an effect on, or with `off` off |
| `afx_layer effect film Vignette Amount -0.5` | Changes a setting. The list shows what is possible |
| `afx_layer effect film Vignette Amount default` | Goes back to the setting in the preset |
| `afx_layer effect film save "/Users/me/Movies/film 2.ini"` | Saves everything as a new preset, which the layer uses from then on |

Some settings have several numbers, such as colors. Write them with commas and without spaces: `0.5,0.5,1`. If two effects have the same name, add the file: `Vignette@Vignette.fx`.

The preset that you opened never changes, and `save` never replaces a file.

Effects that move, such as film grain, follow the pictures of the video. They have the right speed in the finished file, also in slow motion, and look the same when you record the moment again.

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

A layer with rules or picture settings that differ from the others is drawn on its own:

| Layer with its own look | Extra drawings |
| --- | --- |
| `clean`, `depth` | 1 for both together |
| `world`, `world-depth` | 1 for both together |
| `mask`, `players-depth` | 2 for both together |
| `players` | 4 |

Layers with exactly the same rules and settings share their drawings. The first time that a rule colors something, the picture can stop for a moment. Recordings miss nothing.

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

- Layers, rules and everything else on this page work only while a demo plays.
- The usual video always has the usual picture, also while the window shows a layer.
- Colors in half transparent parts of the HUD can look a little different from the game when the layer is over another picture. Editing programs mix them in another way.
- If a layer cannot be written, the recording ends and the console says why. The other files keep what was recorded until then.
- A recording with layers also ends when less than 500 MB are free on the disk. All files keep what was recorded until then.
- If the game crashes, the pictures of all layers are saved [like those of the usual video](/cli/reference#after-a-crash).
- Layers last until you remove them or close the game. If [the app](/desktop/guide#layers) is open, it keeps them for the next start. You can do all of this there with the mouse too.

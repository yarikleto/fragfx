---
description: "The FragFX counterparts of mirv_streams, mirv_campath and mirv_input, and the HLAE features that are still to come."
---

# Coming from HLAE

FragFX commands start with `afx_` instead of `mirv_`. They cover similar needs, but they are not copies: names, arguments and file formats are different.

| You want to | HLAE | FragFX |
| --- | --- | --- |
| Start the game from a window | HLAE.exe, Launch CS:GO | [The desktop app](/desktop/) |
| Record a video | `mirv_streams record` | [`afx_record`](/commands/afx_record) |
| Record players, map, HUD or depth apart | `mirv_streams add` | [`afx_layer`](/commands/afx_layer) |
| Make a camera path | `mirv_campath` | [Studio in the app](/desktop/guide#make-a-camera-flight), or [`afx_path`](/commands/afx_path) |
| Fly freely through a demo | `mirv_input camera` | [Studio in the app](/desktop/guide#fly-the-camera), or [`afx_cam`](/commands/afx_cam) |
| Hide, change, mark or make up kills | `mirv_deathmsg` | [The app](/desktop/guide#kill-feed-and-sounds), or [`afx_killfeed`](/commands/afx_killfeed) |
| Leave out single sounds, radio, announcer or music | `mirv_snd_filter` | [The app](/desktop/guide#kill-feed-and-sounds), or [`afx_mute`](/commands/afx_mute) |
| Go to a place in the demo | `mirv_skip` | [The timeline in Studio](/desktop/guide#go-through-the-demo) |
| Render a list of clips | Not built in | [Choose kills in the app](/desktop/guide#choose-kills), or [write a list](/guides/render-jobs) |

You do not have to remember our names: press <kbd>⌘</kbd> <kbd>K</kbd> in the app and type the HLAE name.

## Good to know

- **Camera paths need two points**, not four. HLAE's XML files can be opened and saved, see [Camera paths](#camera-paths).
- **Recording gives you a finished video** with sound. [Layers](/commands/afx_layer) are finished videos too, with transparency where you need it, so there are no two streams to combine.

The [list of all HLAE commands](/commands/hlae/csgo) shows the status of each one.

## Death notices

`mirv_deathmsg` filters become [rules of `afx_killfeed`](/commands/afx_killfeed#rules). This list for HLAE shows only the kills of one player, with another name and a red frame:

```
mirv_deathmsg filter add attackerMatch=!x76561198000000000 block=1 lastRule=1
mirv_deathmsg filter add attackerName="The One" attackerIsLocal=1
```

And this is the same for FragFX:

```
afx_killfeed rule add killer=!76561198000000000 show=no
afx_killfeed rule add killer-name="The One" mark-killer=yes
```

Three things are different:

- **The first rule that fits is the only one**, as if every HLAE filter had `lastRule=1`. Write `continue=yes` where the next rules should have a look too.
- Rules can also ask for the weapon and the icons, such as `weapon=knife*` or `headshot=yes`.
- `afx_killfeed fake` needs no real kill earlier in the demo.

| HLAE | FragFX |
| --- | --- |
| `x76561198000000000`, `3`, `k7`, `xTrace` | `76561198000000000`, `#3`, `key:7`, `watched` |
| `attackerId`, `victimId`, `assisterId` | `set-killer`, `set-victim`, `set-helper` |
| `attackerIsLocal`, `victimIsLocal`, `assisterIsLocal` | `mark-killer`, `mark-victim`, `mark-helper` |
| `penetrated`, `thrusmoke`, `attackerblind`, `assistedflash` | `set-wall`, `set-smoke`, `set-blind`, `set-flash` |
| `lifetime 3`, `lifetimeMod 2` | `seconds 3`, `own-seconds 6` |
| `localPlayer k7` | `mark key:7` |

## Streams

A stream of `mirv_streams` is a [layer](/commands/afx_layer) here. The usual video is always recorded as well.

| HLAE | FragFX |
| --- | --- |
| `add matteWorld name` | `afx_layer add world name` |
| `add matteEntity name`, `add matte name` | `add players name`. The file is transparent already |
| `add alphaMatte name` | `add mask name` |
| `add hudBlack name`, `add hudWhite name` | `add hud name`, transparent. Or `set name background black` |
| `add depth name`, `depthWorld`, `depthEntity` | `add depth name`, `world-depth`, `players-depth` |
| `edit name depthVal 7`, `depthValMax 1000` | `set name near 7`, `set name far 1000` |
| `edit name drawZMode log` | `set name curve log` |
| `edit name captureType depthF` | `set name as exr` |
| `edit name drawHud 1`, `drawViewModel 0` | `set name hud on`, `set name weapon off` |
| `edit name record 0` | `set name record off` |
| `preview name`, `previewEnd` | `show name`, `show none` |
| `edit name worldTexturesAction black` | `rule add name part=map color=#000000` |
| `edit name playerModelsAction invisible` | `rule add name part=players look=hide` |
| `mask` as an action | `look=cover` |
| `edit name actionFilter add "models/*" black` | `rule add name material=models/* color=#000000` |
| `actions add replace`, `actions add glowColorMap` | `swap=<material>`, or `part=outlines team=t color=#ff8000` |
| `edit name picker` | `pick`, which needs only one step |
| `edit name doBloomAndToneMapping 0`, `doDepthOfField 1` | `set name bloom off`, `set name blur on` |
| `edit name smokeOverlayAlphaFactor 0` | `set name smoke-veil 0` |
| `edit name attachCommands "mat_postprocess_enable 0"` | `set name variables mat_postprocess_enable=0` |
| `edit name reshade enabled 1` | `set name effects <preset>`. FragFX [reads the preset itself](/guides/reshade-effects), so you do not install ReShade |
| `record matPostprocessEnable 0` | `afx_record set mat_postprocess_enable 0` |

A stream of HLAE has an action for each class of things and a list of filters besides. A layer has one list of [rules](/commands/afx_layer#rules) for all of it, and the first rule that fits counts. Color map files for outlines are not read; outlines get their color by team or player instead.

## Camera paths

Studio and `afx_path load` open the XML files of `mirv_campath`. Open the demo first. The points are the same as in HLAE. Between them FragFX has its own curve, so a curved flight can look a little different. Straight flights are the same.

| HLAE | FragFX |
| --- | --- |
| `mirv_campath enabled 1` | `afx_path play` |
| `draw enabled 1`, `draw keyIndex 40` | `draw on`, `draw numbers 40` |
| `edit interp position linear` | `smooth position line` |
| `select #0 #2` | `select points 1 3`, because our points count from 1 |
| `select current #2` | `select from now count 2` |
| `edit start`, `edit start delta+1` | `move now`, `move +1` |
| `edit duration 6` | `length 6` |
| `edit position current`, `edit angles current` | `place here`, `angles here` |
| `edit rotate 0 90 0` | `turn 0 90 0` |
| `edit anchor #0 current` | `anchor 1 here` |
| `offset current#0+1` | `offset now#1+1` |
| `hold 1` | `hold on`, which is the default here |

## Free camera

The settings of `mirv_input cfg` are [settings of `afx_cam`](/commands/afx_cam#all-settings).

| HLAE | FragFX |
| --- | --- |
| `cfg smooth enabled 1`, `cfg smooth halfTime 1` | `set smooth on`, `set smooth-time 1` |
| `cfg msens 2`, `cfg ksens 2` | `set mouse 2`, `set keys 2` |
| `cfg kForwardSpeed`, `cfg mYawSpeed` and the others | `set key-forward`, `set mouse-turn` and so on. Most are a part of the flying speed, not a speed of their own, so your numbers from HLAE do not fit |
| `cfg mouseMoveSupport 1` | `set mouse-buttons on` |
| `cfg rotLocalSpace 1` | `set turn-with-tilt on` |
| `mem ...` | `views add`, `views show` and so on. The files of `mem` can be opened too |

Two settings are not needed here. The camera always goes on from the picture on the screen (`offsetMode current`), and it always turns the short way (`rotShortestPath 1`).

## In progress

These well-known HLAE features are still to come:

- Streams in which you choose for each material what is drawn, and in which color
- AGR export for Blender
- Counter-Strike 2, Counter-Strike 1.6 and other games

If you need them today, use [the original HLAE](https://github.com/advancedfx/advancedfx).

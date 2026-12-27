---
description: "The FragFX counterparts of mirv_streams, mirv_campath and mirv_input, and the HLAE features that are still to come."
---

# Coming from HLAE

FragFX commands start with `afx_` instead of `mirv_`. They cover similar needs, but they are not copies: names, arguments and file formats are different.

| You want to | HLAE | FragFX |
| --- | --- | --- |
| Start the game from a window | HLAE.exe, Launch CS:GO | [The desktop app](/desktop/) |
| Record a video | `mirv_streams record` | [`afx_record`](/commands/afx_record) |
| Make a camera path | `mirv_campath` | [Studio in the app](/desktop/guide#make-a-camera-flight), or [`afx_path`](/commands/afx_path) |
| Fly freely through a demo | `mirv_input camera` | [Studio in the app](/desktop/guide#fly-the-camera), or [`afx_cam`](/commands/afx_cam) |
| Hide, change, mark or make up kills | `mirv_deathmsg` | [The app](/desktop/guide#kill-feed-and-sounds), or [`afx_killfeed`](/commands/afx_killfeed) |
| Leave out single sounds, radio, announcer or music | `mirv_snd_filter` | [The app](/desktop/guide#kill-feed-and-sounds), or [`afx_mute`](/commands/afx_mute) |
| Go to a place in the demo | `mirv_skip` | [The timeline in Studio](/desktop/guide#go-through-the-demo) |
| Render a list of clips | Not built in | [Choose kills in the app](/desktop/guide#choose-kills), or [write a list](/guides/render-jobs) |

You do not have to remember our names: press <kbd>⌘</kbd> <kbd>K</kbd> in the app and type the HLAE name.

## Good to know

- **Camera paths need two points**, and they are stored by demo tick. Path files are JSON, so HLAE's XML files cannot be loaded.
- **Recording gives you a finished video** with sound, not separate files to put together.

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

## In progress

These well-known HLAE features are still to come:

- Several streams in one recording, such as depth, matte or world-only passes
- AGR export for Blender
- Counter-Strike 2, Counter-Strike 1.6 and other games

If you need them today, use [the original HLAE](https://github.com/advancedfx/advancedfx).

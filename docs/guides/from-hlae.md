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
| Show only one player's kills, and keep them | `mirv_deathmsg` | [The app](/desktop/guide#kill-feed-and-sounds), or [`afx_killfeed`](/commands/afx_killfeed) |
| Leave out radio, announcer or music | `mirv_snd_filter` | [The app](/desktop/guide#kill-feed-and-sounds), or [`afx_mute`](/commands/afx_mute) |
| Go to a place in the demo | `mirv_skip` | [The timeline in Studio](/desktop/guide#go-through-the-demo) |
| Render a list of clips | Not built in | [Choose kills in the app](/desktop/guide#choose-kills), or [write a list](/guides/render-jobs) |

You do not have to remember our names: press <kbd>⌘</kbd> <kbd>K</kbd> in the app and type the HLAE name.

## Good to know

- **Camera paths need two points**, and they are stored by demo tick. Path files are JSON, so HLAE's XML files cannot be loaded.
- **Recording gives you a finished video** with sound, not separate files to put together.

The [list of all HLAE commands](/commands/hlae/csgo) shows the status of each one.

## In progress

These well-known HLAE features are still to come:

- Several streams in one recording, such as depth, matte or world-only passes
- Filtering death notices by weapon or victim, and changing their text
- Blocking single sounds by name
- AGR export for Blender
- Counter-Strike 2, Counter-Strike 1.6 and other games

If you need them today, use [the original HLAE](https://github.com/advancedfx/advancedfx).

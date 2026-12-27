---
title: afx_mute
description: "Mute single sounds, the radio, the announcer, the music or voice chat in CS:GO demos and recordings on macOS. The FragFX counterpart of HLAE's (advancedfx) mirv_snd_filter."
summary: "Mute single sounds, radio, announcer, music or voice chat"
usage:
  - args: "<kind> ..."
    text: "Mute these kinds of sounds, and no other kinds"
  - args: "none"
    text: "Mute nothing (default)"
  - args: "add <name>"
    text: "Mute the sounds with this in their name. * stands for any text"
  - args: "remove <name>|<number>"
    text: "Do not mute this name any more"
  - args: "list"
    text: "Show what is muted, with the numbers of the names"
  - args: "show on|off"
    text: "Print the names of the sounds while they are played"
  - args: ""
    text: "The same as list"
---

# afx_mute

Leaves out sounds that you do not want in a video, such as “Terrorists win” or the shots of one weapon. Everything else stays.

<CommandUsage :name="$frontmatter.title" :usage="$frontmatter.usage" />

## Kinds of sounds

| Kind | What it is |
| --- | --- |
| `radio` | What the characters say, such as “Enemy spotted”. Demos that a server recorded (GOTV) usually have none |
| `announcer` | “Bomb has been planted”, “Counter-Terrorists win” and the like |
| `music` | The game's music at the start and the end of a round, for the bomb and for the best player |
| `voice` | Players who talk to each other, if the demo has their voices |

You can name several:

```
afx_mute radio announcer music
```

Each time, the kinds from before are replaced. After `afx_mute radio`, the radio is the only kind that is muted.

## Single sounds

Every sound of the game is a file with a name, such as `weapons/awp/awp_01.wav`. A part of the name is enough. This mutes all sounds of the AWP:

```
afx_mute add weapons/awp/
```

`*` stands for any text, so `weapons/*zoom` mutes the scope of every weapon. Upper and lower case do not matter.

**To find a name,** type `afx_mute show on` and play the demo. The console prints each sound as it begins, and whether it is muted. `afx_mute show off` ends that. In [the app](/desktop/guide#kill-feed-and-sounds) you see the last sounds in Studio and click the ones that you do not want.

`afx_mute list` shows the names with numbers. Take one back with its number or its name:

```
afx_mute remove 1
```

Kinds and names do not touch each other: `afx_mute radio` leaves the names as they are. `afx_mute none` removes everything.

## Good to know

- A sound that is playing already is not cut off. The next one is muted.
- In a [job file](/guides/render-jobs#clip-settings), every clip has its own choice. In [the app](/desktop/guide#kill-feed-and-sounds) there are boxes for the kinds in Studio and in Export.
- The choice lasts until you change it or close the game. Your saved game settings are not changed.

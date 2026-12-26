---
title: afx_mute
description: "Mute the radio, the announcer, the music or voice chat in CS:GO demos and recordings on macOS. The FragFX counterpart of HLAE's (advancedfx) mirv_snd_filter."
summary: "Mute radio, announcer, music or voice chat"
usage:
  - args: "<kind> ..."
    text: "Mute these kinds of sounds, and only these"
  - args: "none"
    text: "Mute nothing (default)"
  - args: ""
    text: "Show what is muted"
---

# afx_mute

Leaves out sounds that you do not want in a video, such as “Terrorists win”. Shots, steps and everything else stay.

<CommandUsage :name="$frontmatter.title" :usage="$frontmatter.usage" />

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

## Good to know

- Each `afx_mute` replaces the one before. After `afx_mute radio`, only the radio is muted.
- A sound that is playing already is not cut off. The next one is muted.
- In a [job file](/guides/render-jobs#clip-settings), every clip has its own choice. In [the app](/desktop/guide#kill-feed-and-sounds) there are boxes for it in Studio and in Export.
- The choice lasts until you change it or close the game. Your saved game settings are not changed.

---
title: afx_killfeed
description: "Show only one player's kills in the CS:GO kill feed and keep them on the screen, on macOS. The FragFX counterpart of HLAE's (advancedfx) mirv_deathmsg."
summary: "Show one player's kills and keep them"
usage:
  - args: "player <steamid64>"
    text: "Show only the kills of this player"
  - args: "all"
    text: "Show everybody's kills (default)"
  - args: "keep on|off"
    text: "Keep kills on the screen, or let them disappear as usual (default)"
  - args: ""
    text: "Show the current choice"
---

# afx_killfeed

Chooses which kills the kill feed shows, on the screen and in recordings. The kill feed is the list of kills in the top right corner.

<CommandUsage :name="$frontmatter.title" :usage="$frontmatter.usage" />

## Only one player

```
afx_killfeed player 76561198000000000
```

From now on, only the kills of this player appear. They have the red frame that the game gives to your own kills. The number is the player's SteamID64, a long number that starts with 7656.

In [the app](/desktop/guide#kill-feed-and-sounds) you do not need the number: watch the player in the game and check **Only kills of** in Studio.

## Keep kills

With `afx_killfeed keep on`, every new kill stays, so at the end of a clip you see all of them. `afx_killfeed keep off` removes the old ones. When you jump to another place in the demo, the list starts empty.

## Good to know

- To see only the kill feed and nothing else, use [`afx_hud killfeed`](/commands/afx_hud). With `afx_hud none` there is no kill feed at all.
- In a [job file](/guides/render-jobs#clip-settings), every clip has its own choice.
- The choice lasts until you change it or close the game.
- These commands need one version of the game. If CS:GO has been updated and a command does not work, it says so.

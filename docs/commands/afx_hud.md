---
title: afx_hud
description: "Hide the CS:GO HUD in recordings, or show only the kill feed, with or without the crosshair."
summary: "Choose how much of the HUD is visible"
usage:
  - args: "full"
    text: "Show the normal HUD (default)"
  - args: "killfeed"
    text: "Show only the kill feed"
  - args: "crosshair"
    text: "Show only the kill feed and the crosshair"
  - args: "none"
    text: "Show no HUD"
  - args: ""
    text: "Show the current choice"
---

# afx_hud

Chooses how much of the game's interface is visible, on the screen and in recordings.

<CommandUsage :name="$frontmatter.title" :usage="$frontmatter.usage" />

The choice lasts until you change it or close the game. In a [job file](/guides/render-jobs#clip-settings), every clip has its own.

The crosshair is the one that the watched player has chosen. Type `cl_show_observer_crosshair 0` to see your own.

To choose whose kills the kill feed shows, and for how long, use [`afx_killfeed`](/commands/afx_killfeed).

Your saved game settings are not changed: the next time you start the game, the HUD is back.

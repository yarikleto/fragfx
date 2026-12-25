---
title: afx_version
description: "Shows the FragFX version and whether it is connected to the game."
summary: "Check that the tool is loaded"
usage:
  - args: ""
    text: "Show the version and whether the tool is connected to the game"
---

# afx_version

Shows the version of the tool. Use it to check that the tool is loaded.

<CommandUsage :name="$frontmatter.title" :usage="$frontmatter.usage" />

It also prints how many frames the game has shown and how often its main loop has run. Both numbers grow while the game is running. If one of them stays at zero, the tool is not connected to the game correctly.

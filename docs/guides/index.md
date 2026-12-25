---
description: "What FragFX does, which platforms and game versions it supports, and where to start."
---

# Get Started

FragFX is a tool for making movies from CS:GO demos. It runs inside the game, adds a few console commands and records what you see to a video file with sound.

::: warning For demos and movies only
The game is always started with `-insecure`, so it cannot join VAC-secured servers. Do not try to work around that.
:::

## What works today

| Platform | Status |
| --- | --- |
| macOS (Apple Silicon with Rosetta, or Intel) | Works |
| Linux | Next, not available yet |
| Windows | Planned, not available yet |

It supports Counter-Strike: Global Offensive (Steam app 4465480, version 1.38.8.1). Counter-Strike 2 is not supported.

Pages and commands marked <Badge type="warning" text="experimental" /> are implemented, but not yet fully checked in the game. They may still change.

## Where to go next

1. [Install](/guides/installation) the tool.
2. Make [your first recording](/guides/first-recording).
3. [Render many clips](/guides/render-jobs) with one command.
4. Look up the details of every [command](/commands/).

If you know HLAE, start with [Coming from HLAE](/guides/from-hlae).

---
description: "HLAE (advancedfx) has no macOS or Linux version. FragFX is an independent alternative that records CS:GO demos natively on macOS. Linux is next."
title: "HLAE (advancedfx) on macOS and Linux: Why FragFX Exists"
---

# HLAE (advancedfx) on macOS and Linux

There is no version of HLAE for macOS or Linux. FragFX is an independent alternative that was started for exactly this reason: it makes movies from CS:GO demos in the game's native version.

- **macOS:** it works today. [Install it](/guides/installation).
- **Linux:** it comes next, but it is not available yet.

## The original

[Half-Life Advanced Effects (HLAE)](https://github.com/advancedfx/advancedfx), also called advancedfx, is the tool that Counter-Strike movie makers have relied on for many years. Its documentation is at [doc.hlae.site](https://doc.hlae.site/), and the look and structure of this site are inspired by it.

HLAE is made for Windows. It works inside the Windows version of the game, so it cannot be loaded into the native macOS or Linux versions.

## What FragFX adds

- **Native macOS and Linux support.** This is the reason the project was started. The tool is written for the game's own build on each platform instead of running the Windows build in a compatibility layer.
- **Its own commands.** FragFX is a separate project with its own direction. It can add features that HLAE does not have, such as [choosing kills from a demo](/desktop/guide#choose-kills) and rendering them all at once.
- **The same tool everywhere.** Commands, camera paths and job files are meant to work the same way on every platform.

FragFX is much younger and has far fewer features than HLAE. [Coming from HLAE](/guides/from-hlae) shows what is there and what is missing.

## Platforms

| Platform | Status | Notes |
| --- | --- | --- |
| macOS | Works | The first platform |
| Linux | Next | Ubuntu first, including rendering demos on a server |
| Windows | Planned | Use the original HLAE until then |

## Not an official HLAE release

FragFX is an independent project. It is not made or supported by the HLAE developers, so please do not ask them for help with it. It is not affiliated with Valve either.

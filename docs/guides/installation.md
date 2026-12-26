---
description: "Download FragFX, an HLAE (advancedfx) alternative for Apple Silicon and Intel Macs, as a desktop app or as a command for the terminal."
---

# Download

Not sure which one? Take the desktop app.

<Downloads />

Both do the same work in the game. macOS is the only system that works today. All files are on the [GitHub release page](https://github.com/yarikleto/fragfx/releases/latest), where only the newest version is kept.

## Requirements

- A Mac with Apple Silicon or Intel
- Steam, signed in, with Counter-Strike: Global Offensive installed (app 4465480, version 1.38.8.1)
- ffmpeg, a free program that saves the video. [How to install it](/desktop/#before-you-start)

::: details Rosetta on Apple Silicon
CS:GO for macOS was made for Intel Macs. Rosetta, a part of macOS from Apple, runs it on Apple Silicon. If a future macOS drops Rosetta support for it, neither the game nor FragFX will run there.
:::

FragFX does not change the game's files. If you start CS:GO from Steam, it runs without FragFX.

## Why does macOS warn me?

The desktop app is an unverified build: Apple has not signed or checked it. Apple charges $99 a year for that, and I am not ready to pay it for a tool that earns me nothing. If enough people start to use FragFX, I plan to get it signed. If you want the warning gone sooner, you can donate towards it :)

You choose how to go on:

- **Use the download.** GitHub builds it from the [public source code](https://github.com/yarikleto/fragfx), and you [allow it once](/desktop/#install-the-app) in System Settings.
- **Build the app yourself.** macOS does not block an app that was built on the same Mac. [How to build it](/cli/#build-it-yourself)
- **Use the [CLI](/cli/).** It comes with Homebrew, and macOS does not block it. It is not signed by Apple either.

## If something goes wrong

| Message | What to do |
| --- | --- |
| `CS:GO not found in: …` | In the app, click **CS:GO** and then the game folder, and choose the folder where CS:GO is. In the CLI, set [`GAME_DIR`](/cli/reference#environment-variables) |
| `Start Steam and sign in first.` | Start Steam, sign in and try again |
| `CS:GO is already running; close it first.` | Close the game and try again |
| `… has text styles. …` | Open the job file in TextEdit, choose **Format**, **Make Plain Text**, and save it again |
| `… it has curly quotes, …` | Replace the quotes “ ” in the job file with straight ones: " |
| `ffmpeg not found: …` | [Install ffmpeg](/desktop/#before-you-start) |
| `Rosetta is not installed. …` | [Install Rosetta](/desktop/#before-you-start) |
| `… libafx.dylib is missing. …` | Download FragFX again |
| `the game gave up: …` | The game says why. If it is about Steam, restart Steam and try again |

Still stuck? [Ask on GitHub](https://github.com/yarikleto/fragfx/issues) and copy the message.

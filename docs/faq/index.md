---
description: "Answers about FragFX: HLAE on macOS and Linux, Counter-Strike 2, account safety, speed and sound."
---

# FAQ

## Can I run HLAE (advancedfx) on macOS or Linux?

HLAE is made for Windows and has no macOS or Linux version. FragFX is an independent alternative: it works on macOS today, and Linux is next. See [HLAE on macOS and Linux](/guides/hlae-on-macos-and-linux).

## Is this HLAE?

No. FragFX is an independent project inspired by [HLAE (advancedfx)](https://github.com/advancedfx/advancedfx). It is not an official HLAE release.

## Does it work on Linux or Windows?

Not yet. Linux is next, and Windows is planned after that. On Windows, use the original HLAE for now.

## Do I need to know programming or the terminal?

No. [The app](/desktop/) shows the kills of a demo and has buttons for choosing, rendering and starting the game. You copy one or two lines into Terminal once, to install ffmpeg. [Studio](/desktop/guide#studio) has buttons for the camera and for recording. The [commands in the game](/commands/) still work if you like them better.

## Does it work with Counter-Strike 2?

No. It supports only Counter-Strike: Global Offensive (Steam app 4465480), and CS2 demos are rejected.

## Is it safe for my account?

The tool only loads when the game is started with `-insecure`, and a game started that way cannot join VAC-secured servers. Use it only for watching demos and making movies, and do not try to get around this.

To play normally, close the game and start it from Steam.

## Why does macOS warn me about the download?

The desktop app is an unverified build: Apple has not signed or checked it. Apple charges $99 a year for that, and I am not ready to pay it for a tool that earns me nothing. If enough people start to use FragFX, I plan to get it signed.

You can [allow the app once](/desktop/#install-the-app), build it yourself, or use the CLI. [More about it](/guides/installation#why-does-macos-warn-me)

## Does it change my game?

No game files are changed. Starting CS:GO from Steam runs it without the tool.

## Why is recording so slow?

Every frame is rendered and saved, however long it takes. An M5 Mac records about 27 frames per second at 1710x1080, so a 60 fps clip takes a little more than twice its length. The finished video is smooth.

## Why is my video smaller than I asked for?

The video has the resolution of the game window, and the game limits it to the size of your display. When you render clips, FragFX can [change the display for larger videos](/guides/render-jobs#videos-larger-than-your-display).

## Why does my video have no sound?

There is no sound while the demo is paused.

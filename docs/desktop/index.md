---
description: "Install the FragFX desktop app on a Mac, click by click. An HLAE (advancedfx) alternative for making CS:GO movies."
---

<script setup>
import { dmg, dmgAddress } from '../.vitepress/release.js'
</script>

# Install the App <Badge type="warning" text="experimental" />

This takes a few minutes, and you do it only once.

## Before you start

1. **Steam and CS:GO.** Start Steam, sign in and install Counter-Strike: Global Offensive.

2. **ffmpeg.** This free program saves the video. It has no installer of its own, so you copy one or two lines into Terminal, a program that every Mac has:

   - Press <kbd>⌘</kbd> <kbd>Space</kbd>, type `Terminal` and press <kbd>Return</kbd>.
   - If you do not have Homebrew yet, go to [brew.sh](https://brew.sh), copy the line under "Install Homebrew", paste it into Terminal and press <kbd>Return</kbd>. It asks for the password of your Mac. You see nothing while you type it; that is normal. If it shows "Next steps" at the end, copy those lines into Terminal too.
   - Paste this line and press <kbd>Return</kbd>:

   ```bash
   brew install ffmpeg
   ```

   When it is done, you can close Terminal. You do not need it for FragFX.

::: details Only if the app says that Rosetta is missing
Paste this line into Terminal and press <kbd>Return</kbd>:

```bash
softwareupdate --install-rosetta
```
:::

## Install the app

::: warning This is an unverified build
Apple has not signed or checked FragFX, so macOS blocks it until you allow it in step 4. If you do not want that, [build the app yourself or use the CLI](/guides/installation#why-does-macos-warn-me).
:::

1. Download <a :href="dmgAddress"><strong>{{ dmg }}</strong></a> and open the file.
2. Drag **FragFX** onto **Applications**.
3. Open the **Applications** folder and double-click **FragFX**. macOS says that it cannot check the app. Click **Done**.
4. Open **System Settings**, then **Privacy & Security**. Scroll to the bottom, to the message about FragFX, and click **Open Anyway**.

::: tip You do not see the message about FragFX?
- It appears only after step 3, and goes away after about an hour. Open FragFX from Applications again, click **Done**, and go back to System Settings.
- If FragFX opens without a warning, there is nothing to allow. Go on with the next part.
:::

From now on, FragFX opens like any other app. [Why does macOS warn me?](/guides/installation#why-does-macos-warn-me)

## Check that it works

Click **CS:GO** in the top right corner of FragFX. If something is missing, you see it there. If everything is fine, click **Start CS:GO**.

Next: [drop in a demo and choose your kills](/desktop/guide), or [record your own camera flight](/guides/first-recording).

## Update

The app tells you when there is a newer version. Download it, drag it onto Applications again and choose **Replace**. macOS asks you to allow the new version once more. Your settings stay.

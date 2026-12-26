---
description: "Record your first CS:GO camera flight on a Mac, step by step, with buttons instead of console commands: open a moment, choose views, record."
---

# Your First Recording

This page is about your own camera. For the view of a player who gets a kill, it is easier to [choose kills in the app](/desktop/guide#choose-kills).

You need [the app](/desktop/) and a CS:GO demo, a file that ends with `.dem`.

## 1. Open the moment

1. Drop your demo into FragFX. You see the moments of the match.
2. Click **Open in Studio** next to the one you like.
3. Click **Start CS:GO**. The game opens in its own window. This takes up to a minute, and then it loads the demo and waits two seconds before the first kill.

Put the two windows so that you see both. If there is not enough space, make the window of FragFX low and check **Keep this window above the game**.

## 2. Choose the first view

1. Switch on **Free camera** in FragFX.
2. Click the game's window. Look around with the mouse, and fly with <kbd>W</kbd> <kbd>A</kbd> <kbd>S</kbd> <kbd>D</kbd>. If you begin inside the player's head, fly out of it first.
3. When you like the view, press <kbd>K</kbd>. The view is now a point on the timeline in FragFX.

## 3. Choose the next views

1. Press <kbd>Return</kbd> in the game. The demo plays. Press it again after a second or two.
2. Fly to the next view and press <kbd>K</kbd> again.

Two points are enough. With three or four, the camera makes nicer curves.

## 4. Look at the flight

Press <kbd>L</kbd>. The game goes to the first point, and the camera flies through your views.

To change something, press <kbd>⌘</kbd> <kbd>Tab</kbd> to come back to FragFX. Drag a point to make the camera arrive earlier or later, or click it and change its zoom. <kbd>⌘</kbd> <kbd>Z</kbd> takes a change back.

## 5. Record

1. Choose **None** or **Kill feed** under **HUD** for a cleaner picture.
2. Click the first point on the timeline. The game goes there and waits.
3. Press <kbd>V</kbd>. The demo starts together with the recording. The game looks slow while it records. That is normal: FragFX saves every single picture, and the finished video plays smoothly.
4. When the flight is over, press <kbd>V</kbd> again.
5. Click **Show in Finder** in FragFX to see the video, and drag it into your editor.

## Better quality: let FragFX render it

A recording begins where you press the key, and is as large as the game's window. FragFX can also render the flight exactly from start to end, in the size you want:

1. Go to where the video should begin and press <kbd>I</kbd> in FragFX. Go to where it should end and press <kbd>O</kbd>.
2. Click **Use as clip**.
3. Click **Export** at the top, then **Render**. FragFX asks whether it may close the game, and starts it again by itself.

[Everything that Studio can do](/desktop/guide#studio)

::: details The same with console commands
You can also type everything into the console of the game: [`afx_cam`](/commands/afx_cam), [`afx_path`](/commands/afx_path), [`afx_hud`](/commands/afx_hud) and [`afx_record`](/commands/afx_record). To open the console, set **Enable Developer Console** to **Yes** in the game's settings, then press <kbd>~</kbd> or <kbd>`</kbd>.
:::

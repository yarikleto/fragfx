---
description: "Record your first CS:GO clip on a Mac, step by step: open a demo, find the moment, record it, and add a smooth camera flight."
---

# Your First Recording

This page is about recording by hand, with your own camera. For the view of a player who gets a kill, it is easier to [choose kills in the app](/desktop/guide#choose-kills).

You need [the app](/desktop/) and a CS:GO demo, a file that ends with `.dem`.

## 1. Put the demo where the game finds it

1. In Steam, right-click Counter-Strike: Global Offensive, then **Manage**, **Browse local files**.
2. Open the folder `csgo` and copy your demo into it.
3. Give it a short name without spaces, such as `match.dem`.

## 2. Start the game and open the console

1. In FragFX, click **CS:GO**, then **Start CS:GO**.
2. The first time, open the game's settings and set **Enable Developer Console** to **Yes**.
3. Press the key <kbd>~</kbd> or <kbd>`</kbd>. A window for text opens. This is the console.

Type a line into the console and press <kbd>Return</kbd>. Press the same key again to close it.

## 3. Find the moment

1. Play the demo. Use your own name instead of `match`:

   ```
   playdemo match
   ```

2. Open the game's player for demos:

   ```
   demoui
   ```

   It has buttons for play, pause and speed, and it shows the **tick**. Ticks are how a demo counts its time. Write down the tick a little before your moment.

3. Jump to that tick, for example 60000:

   ```
   demo_gototick 60000
   ```

## 4. Record

1. Type this just before the moment, and close the console:

   ```
   afx_record start clip.mp4
   ```

2. When the moment is over:

   ```
   afx_record stop
   ```

Your clip is in the **Movies** folder of your Mac, with the name `clip.mp4`.

The game looks slow while it records. That is normal: FragFX saves every single frame, and the finished video plays smoothly.

::: tip Make it look better
- `afx_hud none` hides the HUD, `afx_hud killfeed` keeps only the kill feed, and `afx_hud full` brings everything back.
- `afx_record start clip.mov 60 prores` gives a larger file that is better for editing.
- `afx_record start slow.mp4 300` records 300 frames per second, for smooth slow motion in your editor.
:::

## Add a camera flight

You choose a few views, and the camera flies smoothly through them.

1. Shortly before the moment, switch on the free camera with `afx_cam on` and close the console. Look around with the mouse, and fly with <kbd>W</kbd> <kbd>A</kbd> <kbd>S</kbd> <kbd>D</kbd>. [All keys](/commands/afx_cam#controls)
2. At a good view, type `afx_path add`. FragFX remembers the view and the time.
3. Let the demo play on, fly to the next view and type `afx_path add` again. You need at least two views.
4. Jump back to before the first view with `demo_gototick`. Then start the flight and the recording:

   ```
   afx_path play
   afx_hud none
   afx_record start flight.mp4
   ```

5. When the camera has arrived:

   ```
   afx_record stop
   afx_path stop
   afx_hud full
   ```

`afx_path save myflight` keeps the flight for later. You can also use it when you [render many clips](/guides/render-jobs#camera-path-files).

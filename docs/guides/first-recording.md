---
description: "Record a CS:GO demo to a video on a Mac, step by step, and add a smooth camera path."
---

# Your First Recording

You need the tool [installed](/guides/installation) and a CS:GO demo (`.dem`).

## Record what you see

1. Start the game with `./build/fragfx launch` and open the console.
2. Play a demo and jump to the moment you want:

   ```
   playdemo /path/to/match.dem
   demo_gototick 60000
   ```

3. Start recording:

   ```
   afx_record start clip.mp4
   ```

4. Stop when the moment is over:

   ```
   afx_record stop
   ```

The video is now in `~/Movies/clip.mp4`. [`afx_record`](/commands/afx_record) describes frame rates and formats.

Recording is slower than real time. Every frame is still recorded, so the video plays smoothly.

## Add a camera path

1. While the demo plays, switch on the free camera with `afx_cam on` and [fly](/commands/afx_cam#controls) to the first view.
2. Type `afx_path add`. This stores the view and the current demo tick.
3. Repeat at later ticks. A path needs at least two points.
4. Jump back to before the first point, then play the path and record it:

   ```
   afx_path play
   afx_hud none
   afx_record start path.mp4
   ```

5. When the camera has arrived, finish:

   ```
   afx_record stop
   afx_path stop
   afx_hud full
   ```

To keep the path, type `afx_path save mypath`. You can then use it again, also in a [job file](/guides/render-jobs#camera-path-files).

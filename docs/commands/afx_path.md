---
title: afx_path
description: "Smooth camera paths for CS:GO demos on macOS, similar to mirv_campath in HLAE."
summary: "Move the camera smoothly through stored views"
usage:
  - args: "add"
    text: "Store the current view at this demo tick"
  - args: "list"
    text: "Show all points"
  - args: "remove <number>"
    text: "Delete one point"
  - args: "clear"
    text: "Delete all points"
  - args: "play"
    text: "Let the camera follow the path"
  - args: "stop"
    text: "Return to the normal view"
  - args: "save <file>"
    text: "Save the path to a file"
  - args: "load <file>"
    text: "Load a path from a file"
---

# afx_path

Moves the camera smoothly through stored views. The camera passes exactly through every point at its demo tick.

<CommandUsage :name="$frontmatter.title" :usage="$frontmatter.usage" />

## Add a point

`add` stores the view on the screen with the current demo tick. Use [`afx_cam`](/commands/afx_cam) to fly to it first. A point at the same tick is replaced. While the free camera is on, the key <kbd>K</kbd> does the same.

## Play and stop

A path needs at least two points. Before the first point and after the last one, the camera stays at that point.

`play` does not jump in the demo. Use the game's `demo_gototick` to go to the start of the path. The key <kbd>L</kbd> does both while the free camera is on: it goes to the first point and plays the path.

You can change the points while the path plays: the camera follows the new path at once. If fewer than two points are left, the camera stays where it is, and you can fly on from there.

The turn between two points takes the shortest way and can tilt the horizon a little. More points in between help.

## List and remove points

`list` shows the number of every point, with its tick and view. `remove` deletes the point with that number, and `clear` deletes all points.

## Save and load

Relative names are saved in `~/Movies`, or in [`AFX_OUTPUT_DIR`](/cli/reference#environment-variables), and `.json` is added if it is missing. `save` never overwrites a file. `load` replaces the current points.

Saved paths also work in [job files](/guides/render-jobs#camera-path-files), which describe the format.

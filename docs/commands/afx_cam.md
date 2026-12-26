---
title: afx_cam
description: "Fly freely through a CS:GO demo on macOS. Controls, speed, field of view and roll."
summary: "Fly freely through a demo"
usage:
  - args: "on"
    text: "Switch the free camera on"
  - args: "off"
    text: "Return to the normal view"
  - args: "speed <number>"
    text: "Set how fast the camera moves"
  - args: "fov <degrees>"
    text: "Set the field of view"
  - args: "roll <degrees>"
    text: "Tilt the camera"
  - args: ""
    text: "Show the current position, angles, field of view and speed"
---

# afx_cam

A free camera for demos. It works while the demo plays and while it is paused.

<CommandUsage :name="$frontmatter.title" :usage="$frontmatter.usage" />

## Switch on and off

The camera starts at the view on the screen. `off` returns to the view you had before. The camera also switches off when the demo is closed.

If a [camera path](/commands/afx_path) is playing, `afx_cam on` takes over from its current view.

## Controls

| Input | Action |
| --- | --- |
| Mouse | Look around, using the game's `sensitivity` |
| <kbd>W</kbd> <kbd>A</kbd> <kbd>S</kbd> <kbd>D</kbd> | Move |
| <kbd>Space</kbd> / <kbd>C</kbd> | Up / down |
| <kbd>Shift</kbd> | Move four times as fast |
| <kbd>Q</kbd> / <kbd>E</kbd> | Roll left / right |
| <kbd>R</kbd> / <kbd>F</kbd> | Zoom in / out |
| Mouse wheel | Change the speed |
| <kbd>K</kbd> | Add a point to the [camera path](/commands/afx_path) |
| <kbd>L</kbd> | Play the camera path from its first point, or stop it |
| <kbd>Return</kbd> | Play or pause the demo |
| <kbd>V</kbd> | Start or stop a recording. Only while the FragFX app is connected to the game |

All other keys still reach the game. While the console or a menu is open, the camera stays where it is and these keys do what they always do. Your own key bindings are not changed.

## Good to know

- In a player's view, the camera starts inside the player's head. Fly out of it first.
- The camera flies through walls. Inside a wall the picture is black.
- Sound is heard from the camera.

## Set exact values

| Setting | Values | Default |
| --- | --- | --- |
| `speed` | 10 to 5000 units per second | 400 |
| `fov` | 1 to 170 degrees | The current view |
| `roll` | Degrees | The current view |

`fov` and `roll` need the camera to be on. For example, this is a slow, zoomed-in camera:

```
afx_cam speed 100
afx_cam fov 40
```

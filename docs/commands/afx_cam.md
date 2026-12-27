---
title: afx_cam
description: "Fly freely through a CS:GO demo on macOS, the counterpart of mirv_input in HLAE. Controls, smooth flying, speed of keys and mouse, zoom, tilt and stored views."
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
  - args: "position <x>|* <y>|* <z>|*"
    text: "Go to a position"
  - args: "angles <pitch>|* <yaw>|* <roll>|*"
    text: "Look in a direction"
  - args: "set <name> <value>|default"
    text: "Change how the camera flies"
  - args: "set default"
    text: "Fly as usual again"
  - args: "set"
    text: "Show all settings with their values"
  - args: "views add <name>"
    text: "Store the current view"
  - args: "views show <name> [position] [angles] [fov]"
    text: "Go to a stored view, or use only a part of it"
  - args: "views remove <name>"
    text: "Delete a stored view"
  - args: "views list"
    text: "Show the stored views"
  - args: "views clear"
    text: "Delete all stored views"
  - args: "views save <file>"
    text: "Save the stored views to a file. With .xml at the end, HLAE can open it"
  - args: "views load <file>"
    text: "Load stored views from a file of FragFX or HLAE"
  - args: ""
    text: "Show the current position, angles, field of view and speed"
---

# afx_cam

A free camera for demos. It works while the demo plays and while it is paused.

::: tip You use the app?
[Studio](/desktop/guide#fly-the-camera) has a switch for the camera, and a control for everything on this page.
:::

<CommandUsage :name="$frontmatter.title" :usage="$frontmatter.usage" />

## Switch on and off

The camera starts at the view on the screen. `off` returns to the view you had before. The camera also switches off when the demo is closed.

If a [camera path](/commands/afx_path) is playing, `afx_cam on` takes over from its current view.

## Controls

| Input | Action |
| --- | --- |
| Mouse | Look around, using the game's `sensitivity` |
| Arrow keys | Look around |
| <kbd>W</kbd> <kbd>A</kbd> <kbd>S</kbd> <kbd>D</kbd> | Move |
| <kbd>Space</kbd> / <kbd>C</kbd> | Up / down |
| <kbd>Shift</kbd> | Move four times as fast |
| <kbd>Q</kbd> / <kbd>E</kbd> | Roll left / right |
| <kbd>R</kbd> / <kbd>F</kbd> | Zoom in / out |
| Mouse wheel | Change the speed, or [zoom](#mouse-buttons-and-wheel) |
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
| `position` | x, y and z | The current view |
| `angles` | Pitch (down is positive), yaw and roll in degrees | The current view |

All but `speed` need the camera to be on. `*` keeps a number as it is. For example, this is a slow, zoomed-in camera, 200 units above the ground of the map:

```
afx_cam speed 100
afx_cam fov 40
afx_cam position * * 200
```

## Smooth flying

```
afx_cam set smooth on
```

Now the camera glides: it starts and stops softly, as if it were heavy. `afx_cam set smooth-time 1` makes it softer, `0.2` more direct. The number is the time in seconds that the camera needs for half of the way.

A point that you add while the camera glides has exactly the view on the screen.

## Mouse buttons and wheel

`afx_cam set mouse-buttons on` lets you fly with the mouse alone: hold the left button and move the mouse to fly forward, back and sideways. The right button moves the camera up, down and sideways.

`afx_cam set wheel zoom` makes the wheel zoom. With <kbd>Shift</kbd> it still changes the speed.

## All settings

`afx_cam set` shows all settings with their values. `default` instead of a value brings back the usual one, and `afx_cam set default` all of them.

| Setting | What it does | Values | Default |
| --- | --- | --- | --- |
| `smooth` | Smooth flying | `on`, `off` | `off` |
| `smooth-time` | Seconds for half of the way, for all three below | 0 to 10 | 0.5 |
| `smooth-move`, `smooth-turn`, `smooth-zoom` | The same, only for the position, the direction or the zoom | 0 to 10 | 0.5 |
| `keys` | How strong all keys are | 0 to 100 | 1 |
| `mouse` | How strong all of the mouse is | 0 to 100 | 1 |
| `key-forward`, `key-back`, `key-left`, `key-right`, `key-up`, `key-down` | How fast one direction is, as a part of `speed` | 0 to 100 | 1 |
| `key-look-up`, `key-look-down`, `key-look-left`, `key-look-right` | How fast the arrow keys turn, in degrees per second | 0 to 3600 | 90 |
| `key-roll-left`, `key-roll-right` | How fast <kbd>Q</kbd> and <kbd>E</kbd> tilt, in degrees per second | 0 to 3600 | 45 |
| `key-zoom-in`, `key-zoom-out` | How fast <kbd>R</kbd> and <kbd>F</kbd> zoom, in degrees per second | 0 to 1000 | 40 |
| `mouse-turn`, `mouse-look` | How strongly the mouse turns sideways, and up and down. A negative number reverses it | -100 to 100 | 1 |
| `mouse-buttons` | Fly with the mouse buttons | `on`, `off` | `off` |
| `mouse-forward`, `mouse-back`, `mouse-left`, `mouse-right`, `mouse-up`, `mouse-down` | How fast one direction is with a mouse button | 0 to 100 | 1 |
| `wheel` | What the mouse wheel changes | `speed`, `zoom` | `speed` |
| `wheel-step` | How much one step of the wheel changes the speed. 2 doubles it | 1 to 8 | 1.15 |
| `mouse-zoom-in`, `mouse-zoom-out` | How many degrees one step of the wheel zooms | 0 to 90 | 5 |
| `turn-with-tilt` | Turn along with a tilted camera. When off, the mouse always turns sideways along the ground | `on`, `off` | `off` |

The app remembers these settings and gives them to the game. Without the app they are as usual again after the next start of the game.

## Stored views

A stored view has a position, a direction and a zoom, but no time. Keep good places of a map this way:

```
afx_cam views add bombsite
afx_cam views show bombsite
afx_cam views show bombsite angles
```

The last line only looks in the same direction, from where the camera is now. Showing a view needs the camera to be on.

`save` and `load` work with files, as for [`afx_path`](/commands/afx_path#save-and-load). They also read and write the XML files of `mirv_input mem`. The app remembers the views of every map by itself.

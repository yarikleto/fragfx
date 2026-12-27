---
title: afx_path
description: "Smooth camera paths for CS:GO demos on macOS, the counterpart of mirv_campath in HLAE: points, straight or curved flights, drawing in the game, and HLAE's XML files."
summary: "Move the camera smoothly through stored views"
usage:
  - args: "add"
    text: "Store the current view at the current time"
  - args: "list"
    text: "Show all points and the settings of the path"
  - args: "remove <number>"
    text: "Delete one point"
  - args: "clear"
    text: "Delete the selected points, or all if none is selected"
  - args: "play"
    text: "Let the camera follow the path"
  - args: "stop"
    text: "Return to the normal view"
  - args: "save <file>"
    text: "Save the path to a file. With .xml at the end, HLAE can open it"
  - args: "load <file>"
    text: "Load a path from a file of FragFX or HLAE"
  - args: "draw on|off"
    text: "Draw the path in the game"
  - args: "draw axes|cameras on|off"
    text: "Draw axes or a small camera at every point"
  - args: "draw numbers <size>|off"
    text: "Set the size of the numbers at the points"
  - args: "smooth position|angles|fov line|curve"
    text: "Go from point to point in straight lines or in a curve"
  - args: "hold on|off"
    text: "Stay at the first and last point, or show the normal view there"
  - args: "select all|none|invert"
    text: "Select all points, none, or the others"
  - args: "select [add] points <number> [number]"
    text: "Select one point, or all from one to another"
  - args: "select [add] from <time> to <time>"
    text: "Select the points between two times"
  - args: "select [add] from <time> count <number>"
    text: "Select a number of points, starting at a time"
  - args: "move <time>|+<seconds>|-<seconds>"
    text: "Let the points start at a time, or earlier or later"
  - args: "length <seconds>"
    text: "Make the flight longer or shorter"
  - args: "place here|<x>|* <y>|* <z>|*"
    text: "Bring the middle of the points to the camera or to a position"
  - args: "angles here|<pitch>|* <yaw>|* <roll>|*"
    text: "Give the points the direction of the camera, or these angles"
  - args: "fov here|<degrees>"
    text: "Give the points the zoom of the camera, or this one"
  - args: "turn <pitch> <yaw> <roll>"
    text: "Turn the points around their middle"
  - args: "anchor <number>|<view> here|<view>"
    text: "Move and turn the points together, so that one view becomes another"
  - args: "offset now[#<number>][+|-<seconds>]"
    text: "Shift the whole path, so that a point comes now"
  - args: "offset +<seconds>|-<seconds>"
    text: "Shift the whole path by some seconds"
  - args: "offset none"
    text: "Take the shift back"
---

# afx_path

Moves the camera smoothly through stored views. The camera passes exactly through every point at its time.

::: tip You use the app?
Then you do not need to type any of this. [Studio](/desktop/guide#make-a-camera-flight) has a button or a field for everything on this page.
:::

<CommandUsage :name="$frontmatter.title" :usage="$frontmatter.usage" />

## Add a point

`add` stores the view on the screen with the current time of the demo. Use [`afx_cam`](/commands/afx_cam) to fly to it first. A point at the same time is replaced. While the free camera is on, the key <kbd>K</kbd> does the same.

Time is counted in ticks, the small steps in which a demo is stored. Most demos have 64 or 128 of them in a second. A path follows the picture that you see, so after a jump a new point can be a few ticks away from the number that the game shows.

## Play and stop

A path needs at least two points. Before the first point and after the last one, the camera stays at that point. With `hold off` you see the normal view of the game there instead, so a flight can begin and end in the view of a player.

`play` does not jump in the demo. Use the game's `demo_gototick` to go to the start of the path. The key <kbd>L</kbd> does both while the free camera is on: it goes to the first point and plays the path.

You can change the points while the path plays: the camera follows the new path at once. If fewer than two points are left, the camera stays where it is, and you can fly on from there.

## Straight or curved

Usually the camera flies in a curve through the points. `smooth position line` makes it go straight from point to point. You can choose this for the position, the direction (`angles`) and the zoom (`fov`) on their own:

```
afx_path smooth position line
afx_path smooth angles curve
```

The turn between two points takes the shortest way and can tilt the horizon a little. More points in between help.

## See the path in the game

`draw on` shows the path as a line, with a small camera and a number at every point. Selected points are orange. You see all of it behind walls too.

- `draw cameras off` hides the cameras.
- `draw axes on` shows three lines at every point: red to the front, green to the left, blue upwards.
- `draw numbers 40` makes the numbers larger. The size is from 8 to 200, for a picture that is 1080 pixels high. `off` hides them.

The path is hidden while it plays. It never gets into a recording, also if you see it on the screen meanwhile.

## Select points

The commands below change the selected points. If none is selected, they change the whole path. `clear` also deletes only the selected points if there are some.

```
afx_path select points 2 4
afx_path select add from now to now+5
```

The first line selects the points 2, 3 and 4. The second one adds those of the next five seconds. Without `add`, a new selection takes the place of the old one.

A time is a tick such as `6400`, or `now`, or `now` with seconds: `now+2.5`, `now-1`.

## Change several points

| You want to | Type |
| --- | --- |
| Let the flight begin here | `afx_path move now` |
| Let it come half a second later | `afx_path move +0.5` |
| Make it take 6 seconds | `afx_path length 6` |
| Bring it to the camera | `afx_path place here` |
| Change only its height | `afx_path place * * 200` |
| Look in one direction all the time | `afx_path angles here` |
| Use one zoom for all points | `afx_path fov 60` |
| Turn it by a quarter | `afx_path turn 0 90 0` |

`place` moves the middle of the points, and their distances stay. `*` keeps a number as it is. Angles are pitch (down is positive), yaw (sideways) and roll (tilt), in degrees.

If a change is not possible, for example because a point would come before the start of the demo, nothing changes and FragFX tells you why.

### Use a flight in another place

`anchor` moves and turns the points together, without changing the shape of the flight. Fly to the view with which the flight should begin and type:

```
afx_path anchor 1 here
```

Point 1 now has exactly this view, and the others follow. Instead of a number or `here`, you can write a view as six numbers: x, y, z, pitch, yaw, roll.

### Shift the whole path

`offset` moves all points in time, selected or not, and FragFX remembers by how much. This makes it easy to use one flight for several moments:

```
afx_path offset now#2
afx_path offset none
```

The first line lets point 2 come now, and `offset now#2-1` a second earlier. The second line brings the path back to its own time.

## List and remove points

`list` shows the number of every point, with its tick and view, and the settings of the path. `remove` deletes the point with that number.

## Save and load

Relative names are saved in `~/Movies`, or in [`AFX_OUTPUT_DIR`](/cli/reference#environment-variables), and `.json` is added if there is no ending. `save` never overwrites a file. `load` replaces the current path.

Saved paths also work in [job files](/guides/render-jobs#camera-path-files), which describe the format.

### Files from HLAE

`load` also opens the XML files of `mirv_campath`, and `save flight.xml` writes one. Open the demo first: HLAE stores the time of the match, and FragFX needs the demo to find the right place.

Points, zoom, selection, shift, and whether the flight is straight or curved are all kept. Between the points, FragFX has its own curve, so a curved flight can look a little different there than in HLAE.

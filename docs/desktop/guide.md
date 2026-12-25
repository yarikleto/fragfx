---
description: "How to use the FragFX app on a Mac: start CS:GO for movie making, render clips and drag them into your video editor. Like the HLAE (advancedfx) window on Windows."
---

# Use the App <Badge type="warning" text="experimental" />

FragFX starts CS:GO for movie making, renders your clips and gives them to your video editor. [Install it](/desktop/) first.

![The FragFX app renders five clips from two lists](/app.webp)

This is the first version. Next, you will be able to choose kills from a demo and move the camera with buttons.

## Start CS:GO

Click **CS:GO** in the top right corner, then **Start CS:GO**. Now you can [record a clip by hand](/guides/first-recording).

You can change these settings before. FragFX remembers them.

| Setting | What it does |
| --- | --- |
| Game folder | Where CS:GO is installed. Usually you can leave it. If you have chosen another folder, **Use Steam’s usual folder** goes back |
| Picture size | The size of the game, and so of the videos that you record by hand |
| Show as | A window or the full screen |
| More game options | For people who use launch options. You can leave it empty |

If something is missing, such as Steam, the same panel tells you what to do.

## Render clips

FragFX can record many clips while you do something else. It needs a list of them, called a job file. [How to make one](/guides/render-jobs)

1. **Drop** the job file into the window. You can drop several.
2. Click **Render**. CS:GO opens by itself, records one clip after another and closes. Leave the game window alone meanwhile.
3. **Drag** a finished clip straight into your video editor. You can also click its picture to watch it, or the folder to find the file.

| You want to | Do this |
| --- | --- |
| Stop | Click **Stop**. Finished clips stay, and you can render the others later |
| Repeat clips that failed | Click **Try again**. The app shows why each one failed |
| Change a job file | Save your changes and drop the file into the window again. It takes the place of the old one |
| Record a finished clip again | Delete its video, then drop the job file into the window again |
| Tidy up the list | Click the cross next to a clip. Its video is not deleted |

If a video from the list is already there, FragFX shows it as finished and keeps it.

If you quit FragFX while it renders, it asks first. Finished clips stay.

The size, frame rate and format of these videos are written in the job file.

## New versions

When FragFX starts, it asks GitHub whether there is a newer version, and tells you. It does not install anything by itself. You can switch this off in the **CS:GO** panel.

::: details Where FragFX keeps its files
In the folder `~/Library/Application Support/FragFX`:

- `settings.json` has your settings. The [CLI](/cli/) uses the game folder from it too.
- `game.log` has the game's messages from the last start, or from the last rendering that failed. It helps when you report a problem.
:::

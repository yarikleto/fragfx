---
description: "How to use the FragFX app on a Mac: drop a CS:GO demo, choose the kills, render them as clips and drag them into your video editor. An HLAE (advancedfx) alternative."
---

# Use the App <Badge type="warning" text="experimental" />

Drop a CS:GO demo into FragFX, choose the kills you like, and get a video of each one for your editor. [Install the app](/desktop/) first.

![FragFX shows a match: players on the left, moments with their kills in the middle, and settings for the clips on the right](/app.webp)

This is an early version. Next, you will be able to move the camera with buttons.

## Choose kills

A demo is a recording of a match, a file that ends with `.dem`.

1. **Drop** the demo into the window, or click **Open a demo**. You see the score, the players and their kills. The game does not start for this. If macOS asks whether FragFX may access the folder with your demo, click **Allow**.
2. **Find a moment.** A moment is all kills of one player in one round. At first you see the moments with three and more kills. The buttons above the list show headshots, AWP kills or everything. Click a player on the left to see only theirs.
3. **Choose.** Click the box in front of a moment to take all its kills, or click single kills. They stay chosen when you look at other players.
4. **Set up the clips** on the right:

   | Setting | What it does |
   | --- | --- |
   | Before the first kill, After the last kill | How many seconds the clip shows before and after |
   | Speed | **2x slower** and **5x slower** give you smooth slow motion. The video is already slow, so do not slow it down again in your editor. The sound is slower and deeper too |
   | HUD | Everything the game shows on the screen, only the list of kills, or a clean picture |

5. Click **Make clips**. They wait for you in **Export**, and you can choose more.

Good to know:

- Kills of the same player that follow each other closely share one clip. The panel shows how many clips you get, and how long they are.
- If the player dies before the clip ends, the game shows someone else from then on. FragFX tells you so. Choose less time after the last kill if you do not want that.
- You cannot choose kills by bots, because the game cannot show their view in a clip.
- FragFX has been checked with demos that a server recorded (GOTV). These are the ones you download after a match. A demo that you recorded yourself has only your own view.

## Render clips

Click **Export** at the top. FragFX can record many clips while you do something else.

1. **Check the settings** on the right. They are for all clips from your demos that are not recorded yet.

   | Setting | What it does |
   | --- | --- |
   | Made for | **Editing** makes large files that every editor cuts smoothly (ProRes). **Sharing** makes small files to send and upload (H.264) |
   | Your timeline | The frames per second of your project in the editor |
   | Picture size | The size of the videos |
   | Save in | The folder for your videos. Each demo gets its own folder in it. Without a choice, this is **Movies**, **FragFX** |

2. Click **Render**. CS:GO opens by itself, records one clip after another and closes. Steam must be running. Leave the game window alone meanwhile.
3. **Drag** a finished clip straight into your video editor. You can also click its picture to watch it, or the folder to find the file.

The name of a video says what is in it: `r07_kolt_3k.mov` is round 7, the player kolt, 3 kills.

| You want to | Do this |
| --- | --- |
| Add more clips while it renders | Go back to **Match** and choose more kills. They are rendered too |
| Stop | Click **Stop**. Finished clips stay, and you can render the others later |
| Repeat clips that failed | Click **Try again**. The app shows why each one failed |
| Tidy up the list | Click the cross next to a clip. Its video is not deleted |

If you quit FragFX while it renders, it asks first. Finished clips stay, and the others are there again when you open FragFX the next time.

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

## Job files

A job file is a list of clips that you or another program has written. It can do things that the app cannot do yet, such as record a camera flight. [How to make one](/guides/render-jobs)

Drop it into the window, then click **Render**. You can drop several. Size, frame rate and format are written in the file, so the settings in **Export** do not change them.

| You want to | Do this |
| --- | --- |
| Change a job file | Save your changes and drop the file into the window again. It takes the place of the old one |
| Record a finished clip again | Delete its video, then drop the job file into the window again |

If a video from the list is already there, FragFX shows it as finished and keeps it.

FragFX also saves the clips that you make from a demo as a job file, next to their videos. The [CLI](/cli/reference#fragfx-render) can render it.

## New versions

When FragFX starts, it asks GitHub whether there is a newer version, and tells you. It does not install anything by itself. You can switch this off in the **CS:GO** panel.

::: details Where FragFX keeps its files
In the folder `~/Library/Application Support/FragFX`:

- `settings.json` has your settings, your last demos and the lists that are not finished. The [CLI](/cli/) uses the game folder from it too.
- `game.log` has the game's messages from the last start, or from the last rendering that failed. It helps when you report a problem.
:::

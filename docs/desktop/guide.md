---
description: "How to use the FragFX app on a Mac: choose kills in a CS:GO demo, fly the camera with buttons and a timeline, and render clips for your video editor. An HLAE (advancedfx) alternative."
---

# Use the App <Badge type="warning" text="experimental" />

Drop a CS:GO demo into FragFX, choose the kills you like, and get a video of each one for your editor. [Install the app](/desktop/) first.

![FragFX shows a match: players on the left, moments with their kills in the middle, and settings for the clips on the right](/app.webp)

The app has three places, at the top of the window:

- **Match** finds the kills. [Choose kills](#choose-kills)
- **Studio** moves the camera and records by hand, while the game shows the picture. [Work in Studio](#studio)
- **Export** makes the videos. [Render clips](#render-clips)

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
   | HUD | Everything the game shows on the screen, only the list of kills, the list with the crosshair (**Crosshair**), or a clean picture |
   | Layers | Parts of the picture as files of their own next to the video, such as only the players. See [Layers](#layers) |

5. Click **Make clips**. They wait for you in **Export**, and you can choose more.

Good to know:

- Kills of the same player that follow each other closely share one clip. The panel shows how many clips you get, and how long they are.
- If the player dies before the clip ends, the game shows someone else from then on. FragFX tells you so. Choose less time after the last kill if you do not want that.
- You cannot choose kills by bots, because the game cannot show their view in a clip.
- FragFX has been checked with demos that a server recorded (GOTV). These are the ones you download after a match. A demo that you recorded yourself has only your own view.

## Studio

Studio controls the running game: you go through the demo, fly the camera and record, with buttons instead of console commands. The picture is in the game's own window. Put the two windows next to each other or one below the other.

![Studio: play buttons and a timeline with kills, camera points and the marked clip on the left, the settings of the camera on the right](/studio.webp)

### Open a moment

1. In **Match**, click **Open in Studio** next to a moment.
2. If CS:GO is not running, click **Start CS:GO**. The first start can take a minute.

The game opens the demo and waits two seconds before the first kill. The first jump far into a new demo can take up to half a minute, because the game has to read everything before it. Later jumps are quick.

::: tip Little space on your screen?
Studio can be a low window below the game. Make it as low as you like, and check **Keep this window above the game** to always see it. A smaller **Picture size** under **CS:GO** makes the game's window smaller too.
:::

### Go through the demo

| You want to | Do this |
| --- | --- |
| Play and pause | <kbd>Space</kbd>, or the button in the middle |
| Go to the next or previous kill | <kbd>↓</kbd> and <kbd>↑</kbd>, or the buttons beside it |
| Go to any place | Click the timeline, or drag the yellow line and let go |
| Go a small step | <kbd>←</kbd> and <kbd>→</kbd> |
| See more or less time | Pinch on the trackpad over the timeline, or press <kbd>-</kbd> and <kbd>+</kbd> |
| Move the timeline | Scroll over it |

The time is the time of the round, as the clock in the game would count it from zero.

### Fly the camera

1. Switch on **Free camera**.
2. Click the game's window. Look around with the mouse, fly with <kbd>W</kbd> <kbd>A</kbd> <kbd>S</kbd> <kbd>D</kbd>, and go faster with <kbd>Shift</kbd>. [All keys](/commands/afx_cam#controls)
3. Press <kbd>⌘</kbd> <kbd>Tab</kbd> to come back to FragFX.

**Zoom**, **Tilt** and **Flying speed** change the camera at once. A small number for zoom shows things larger.

#### Make it fly as you like

Open **How it flies**. FragFX remembers what you choose, also for the next start.

| Setting | What it does |
| --- | --- |
| Smooth flying | The camera starts and stops softly, as if it were heavy. **Half of the way takes** says how soft |
| Mouse | How strongly the mouse turns the camera |
| Fly with the mouse buttons | Hold the left button and move the mouse to fly forward, back and sideways. The right button is for up and down |
| Turn along with a tilted camera | When the camera is tilted, the mouse turns it along its own picture, not along the ground |
| Mouse wheel | Changes the speed or the zoom |
| Every key and direction | The strength of each single key and of the mouse. [What the values mean](/commands/afx_cam#all-settings) |

**All as usual** brings everything back. Below it you can type an exact position and direction. A field that you leave empty stays as it is.

#### Keep good views

Open **Stored views**, type a name and click **Store this view**. Click the name later to go there again, or use only its **Place**, **Direction** or **Zoom**. FragFX keeps the views for each map, so they are there in the next demo on the same map.

### Make a camera flight

You choose a few views, called points, and the camera flies smoothly through them.

1. Fly to the first view and press <kbd>K</kbd>, in the game or in FragFX. A point appears on the timeline.
2. Play the demo a little, pause it, fly to the next view and press <kbd>K</kbd> again. In the game, <kbd>Return</kbd> plays and pauses.
3. Press <kbd>L</kbd> or click **Play path** to see the flight. It begins at the first point.

| You want to | Do this |
| --- | --- |
| See a point | Click it. The game goes there |
| Change its zoom or tilt | Click it and move the sliders. The game shows the change |
| Give it another view | Click it, fly to the new view and press <kbd>K</kbd> |
| Make the camera arrive earlier or later | Drag the point |
| Select several points | Drag over them on the timeline, or click them with <kbd>⇧</kbd> held down |
| Move several points | Select them and drag one of them |
| Delete points | Select them and press <kbd>⌫</kbd> |
| Take back a change | <kbd>⌘</kbd> <kbd>Z</kbd>, as often as you like |

FragFX remembers the flight of every demo, also when you quit the app or the game crashes. **Save path** and **Open path** are for flights that you want to use elsewhere, such as in a [job file](/guides/render-jobs#camera-path-files).

**Open path** also opens the XML files of HLAE, and **Save for HLAE** writes one. [What is different](/guides/from-hlae#camera-paths)

#### See the flight in the game

Open **In the game** and check **Draw the path**. You see the flight as a line with a small camera and a number at every point, also behind walls. Selected points are orange. The line is hidden while the path plays, and it is never in a recording.

#### Change the whole flight

Open **Arrange**. Its controls change the selected points, or the whole flight if none is selected.

| You want to | Do this |
| --- | --- |
| Let it begin at the yellow line | **Start here** |
| Let it come earlier or later | Type the seconds at **Move in time**. A negative number is earlier |
| Make it faster or slower | Type a new **Length** |
| Bring it to the camera | **Move to the camera** |
| Look in one direction all the time | Fly there and click **Look as now** |
| Use one zoom for all points | **Zoom as now** |
| Turn it | Type degrees at **Turn around the middle**. The second field turns sideways |
| Use the same flight in another place | Fly to the view with which it should begin, and click **Fit** |
| Use the same flight for another moment | Go there and click **Point 1 is now**. **Take the shift back** returns to the first moment |

#### Straight or curved

Open **Movement**. **Curved** flies softly through the points, **Straight** goes from point to point in a line. You can choose it for the position, the direction and the zoom on their own.

If you uncheck **Stay at the first and last point**, you see the player's view before and after the flight.

### Kill feed and sounds

The panel on the right also chooses what the game shows and plays:

| Setting | What it does |
| --- | --- |
| HUD | Everything, only the list of kills, the list with the crosshair (**Crosshair**), or nothing |
| Only kills of | The list shows only the kills of the player that you watch now, also if you watch somebody else later |
| Red frame for | The kills of the player that you watch now have a red frame, and those of the others appear too |
| Kills stay | Kills do not disappear from the list. After a jump or a new round it starts empty |
| On the screen for, With a red frame | How many seconds of the match usual kills stay, and those with a red frame |
| Numbers of the players | Shows the number that the game has given to each player, with the name or instead of it |
| Mute | Leaves out radio messages, the announcer, the music or voice chat |

You see and hear the change at once. A recording and a clip that you make here get the same.

#### Hide or change single kills

Open **Rules and single kills** and play the demo. The last kills appear in a list, with those that are hidden crossed out.

- **Hide kills like this** hides all kills of this player with this weapon.
- **Change** opens a window. At the top you see for which kills the change is, and below it what happens to them: another name, another weapon, other icons, a red frame, or no kill at all. Change only what you need and click **Save rule**.

Both make a rule, and you see it below the kills. **Edit**, **Up**, **Down** and **Delete** change the list. For each kill, the first rule that fits is used, so put special rules above general ones. **New rule** starts with an empty window.

Rules change what the kill feed shows. The scoreboard and the names in the match stay as they are.

**Make up a kill** shows a kill that did not happen. Choose at least the victim and the weapon, and click **Show it now**. It appears at once in the game, so start the recording before that. A made-up kill does not become a part of a clip that you make here. For clips, write it into a [job file](/guides/render-jobs#change-the-kill-feed).

#### Mute single sounds

Open **Single sounds** and play the demo. The last sounds appear with the names of their files. Click one, and it is muted from the next time on. Click it again to hear it.

To mute more at once, type a part of the name, such as `weapons/awp`, and press <kbd>Return</kbd>. The cross next to a name takes it back.

### Layers

A layer is a part of the picture as a file of its own: only the players, or only the map without them. In your editing program you put the layers on top of each other and place something in between, for example a name that stands **behind** a player: [see every step](/guides/name-behind-a-player). The usual video is always recorded too.

1. Open **Layers** on the right and check what you need. For a name behind a player, that is **Map** and **Players**.
2. Click the eye next to a layer. The game's window now shows only this layer. A pattern of gray squares means that nothing is there: this part will be transparent. **All layers** shows them beside each other, and **Usual picture** brings back the game.
3. Record, or click **Use as clip**. The files are next to the video and have its name, followed by the name of the layer: `r07_kolt.mov` and `r07_kolt players.mov`.

| Layer | What it shows |
| --- | --- |
| No HUD | The usual picture without the HUD. The HUD is everything the game shows on top, such as the health and the list of kills |
| Map | The map without players and weapons. Shadows of players stay |
| Players | Players and weapons, cut out, with the bright outlines that you see through walls |
| HUD | The HUD, cut out |
| Mask | Players and weapons white, everything else black |
| Distance | Near is dark and far is bright. Editing programs use it for fog or for a blurred background |
| Distance, map only; Distance, players only | The same for one part of the picture |

The button next to the eye opens the settings of a layer. The arrow at the top brings you back. You can leave out the weapon in the hands, choose a green background for a program that cannot read transparency, set which distances are black and white, choose [another format](/guides/formats#another-format-for-a-layer), or give the file another name. **Copy this layer** gives you the same layer twice, for example with two distances. You can have up to 8 layers.

The arrow that turns back at the top undoes the last change of the layers, and so does <kbd>⌘</kbd> <kbd>Z</kbd> while the settings of a layer are open.

#### Change what a layer shows

Under **What it shows** you choose for each part of the picture how it looks: as usual, hidden, see-through, or in one color. For players there are also **Team colors**. A click on the colored box changes the color.

In the layer **Players** you first choose who is in it: everybody, the player that you watch, or players by name. Everybody else leaves a hole where they stand in front. [One player in color](/guides/one-player-in-color) shows an example with every step.

- **Pick something in the game** is for everything else, such as a poster on a wall. The game's window gets an orange frame. Click the thing there, and FragFX shows what it is. Then you hide it, or give it a color. <kbd>Esc</kbd> stops. If the free camera has the mouse, a cross shows the middle of the picture, and a click takes what is there.
- **All rules** shows what your choices have become. A rule says what it is for and how it is drawn. The first rule that fits is used, so rules for single things belong at the top. You can change, move and delete rules, or write your own. [All about rules](/commands/afx_layer#rules)
- **Make them exact** appears when you use one color. The game puts a glow and a color correction over everything, so your color comes out a little different. This button switches both off for the layer.

#### Change the picture of a layer

Open **Picture** in the settings of the layer:

| Setting | What it does |
| --- | --- |
| Glow and color correction, off for exact colors | Uncheck it to get exactly the colors that you chose |
| Blur what is far away | Blurs like the lens of a real camera. You choose until where the picture is sharp, from where it is most blurred, and how strong the blur is. Distances are in units of the game: a player is 72 units tall |
| Blur what is very near too | The same for what is directly in front of the camera |
| Gray veil inside smoke | The gray picture that you see when you stand in smoke. Less of it lets you see through |
| Also draw the map behind walls | For a camera that flies through walls and sees holes in the map |

The names of the game for its own picture settings go into **Game variables**. They count only for this layer. **Game variables** below **Sounds** are for every recording. Afterwards the game has its old values again.

#### Effects of a layer

The layers **No HUD** and **Map** can have effects that were made for ReShade, such as film grain or other colors. Open **Effects** in the settings of the layer. [Effects from ReShade Presets](/guides/reshade-effects) shows where to get effects, and every step.

- **Choose a preset** opens a preset, a file that ends with `.ini`. The list shows its effects.
- The switch next to an effect turns it on and off. The button beside it opens its settings. **As in the preset** takes back a setting that you changed.
- If an effect cannot be used, the reason stands below it. The other effects still work.
- **Folders with effects** are the places where FragFX looks for effect files, besides the folder of the preset. The app keeps them for the next start.
- **Save as a new preset** writes your changes into a file. The preset that you opened does not change, unless you choose the same file.

In **Match** you choose only the preset, and all clips get it as it is. To change it, use Studio and save a new preset there. If the file of the preset is gone when you render, the clip is not recorded and **Export** says why. If only single effects are missing, the clip is recorded without them, and **Export** names them.

Under the list of layers you see how many times the game draws each picture while it records. The more often, the longer a recording takes. **Players** and **HUD** also make [large files](/commands/afx_layer#speed-and-size).

FragFX keeps the layers of Studio for the next start. The ones in **Match** are apart from them: they are for the clips that you make there from then on. **Export** shows the layers of each clip.

### Record what you see

Click **Record** or press <kbd>V</kbd>, and again to stop. The game looks slow meanwhile. That is normal: it saves every single picture, and the video plays smoothly. Then **Show in Finder** shows the file, and those of its [layers](#layers).

Open **Recording** in the panel on the right to choose the [format](#formats), the [motion blur](#motion-blur) and where the sound goes. The frame rate and the folder are the ones from **Export**, and the speed is the one from **Match**. The line next to **Record** says what you will get. The video is as large as the game's window.

#### Formats

**Made for** chooses the kind of file. **Add a second file** saves the same recording in another format as well, for example a large file for editing and a small one to send. Up to four are possible. [Which format do I need?](/guides/formats)

**Make an own format** opens a window:

1. Type a short name, such as `small`. It becomes a part of the file name.
2. Choose an encoder, which is the kind of video, and how good the picture should be.
3. Click **Save**. The format is now in the list, and the next recording uses it.

If you know FFmpeg, open **Options for FFmpeg** and write them yourself. If one is not allowed, the window says which one and why.

#### Motion blur

**Good** or **Very good** makes fast movements smooth like in a film. The game draws each picture 8 or 16 times, so recording takes much longer. **Shutter** says how much blur there is, and 180° looks like a film camera. [See the difference](/guides/motion-blur)

#### Sound

The sound is in the video. **WAV file** saves it next to a silent video, **Both** does both, and **None** leaves it out.

Studio and **Export** share these settings, and FragFX keeps them for the next start.

#### If the game crashes

FragFX keeps what it had recorded until then. After a few seconds, a message at the bottom of the window tells you where the video is: in the same folder, with **(recovered)** at the end of its name. It has no sound. Layers are saved in the same way. If the app was closed too, you get the message when you open it again.

If the message says that the recording is lost, record that part again.

### Use a part as a clip

Instead of recording yourself, you can let FragFX render a part of the demo later, in the size from **Export**.

1. Go to the start and press <kbd>I</kbd>. Go to the end and press <kbd>O</kbd>. You can drag both ends of the blue bar.
2. Choose under **Clip shows** what to record: your **camera path**, or the view of the player that you watch in the game.
3. Click **Use as clip**. It waits in **Export** and keeps the camera flight as it is now, also if you change it later.

## Render clips


Click **Export** at the top. FragFX can record many clips while you do something else.

1. **Check the settings** on the right. They are for all clips from your demos that are not recorded yet.

   | Setting | What it does |
   | --- | --- |
   | Made for | **Editing** makes large files that every editor cuts smoothly (ProRes). **Sharing** makes small files to send and upload (H.264). There are [more formats](#formats), also several at once |
   | Quality | Only for **Sharing**. **Small file** is enough for messengers, **Highest** is for a video that you cut again |
   | Your timeline | The frames per second of your project in the editor |
   | Motion blur | Makes fast movements smooth like in a film. [See the difference](/guides/motion-blur) |
   | Sound | In the video, as a WAV file, both, or none |
   | Picture size | The size of the videos |
   | Save in | The folder for your videos. Each demo gets its own folder in it. Without a choice, this is **Movies**, **FragFX** |
   | Fit the display to large videos | If a video does not fit on your display, everything on it looks smaller while FragFX renders. Then it changes back by itself. If you switch this off, such videos become smaller than chosen |

   Click **Kill feed, sounds, game settings** for more:

   | Setting | What it does |
   | --- | --- |
   | Only the kills of the clip’s player | The kill feed shows nobody else's kills. For clips that show a player's view |
   | Kills stay until the end | You see all kills of the clip when it ends |
   | Mute | Leaves out radio messages, the announcer, the music or voice chat |
   | Game settings | For people who know the console of CS:GO: a name and a value in each line, such as `viewmodel_fov 68`. They are only for the clips, and [your game stays as it is](/guides/render-jobs#game-settings) |

   ::: tip You chose **Crosshair**, but see none?
   The game shows the crosshair that the player in the demo has chosen, and some players have one that you hardly see. For your own crosshair, write `cl_show_observer_crosshair 0` into **Game settings**.
   :::

2. Click **Render**. CS:GO opens by itself, records one clip after another and closes. Steam must be running. Leave the game window alone meanwhile.
3. **Drag** a finished clip straight into your video editor. You can also click its picture to watch it, or the folder to find the file.

The name of a video says what is in it: `r07_kolt_3k.mov` is round 7, the player kolt, 3 kills.

| You want to | Do this |
| --- | --- |
| Add more clips while it renders | Go back to **Match** and choose more kills. They are rendered too |
| Stop | Click **Stop**. Finished clips stay, and you can render the others later |
| Repeat clips that failed | Click **Try again**. The app shows why each one failed |
| Tidy up the list | Click the cross next to a clip. Its video is not deleted |

If CS:GO is open when you click **Render**, FragFX asks whether to close it. A recording that is running is completed first.

If you quit FragFX while it renders, it asks first. Finished clips stay, and the others are there again when you open FragFX the next time.

## Start CS:GO

Studio has a button for this when it needs the game. You can also click **CS:GO** in the top right corner, then **Start CS:GO**.

You can change these settings before. FragFX remembers them.

| Setting | What it does |
| --- | --- |
| Game folder | Where CS:GO is installed. Usually you can leave it. If you have chosen another folder, **Use Steam’s usual folder** goes back |
| Picture size | The size of the game, and so of the videos that you record in Studio |
| Show as | A window or the full screen. For Studio, a window is better |
| More game options | For people who use launch options. You can leave it empty |

If something is missing, such as Steam, the same panel tells you what to do.

## Find a command

Press <kbd>⌘</kbd> <kbd>K</kbd> and type what you want to do, such as `kill feed` or `slow`. Names from the console and from HLAE work too: `mirv_campath` leads you to the camera path. FragFX opens the right place and marks the control.

HLAE commands that FragFX does not have yet are listed as **In progress**.

## Job files

A job file is a list of clips that you or another program has written. It is useful when a program makes your lists. [How to make one](/guides/render-jobs)

Drop it into the window, then click **Render**. You can drop several. Size, frame rate and format are written in the file, so the settings in **Export** do not change them.

| You want to | Do this |
| --- | --- |
| Change a job file | Save your changes and drop the file into the window again. It takes the place of the old one |
| Record a finished clip again | Delete its video and all files that belong to it, then drop the job file into the window again |

If a video from the list is already there with all its files, FragFX shows the clip as finished and keeps the files. If only some of them are there, it tells you which file to move or delete.

FragFX also saves the clips that you make from a demo as a job file, next to their videos. The [CLI](/cli/reference#fragfx-render) can render it.

## New versions

When FragFX starts, it asks GitHub whether there is a newer version, and tells you. It does not install anything by itself. You can switch this off in the **CS:GO** panel.

::: details Where FragFX keeps its files
In the folder `~/Library/Application Support/FragFX`:

- `settings.json` has your settings, your last demos and the lists that are not finished. The [CLI](/cli/) uses the game folder from it too.
- `paths` has the camera flight and the marked part of each demo.
- `views` has the stored views of each map, and `camera.json` how the camera flies.
- `game.log` has the game's messages from the last start, or from the last rendering that failed. It helps when you report a problem.
:::

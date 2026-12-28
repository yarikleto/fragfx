---
description: "Use ReShade presets and effects in CS:GO demos on macOS: film grain, colors, sharpening and blur on a layer of your clip, without ReShade itself and as an alternative to the ReShade addon of HLAE (advancedfx)."
---

# Effects from ReShade Presets

Give your clip film grain, dark corners, other colors or a blur in the distance. FragFX reads presets and effect files that were made for ReShade, a tool for Windows games. You do not need ReShade itself. <Badge type="warning" text="experimental" />

## How it works

| What you need | What it is |
| --- | --- |
| Effect files | Small programs that change a picture. Their names end with `.fx` |
| A preset | A text file that ends with `.ini`. It lists effects and their settings |

FragFX records the usual video as always, without effects. Beside it you get a second file, a layer, that has them. So you can still change your mind when you edit.

## 1. Get effects

FragFX brings no effects of its own. Their authors give them away on GitHub. FragFX was tested with these collections:

| Collection | What is in it |
| --- | --- |
| [Standard effects](https://github.com/crosire/reshade-shaders/tree/slim) | A few effects, and files that nearly all others need. **Get this one in any case** |
| [SweetFX](https://github.com/CeeJayDK/SweetFX) | Film grain, vignette, curves, sharpening |
| [qUINT](https://github.com/martymcmodding/qUINT) | Bloom, depth of field, soft shadows in corners |
| [prod80](https://github.com/prod80/prod80-ReShade-Repository) | Colors, contrast, film looks |

1. Open the page of a collection. Click the green button **Code**, then **Download ZIP**.
2. Double-click the file in Finder to unpack it.
3. Make a folder that you want to keep, for example `effects` in **Movies**, and move the unpacked folders into it.

Each author decides what you may do with the effects. Read the license on the page before you pass them on.

## 2. Get a preset

If you have a preset from ReShade, or have downloaded one, use it. Its effects must be in your folder.

If you have none, write a small one:

1. Open **TextEdit** and choose **Format**, then **Make Plain Text**.
2. Write one line with the effects that you want, with commas between them. Each one has its name, `@`, and its file:

   ```
   Techniques=Vignette@Vignette.fx,FilmGrain@FilmGrain.fx,Curves@Curves.fx
   ```

3. Save it as `film.ini`. If macOS asks about the ending, click **Use .ini**.

The effects work one after the other, in this order.

## 3. Choose the preset

1. Drop your demo into [the app](/desktop/), and open the moment in **Studio**.
2. Open **Layers** on the right and check **No HUD**.
3. Click the button next to the eye. The settings of the layer open.
4. Click the eye at the top. The game's window now shows this layer.
5. Open **Effects**, and click **Choose a preset**. Choose your file. If effects are missing, the list says so.
6. Open **Folders with effects**, click **Add a folder**, and choose your folder with the effects. The picture changes at once.

You need to add the folder only once.

## 4. Change the effects

- The switch next to an effect turns it on and off.
- The button beside the switch opens the settings. Drag a slider, and the game's window shows the result.
- **As in the preset** takes back a setting. The arrow at the top undoes the last change.
- **Save as a new preset** saves your changes in a file. Now you can use it for other clips too.

## 5. Record

Go to the beginning of the moment, play the demo, and click **Record**. Click it again at the end. You get two files: `take 1.mp4` is the usual video with sound, and `take 1 clean.mp4` has the effects. In your editing program, put the second one over the first to have picture and sound.

If you want the HUD in the picture, check **With the HUD** in the settings of the layer. The effects do not change the HUD.

For clips that you make in **Match**, open **Layers** there, check **No HUD**, and choose your preset under **Effects**. All clips get it.

## If something looks wrong

- **"It needs the file ReShade.fxh".** Get the standard effects from the table above, and put them into your folder.
- **An effect needs a picture.** Some effects show or use a picture that you must have, for example a color table. Put it into your folder with the name in the message.
- **An effect "needs compute shaders".** This kind of effect cannot run on a Mac with CS:GO. Switch it off.
- **An effect is on, but you see no change.** Many effects do nothing until you change their settings.
- **The game becomes slow.** Some effects take a lot of time for each picture. The finished video plays smoothly all the same.

## Next

- Everything that you can type: [Effects in `afx_layer`](/commands/afx_layer#effects).
- Use a preset in a job file: [Effects in layers](/guides/render-jobs#effects-in-layers).

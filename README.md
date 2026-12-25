<p align="center">
  <a href="https://yarikleto.github.io/fragfx/"><img src=".github/readme/banner.webp" width="100%" alt="FragFX: cinematic movies from CS:GO demos, natively on macOS"></a>
</p>

<p align="center">
  An independent alternative to <a href="https://github.com/advancedfx/advancedfx">HLAE (advancedfx)</a>.<br>
  Works on <b>macOS</b> today. <b>Linux</b> is next, <b>Windows</b> is planned.
</p>

<p align="center">
  <a href="https://yarikleto.github.io/fragfx/"><img src=".github/readme/button-website.svg" height="46" alt="Open the website"></a>
  <a href="https://yarikleto.github.io/fragfx/guides/installation"><img src=".github/readme/button-install.svg" height="46" alt="Install"></a>
  <a href="https://yarikleto.github.io/fragfx/commands/"><img src=".github/readme/button-commands.svg" height="46" alt="Commands"></a>
</p>

<p align="center">
  <a href="https://yarikleto.github.io/fragfx/commands/afx_record"><img src=".github/readme/card-record.svg" width="270" alt="Recording: every frame, with sound, in H.264 or ProRes"></a>
  <a href="https://yarikleto.github.io/fragfx/commands/afx_cam"><img src=".github/readme/card-camera.svg" width="270" alt="Free camera: fly through a demo, playing or paused"></a>
  <a href="https://yarikleto.github.io/fragfx/commands/afx_path"><img src=".github/readme/card-path.svg" width="270" alt="Camera paths: smooth flights through the points you save"></a>
  <a href="https://yarikleto.github.io/fragfx/commands/afx_hud"><img src=".github/readme/card-hud.svg" width="270" alt="HUD control: everything, only the kill feed, or a clean picture"></a>
  <a href="https://yarikleto.github.io/fragfx/guides/render-jobs"><img src=".github/readme/card-jobs.svg" width="270" alt="Job files: render many clips with one command"></a>
  <a href="https://yarikleto.github.io/fragfx/commands/hlae/csgo"><img src=".github/readme/card-hlae.svg" width="270" alt="HLAE commands: what already works, and what is still to come"></a>
</p>

## Quick start

You need a Mac (Apple Silicon with Rosetta, or Intel) and Steam with CS:GO (app 4465480, version 1.38.8.1).

```bash
xcode-select --install   # compiler
brew install ffmpeg      # video encoder
make
./launch.sh              # starts CS:GO with FragFX
```

Then open the game's console:

```
playdemo /path/to/match.dem
demo_gototick 60000
afx_record start clip.mp4
afx_record stop
```

The video is saved in `~/Movies`. No game files are changed.

> [!IMPORTANT]
> For demos and movies only. The game always starts with `-insecure`, so it cannot join VAC-secured servers. Do not try to work around that.

<details>
<summary><b>Development</b></summary>

```bash
make test                          # does not open the game window
./tests/game.sh start              # starts the real game for checks
./tests/game.sh cmd afx_version    # sends it a console command
./tests/game.sh log
./tests/game.sh stop
```

Do not use the game's own `-netconport` on macOS: it freezes the game when a client connects.

The website is in [`docs`](docs). To see it on your computer: `cd docs && npm ci && npm run dev`

</details>

## Credits

Inspired by [HLAE](https://github.com/advancedfx/advancedfx) by advancedfx.org. FragFX is not an official HLAE release and is not affiliated with Valve. Released under the [MIT license](LICENSE).

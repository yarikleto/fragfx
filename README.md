<p align="center">
  <a href="https://yarikleto.github.io/fragfx/"><img src=".github/readme/banner.webp" width="100%" alt="FragFX: cinematic movies from CS:GO demos, natively on macOS"></a>
</p>

<p align="center">
  An independent alternative to <a href="https://github.com/advancedfx/advancedfx">HLAE (advancedfx)</a>.<br>
  Works on <b>macOS</b> today. <b>Linux</b> is next, <b>Windows</b> is planned.
</p>

<p align="center">
  <a href="https://yarikleto.github.io/fragfx/"><picture><source media="(prefers-color-scheme: dark)" srcset=".github/readme/button-website-dark.svg"><img src=".github/readme/button-website-light.svg" height="50" alt="Open the website"></picture></a>
  <a href="https://yarikleto.github.io/fragfx/guides/installation"><picture><source media="(prefers-color-scheme: dark)" srcset=".github/readme/button-install-dark.svg"><img src=".github/readme/button-install-light.svg" height="50" alt="Install"></picture></a>
  <a href="https://yarikleto.github.io/fragfx/commands/"><picture><source media="(prefers-color-scheme: dark)" srcset=".github/readme/button-commands-dark.svg"><img src=".github/readme/button-commands-light.svg" height="50" alt="Commands"></picture></a>
</p>

<p align="center">
  <a href="https://yarikleto.github.io/fragfx/commands/afx_record"><picture><source media="(prefers-color-scheme: dark)" srcset=".github/readme/card-record-dark.svg"><img src=".github/readme/card-record-light.svg" width="270" alt="Recording: every frame, with sound, in H.264 or ProRes"></picture></a>
  <a href="https://yarikleto.github.io/fragfx/commands/afx_cam"><picture><source media="(prefers-color-scheme: dark)" srcset=".github/readme/card-camera-dark.svg"><img src=".github/readme/card-camera-light.svg" width="270" alt="Free camera: fly through a demo, playing or paused"></picture></a>
  <a href="https://yarikleto.github.io/fragfx/commands/afx_path"><picture><source media="(prefers-color-scheme: dark)" srcset=".github/readme/card-path-dark.svg"><img src=".github/readme/card-path-light.svg" width="270" alt="Camera paths: smooth flights through the points you save"></picture></a>
  <a href="https://yarikleto.github.io/fragfx/commands/afx_hud"><picture><source media="(prefers-color-scheme: dark)" srcset=".github/readme/card-hud-dark.svg"><img src=".github/readme/card-hud-light.svg" width="270" alt="HUD control: everything, only the kill feed, or a clean picture"></picture></a>
  <a href="https://yarikleto.github.io/fragfx/guides/render-jobs"><picture><source media="(prefers-color-scheme: dark)" srcset=".github/readme/card-jobs-dark.svg"><img src=".github/readme/card-jobs-light.svg" width="270" alt="Job files: render many clips with one command"></picture></a>
  <a href="https://yarikleto.github.io/fragfx/commands/hlae/csgo"><picture><source media="(prefers-color-scheme: dark)" srcset=".github/readme/card-hlae-dark.svg"><img src=".github/readme/card-hlae-light.svg" width="270" alt="HLAE commands: what already works, and what is still to come"></picture></a>
</p>

<p align="center">
  <a href="https://yarikleto.github.io/fragfx/desktop/guide"><img src="docs/public/app.webp" width="820" alt="The FragFX app shows the kills of a match and makes clips from them"></a>
</p>

## Quick start

You need a Mac (Apple Silicon with Rosetta, or Intel) and Steam with CS:GO (app 4465480, version 1.38.8.1).

> [!WARNING]
> The app is an unverified build: Apple has not signed or checked it, because that costs $99 a year and this tool earns nothing. macOS blocks it until you allow it. You can also [build it yourself or use the CLI](https://yarikleto.github.io/fragfx/guides/installation#why-does-macos-warn-me).

1. Download **[FragFX-0.11.0-macos.dmg](https://github.com/yarikleto/fragfx/releases/download/v0.11.0/FragFX-0.11.0-macos.dmg)** and drag FragFX to Applications.
2. Open FragFX. macOS stops it. Click **Done**, then go to **System Settings**, **Privacy & Security**, scroll to the bottom and click **Open Anyway**.
3. Install ffmpeg, which saves the video. [This page shows every click](https://yarikleto.github.io/fragfx/desktop/).
4. Drop in a demo, [choose your kills](https://yarikleto.github.io/fragfx/desktop/guide) and click **Render**. Or open a moment in Studio and [record your own camera flight](https://yarikleto.github.io/fragfx/guides/first-recording).

The app is new and still experimental. No game files are changed.

<details>
<summary><b>Command line, for advanced users</b></summary>

```bash
brew tap yarikleto/fragfx https://github.com/yarikleto/fragfx
brew install yarikleto/fragfx/fragfx
fragfx doctor          # checks that everything is there
fragfx launch          # starts CS:GO with FragFX
```

You can also [build it yourself](https://yarikleto.github.io/fragfx/cli/#build-it-yourself).

</details>

> [!IMPORTANT]
> For demos and movies only. The game always starts with `-insecure`, so it cannot join VAC-secured servers. Do not try to work around that.

<details>
<summary><b>Development</b></summary>

To build, you need the Xcode command line tools (`xcode-select --install`) and [Rust](https://rustup.rs). The app also needs [Node.js](https://nodejs.org).

```bash
make                               # creates build/fragfx and build/libafx.dylib
make app                           # creates FragFX.app for this Mac
make -j test                       # does not open the game window
make -j check                      # only the tests that work without the game
make check-app                     # the tests of the app
make dist                          # the files of a release
./tests/game.sh start              # starts the real game for checks
./tests/game.sh cmd afx_version    # sends it a console command
./tests/game.sh log
./tests/game.sh stop
```

Do not use the game's own `-netconport` on macOS: it freezes the game when a client connects.

Before a pull request, run `make test` and `make dist` on a Mac: GitHub checks only the website.

To publish a version, change `VERSION` in `Makefile`, push it to `main`, then run `make release` there. It needs the [GitHub command line](https://cli.github.com), signed in. It tests and builds this commit on your Mac, creates the tag and the release, updates the Homebrew formula in `Formula` and the download link in this file, and removes the release before it. Run `git pull` afterwards. If it stops halfway, run it again.

Do not add comments to the code, unless it is tricky and a reader would get it wrong without one.

The website is in [`docs`](docs). To see it on your computer: `cd docs && npm ci && npm run dev`

</details>

## Credits

Inspired by [HLAE](https://github.com/advancedfx/advancedfx) by advancedfx.org. FragFX is not an official HLAE release and is not affiliated with Valve. Released under the [MIT license](LICENSE).

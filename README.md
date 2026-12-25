<div align="center">
  <img src="docs/public/logo.svg" width="88" alt="">
  <h1>FragFX</h1>
  <p><strong>Cinematic movies from CS:GO demos, natively on macOS.</strong></p>
  <p>An independent alternative to <a href="https://github.com/advancedfx/advancedfx">HLAE (advancedfx)</a>. Linux is next, Windows is planned.</p>
  <img src="docs/public/hero.jpg" alt="A frame from a CS:GO demo, recorded on a Mac with FragFX">
</div>

## Features

- **[Recording](docs/commands/afx_record.md):** every frame, with sound, in H.264 or ProRes
- **[Free camera](docs/commands/afx_cam.md):** fly through a demo, playing or paused
- **[Camera paths](docs/commands/afx_path.md):** smooth flights through saved points
- **[HUD control](docs/commands/afx_hud.md):** all of it, only the kill feed, or nothing
- **[Job files](docs/guides/render-jobs.md):** render many clips with one command

This is an early version.

> [!WARNING]
> For demos and movies only. The game always starts with `-insecure`, so it cannot join VAC-secured servers. Do not try to work around that.

## Quick start

You need a Mac (Apple Silicon with Rosetta, or Intel), Steam with CS:GO (app 4465480, version 1.38.8.1), the Xcode command line tools and ffmpeg.

```bash
xcode-select --install
brew install ffmpeg
make
./launch.sh
```

Then open the game's console:

```
playdemo /path/to/match.dem
demo_gototick 60000
afx_record start clip.mp4
afx_record stop
```

The video is saved in `~/Movies`. No game files are changed.

## Documentation

| | |
| --- | --- |
| [Installation](docs/guides/installation.md) | Requirements, building, solving problems |
| [Your first recording](docs/guides/first-recording.md) | From a demo to a video |
| [Commands](docs/commands) | One page for each command |
| [HLAE commands](docs/guides/from-hlae.md) | What is available, and what is still to come |

To read it as a website: `cd docs && npm ci && npm run dev`

## Development

```bash
make test                          # does not open the game window
./tests/game.sh start              # starts the real game for checks
./tests/game.sh cmd afx_version    # sends it a console command
./tests/game.sh log
./tests/game.sh stop
```

Do not use the game's own `-netconport` on macOS: it freezes the game when a client connects.

## Credits

Inspired by [HLAE](https://github.com/advancedfx/advancedfx) by advancedfx.org. FragFX is not an official HLAE release and is not affiliated with Valve.

## License

[MIT](LICENSE)

import json
import os
import shutil
import signal
import struct
import subprocess
import sys
import tempfile
import time
import unittest

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
PLAYER = "76561198000000000"
PATHS = os.path.join(ROOT, "tests", "paths")
GOOD_PATH = os.path.join(PATHS, "good.json")
FRAGFX = os.path.join(ROOT, "build", "fragfx")

FAKE_GAME = r'''#!/bin/bash
n=$(( $(cat "$FAKE_DIR/starts" 2>/dev/null || echo 0) + 1 )); echo $n > "$FAKE_DIR/starts"; cp "$AFX_JOB" "$FAKE_DIR/plan$n"
say() { echo "$*" >> "$AFX_JOB_STATUS"; }
[ "$FAKE" = blocked ] || echo "[FragFX] loaded"
clips() { grep ^clip "$AFX_JOB" | cut -d' ' -f2; }
case "$FAKE" in
ok) for c in $(clips); do say "done $c 600 1280 720 998 2282 0"; done; say finished;;
missing) say "failed 1 player not in the demo; players: A (1)"; say "done 2 600 1280 720 1 2 1"; say finished;;
crash_once) if [ $n = 1 ]; then say "done 1 600 1280 720 1 2 0"; exit 139; fi
    for c in $(clips); do say "done $c 600 1280 720 1 2 0"; done; say finished;;
early_exit) if [ $n = 1 ]; then exit 255; fi
    for c in $(clips); do say "done $c 600 1280 720 1 2 0"; done; say finished;;
crash) say "progress 1"; clip="$FAKE_DIR/clip1.mp4"; touch "$clip.part-video" "$clip.part-log" "$FAKE_DIR/csgo.WAV"
    printf "picture $clip.part-video\nmuxed $clip.part\nother $clip.part-log\nother $FAKE_DIR/csgo.WAV\n" > "$AFX_RECORDINGS/recording-$n"; exit 139;;
stuck) say "progress 1"; exec sleep 60;;
slow) echo $$ > "$FAKE_DIR/pid"; touch "$FAKE_DIR/clip2.mp4.part-video"
    echo "picture $FAKE_DIR/clip2.mp4.part-video" > "$AFX_RECORDINGS/recording-1"; say "done 1 600 1280 720 1 2 0"; exec sleep 60;;
slow_layers) mkdir "$FAKE_DIR/clip2 depth.part-video"; touch "$FAKE_DIR/clip2 depth.part-video/000001.exr"
    for part in clip2.mp4 "clip2 hud.mov" "clip2 depth"; do
        [ -e "$FAKE_DIR/$part.part-video" ] || touch "$FAKE_DIR/$part.part-video"
        printf "picture $FAKE_DIR/$part.part-video\nmuxed $FAKE_DIR/$part.part\n" >> "$AFX_RECORDINGS/recording-1"
    done; say "done 1 600 1280 720 1 2 0"; exec sleep 60;;
fatal) printf 'FATAL ERROR: Failed to connect with Steam!\n\nPlease check.\n'; kill -ILL $$;;
saving) say "recording 1 1200"; say "saving 1"; sleep 3; say "done 1 600 1280 720 1 2 0"; say finished;;
blocked) echo "library not loaded" >&2; exit 1;;
esac
'''


def demo(magic=b"HL2DEMO\0", seconds=100.0, ticks=12800):
    h = bytearray(1072)
    h[:8] = magic
    h[536:544] = b"de_dust2"
    struct.pack_into("<fi", h, 1056, seconds, ticks)
    return bytes(h)


class RenderTest(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.dir = os.path.realpath(self.tmp.name)
        self.write("ok.dem", demo())
        shutil.copy(os.path.join(ROOT, "build", "fake_game"), self.path("csgo_osx64"))
        self.program("csgo_osx64.sh", FAKE_GAME)
        self.program("pgrep", '#!/bin/bash\n[ "${@: -1}" = "$RUNNING" ]\n')

    def tearDown(self):
        self.tmp.cleanup()

    def program(self, name, text):
        self.write(name, text.encode())
        os.chmod(self.path(name), 0o755)

    def path(self, name):
        return os.path.join(self.dir, name)

    def read(self, name):
        with open(self.path(name), encoding="utf-8") as f:
            return f.read()

    def write(self, name, data):
        with open(self.path(name), "wb") as f:
            f.write(data)

    def clip(self, n=1, **changes):
        c = {"start": 1000, "end": 2280, "player": PLAYER, "output": f"clip{n}.mp4"}
        c.update(changes)
        return {k: v for k, v in c.items() if v is not None}

    def start(self, job, fake="ok", timeout="30", running="steam_osx", more=()):
        self.write("job.json", job if isinstance(job, bytes) else json.dumps(job).encode())
        env = dict(os.environ, HOME=self.dir, PATH=self.dir + ":" + os.environ["PATH"], RUNNING=running, GAME_DIR=self.dir,
                   FAKE=fake, FAKE_DIR=self.dir)
        return subprocess.Popen([FRAGFX, "render", self.path("job.json"), "--timeout", timeout, "--keep-display", *more], env=env,
                                stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)

    def render(self, job, *args, **kwargs):
        process = self.start(job, *args, **kwargs)
        out, err = process.communicate(timeout=60)
        return subprocess.CompletedProcess(process.args, process.returncode, out, err)

    def starts(self):
        return int(self.read("starts")) if os.path.exists(self.path("starts")) else 0

    def notes(self):
        return os.listdir(self.path("Library/Application Support/FragFX/recordings"))

    def result(self):
        return json.loads(self.read("job.json.result.json"))

    def test_invalid_jobs(self):
        self.write("cs2.dem", demo(b"PBDEMS2\0"))
        self.write("text.dem", b"hello")
        self.write("cut.dem", demo(ticks=0))
        self.write("old.mp4", b"x")
        self.write("fast.dem", demo(seconds=1e-9))
        os.symlink(self.dir, self.path("link"))
        cases = {
            "not valid JSON": b"{",
            "cannot read": {"demo": "none.dem", "clips": [self.clip()]},
            "CS2 demo": {"demo": "cs2.dem", "clips": [self.clip()]},
            "not a CS:GO demo": {"demo": "text.dem", "clips": [self.clip()]},
            "damaged": {"demo": "cut.dem", "clips": [self.clip()]},
            "at least one clip": {"demo": "ok.dem", "clips": []},
            "clip 2: end must be after start": {"demo": "ok.dem", "clips": [self.clip(), self.clip(2, end=1000)]},
            "clip 1: end must be a whole number": {"demo": "ok.dem", "clips": [self.clip(end=12801)]},
            "clip 1: start must be a whole number from 257": {"demo": "ok.dem", "clips": [self.clip(start=5)]},
            "SteamID64": {"demo": "ok.dem", "clips": [self.clip(player="nickname")]},
            "old.mp4 already exists": {"demo": "ok.dem", "clips": [self.clip(output="old.mp4")]},
            "Clip1.mp4 is used twice": {"demo": "ok.dem", "clips": [self.clip(), self.clip(output="Clip1.mp4")]},
            "link/clip1.mp4 is used twice": {"demo": "ok.dem", "clips": [self.clip(), self.clip(output="link/clip1.mp4")]},
            "cannot write to folder " + self.path("ok.dem"): {"demo": "ok.dem", "clips": [self.clip(output="ok.dem/a.mp4")]},
            "must not contain quotes": {"demo": "ok.dem", "clips": [self.clip(output='my "best"/a.mp4')]},
            "no usable length": {"demo": "fast.dem", "clips": [self.clip()]},
            "needs straight ones": "{\n  “demo”: “ok.dem”\n}".encode(),
            "Make Plain Text": b"{\\rtf1 demo}",
            "is used twice": {"demo": "ok.dem", "clips": [self.clip(), self.clip()]},
            "must end in .mov": {"demo": "ok.dem", "preset": "prores", "clips": [self.clip()]},
            "cannot write to folder": {"demo": "ok.dem", "clips": [self.clip(output="no/clip.mp4")]},
            "clip 1: hud must be one of": {"demo": "ok.dem", "clips": [self.clip(hud="some")]},
            "clip 1: slow must be a whole number from 1 to 10": {"demo": "ok.dem", "clips": [self.clip(slow=0.5)]},
            "clip 2: slow is too much for 300 fps": {"demo": "ok.dem", "fps": 300, "clips": [self.clip(slow=6), self.clip(2, slow=7)]},
            "clip 1: needs either player or camera": {"demo": "ok.dem", "clips": [self.clip(player=None)]},
            "clip 2: needs either player or camera": {"demo": "ok.dem", "clips": [self.clip(), self.clip(2, camera=GOOD_PATH)]},
            "clip 1: camera: cannot read": {"demo": "ok.dem", "clips": [self.clip(player=None, camera="none.json")]},
            "clip 1: camera is missing": {"demo": "ok.dem", "clips": [self.clip(player=None, camera=5)]},
            "clip 1: killfeed_player must be a SteamID64": {"demo": "ok.dem", "clips": [self.clip(killfeed_player="me")]},
            "clip 1: killfeed_keep must be true or false": {"demo": "ok.dem", "clips": [self.clip(killfeed_keep="yes")]},
            "clip 2: settings that begin with killfeed_ need a hud": {"demo": "ok.dem", "clips": [self.clip(), self.clip(2, hud="none", killfeed_player=PLAYER)]},
            "clip 1: settings that begin with killfeed_ need a hud": {"demo": "ok.dem", "clips": [self.clip(hud="none", killfeed_rules=[{"show": False}])]},
            "clip 2: killfeed_rules, number 2: unknown option 'wepon'": {"demo": "ok.dem", "clips": [self.clip(), self.clip(2, killfeed_rules=[{"show": False}, {"wepon": "awp", "show": False}])]},
            "clip 1: killfeed_rules, number 1: a rule must say what to change": {"demo": "ok.dem", "clips": [self.clip(killfeed_rules=[{"weapon": "awp"}])]},
            "clip 1: killfeed_rules, number 1: killer must be a player": {"demo": "ok.dem", "clips": [self.clip(killfeed_rules=[{"killer": "me", "show": False}])]},
            "clip 1: killfeed_rules, number 1: show must be a text": {"demo": "ok.dem", "clips": [self.clip(killfeed_rules=[{"show": None}])]},
            "names and values must not contain quotes": {"demo": "ok.dem", "clips": [self.clip(killfeed_rules=[{"killer-name": 'a" show="no'}])]},
            "clip 1: killfeed_rules must be a list": {"demo": "ok.dem", "clips": [self.clip(killfeed_rules={"show": False})]},
            "clip 1: killfeed_rules, number 1: must be options": {"demo": "ok.dem", "clips": [self.clip(killfeed_rules=["show=no"])]},
            "clip 1: killfeed_mark must be a SteamID64": {"demo": "ok.dem", "clips": [self.clip(killfeed_mark="#3")]},
            "clip 1: killfeed_seconds must be a number from 0.1": {"demo": "ok.dem", "clips": [self.clip(killfeed_seconds=0)]},
            "clip 1: killfeed_own_seconds must be a number from 0.1": {"demo": "ok.dem", "clips": [self.clip(killfeed_own_seconds="5")]},
            "clip 1: killfeed_fakes, number 1: needs a tick between": {"demo": "ok.dem", "clips": [self.clip(killfeed_fakes=[{"tick": 5, "victim": "#3", "weapon": "awp"}])]},
            "clip 1: killfeed_fakes, number 1: a made-up kill needs victim": {"demo": "ok.dem", "clips": [self.clip(killfeed_fakes=[{"tick": 1500, "weapon": "awp"}])]},
            "clip 1: mute_sounds must be a list of names": {"demo": "ok.dem", "clips": [self.clip(mute_sounds=["*"])]},
            "clip 1: mute must be a list with any of: radio, announcer, music, voice (unknown sound: steps)": {"demo": "ok.dem", "clips": [self.clip(mute=["radio", "steps"])]},
            "clip 1: mute must be a list": {"demo": "ok.dem", "clips": [self.clip(mute="radio")]},
            "clip 1: game_settings must be names and values": {"demo": "ok.dem", "clips": [self.clip(game_settings=["fov"])]},
            "without quotes, semicolons": {"demo": "ok.dem", "clips": [self.clip(game_settings={"viewmodel_fov": "68; quit"})]},
            "\"fov;quit\" is not the name of a setting": {"demo": "ok.dem", "clips": [self.clip(game_settings={"fov;quit": 1})]},
            "host_framerate is set by FragFX itself": {"demo": "ok.dem", "clips": [self.clip(game_settings={"host_framerate": 30})]},
            "must be a number or a text in quotes": {"demo": "ok.dem", "clips": [self.clip(game_settings={"cl_showfps": True})]},
            "crf must be a whole number from 1 to 51": {"demo": "ok.dem", "crf": 0, "clips": [self.clip()]},
            "encoder_speed must be one of: ultrafast": {"demo": "ok.dem", "encoder_speed": "quick", "clips": [self.clip()]},
            "crf is only for the preset h264": {"demo": "ok.dem", "preset": "prores", "crf": 20, "clips": [self.clip(output="a.mov")]},
            "encoder_speed is only for the preset h264": {"demo": "ok.dem", "preset": "prores", "encoder_speed": "fast", "clips": [self.clip(output="a.mov")]},
            "preset must be the name of a format": {"demo": "ok.dem", "preset": 5, "clips": [self.clip()]},
            "preset: unknown format 'small'": {"demo": "ok.dem", "preset": ["h264", "small"], "clips": [self.clip()]},
            "formats must be a list": {"demo": "ok.dem", "formats": {"small": "-crf 26"}, "clips": [self.clip()]},
            "formats: the format small: ": {"demo": "ok.dem", "formats": [{"name": "small", "ending": "mp4", "options": "-c:v libx264 -passlogfile /tmp/x"}], "clips": [self.clip()]},
            "-x264-params": {"demo": "ok.dem", "formats": [{"name": "small", "ending": "mp4", "options": "-c:v libx264 -x264-params stats=x"}], "clips": [self.clip()]},
            "clip 1: the format h264 has no transparency": {"demo": "ok.dem", "layers": [{"kind": "players", "format": "h264"}], "clips": [self.clip()]},
            "blur must be \"off\", or numbers": {"demo": "ok.dem", "blur": 16, "clips": [self.clip()]},
            "clip 2: blur must be \"off\", or numbers": {"demo": "ok.dem", "clips": [self.clip(), self.clip(2, blur={"samples": "8"})]},
            "clip 1: blur: samples must be a whole number from 2 to 64": {"demo": "ok.dem", "clips": [self.clip(blur={"samples": 65})]},
            "samples are possible": {"demo": "ok.dem", "fps": 300, "clips": [self.clip(blur={"samples": 64})]},
            "clip 1: sound must be one of: video, file, both, off": {"demo": "ok.dem", "clips": [self.clip(sound="none")]},
            "output /": {"demo": "ok.dem", "preset": "png", "clips": [self.clip(output="clip1"), self.clip(output="Clip1.png")]},
            "unknown setting: colour": {"demo": "ok.dem", "colour": 1, "clips": [self.clip()]},
        }
        for message, job in cases.items():
            with self.subTest(message):
                began = time.monotonic()
                r = self.render(job)
                self.assertLess(time.monotonic() - began, 1)
                self.assertEqual(r.returncode, 2, r.stderr)
                self.assertIn(message, r.stderr)
        self.assertEqual(self.starts(), 0)

    def test_success(self):
        r = self.render({"demo": "ok.dem", "clips": [self.clip(1), self.clip(2, start=400)]})
        self.assertEqual((r.returncode, self.starts()), (0, 1), r.stdout + r.stderr)
        self.assertEqual([c["duration"] for c in self.result()["clips"]], [10.0, 10.0])
        plan = self.read("plan1")
        self.assertIn(f"clip 2 400 2280 39734272 full 1 {self.path('clip2.mp4')}\n", plan)

    def test_camera_and_hud(self):
        with open(GOOD_PATH, "rb") as f:
            self.write("my path.json", f.read())
        clips = [self.clip(1, player=None, camera="my path.json", hud="none"), self.clip(2, hud="killfeed")]
        r = self.render({"demo": "ok.dem", "clips": clips})
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
        lines = self.read("plan1").splitlines()
        self.assertEqual(lines[-3], f"clip 1 1000 2280 0 none 1 {self.path('clip1.mp4')}")
        self.assertEqual(lines[-1], f"clip 2 1000 2280 39734272 killfeed 1 {self.path('clip2.mp4')}")
        self.assertTrue(lines[-2].startswith("path "))
        self.assertEqual(json.loads(lines[-2][5:]), {"points": [
            {"tick": 59000, "position": [-1553.5, 2324.6, 61.4], "angles": [9.5, -14.5, 0], "fov": 90},
            {"tick": 59640, "position": [-1000, 2300, 100.123456789012], "angles": [0, 350, -12.25], "fov": 45}]})

    def test_settings_of_a_camera_path(self):
        with open(GOOD_PATH, encoding="utf-8") as f:
            path = json.load(f)
        path["points"][0]["tick"] = 59000.25
        path.update(smooth={"position": "line"}, hold=False, offset=-64)
        self.assertEqual(self.render({"demo": "ok.dem", "clips": [self.clip(player=None, camera=path)]}).returncode, 0)
        sent = json.loads(self.read("plan1").splitlines()[-1][5:])
        self.assertEqual((sent["points"][0]["tick"], sent["smooth"]["position"], sent["smooth"]["fov"], "hold" in sent, sent["offset"]),
                         (59000.25, "line", "curve", False, -64))

    def test_files_of_hlae_are_refused_with_advice(self):
        self.write("path.xml", b"<?xml version='1.0'?>\n<campath><points/></campath>")
        r = self.render({"demo": "ok.dem", "clips": [self.clip(player=None, camera="path.xml")]})
        self.assertEqual((r.returncode, self.starts()), (2, 0))
        self.assertIn("this is a path of HLAE; open it in Studio", r.stderr)

    def test_clean_clip(self):
        clean = self.clip(1, hud="crosshair", killfeed_player="76561198000000001", killfeed_keep=True, mute=["music", "radio"],
                          game_settings={"viewmodel_fov": 68, "cl_crosshairsize": "2.5"})
        r = self.render({"demo": "ok.dem", "crf": 20, "encoder_speed": "medium", "clips": [clean, self.clip(2)]})
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
        plan = self.read("plan1")
        self.assertIn("\ncrf 20\nspeed medium\n", plan)
        self.assertTrue(plan.endswith(f"clip 1 1000 2280 39734272 crosshair 1 {self.path('clip1.mp4')}\n"
                                      "killfeed 76561198000000001 1\nmute radio music\nset cl_crosshairsize 2.5\nset viewmodel_fov 68\n"
                                      f"clip 2 1000 2280 39734272 full 1 {self.path('clip2.mp4')}\n"), plan)

    def test_changed_kills_and_single_sounds(self):
        clip = self.clip(1, killfeed_mark="76561198000000001", killfeed_own_seconds=9.5,
                         killfeed_rules=[{"weapon": "knife*", "show": False}, {"killer-name": "Der Größte"}],
                         killfeed_fakes=[{"tick": 2000, "victim": "#4", "weapon": "awp"}, {"tick": 1500, "victim": "#3", "weapon": "ak47", "headshot": True}],
                         mute_sounds=["weapons/ak47", "a b"])
        r = self.render({"demo": "ok.dem", "clips": [clip, self.clip(2)]})
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
        plan = self.read("plan1")
        self.assertTrue(plan.endswith(f"clip 1 1000 2280 39734272 full 1 {self.path('clip1.mp4')}\n"
                                      "mark 76561198000000001\nseconds 0 9.5\n"
                                      'rule show="no" weapon="knife*"\nrule killer-name="Der Größte"\n'
                                      'fake 1500 headshot="yes" victim="#3" weapon="ak47"\nfake 2000 victim="#4" weapon="awp"\n'
                                      "mutename weapons/ak47\nmutename a b\n"
                                      f"clip 2 1000 2280 39734272 full 1 {self.path('clip2.mp4')}\n"), plan)

    def test_old_jobs_give_the_same_plan(self):
        self.assertEqual(self.render({"demo": "ok.dem", "clips": [self.clip()]}).returncode, 0)
        self.assertEqual(self.read("plan1"), f"demo {self.path('ok.dem')}\nfps 60\npreset h264\ntickrate 128.0000\n"
                                             f"clip 1 1000 2280 39734272 full 1 {self.path('clip1.mp4')}\n")

    def test_formats_blur_and_sound(self):
        small = {"name": "small", "ending": "mp4", "options": "-vcodec libx264 -crf 26"}
        clips = [self.clip(1, output="clip1.mov"), self.clip(2, output="clip2.mov", blur={"samples": 32, "shutter": 90, "trail": 10}, sound="off")]
        r = self.render({"demo": "ok.dem", "preset": ["prores", "small"], "formats": [small], "blur": {"samples": 8}, "sound": "both",
                         "layers": [{"kind": "players", "format": "png"}], "clips": clips})
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
        plan = self.read("plan1")
        self.assertIn("\npreset prores,small\ntickrate 128.0000\nformat small mp4 -c:v libx264 -crf 26\n", plan)
        lines = plan.splitlines()
        self.assertEqual([lines[6], lines[7], lines[10]], ["blur 8 180 0", "sound both", "blur 32 90 10"])
        self.assertEqual(lines[11], "sound off")
        first, second = self.result()["clips"]
        self.assertEqual(first["files"], [self.path(name) for name in ["clip1.mov", "clip1 small.mp4", "clip1 players", "clip1.wav"]])
        self.assertEqual(first["layers"], [{"name": "players", "file": self.path("clip1 players")}])
        self.assertEqual(second["files"], [self.path(name) for name in ["clip2.mov", "clip2 small.mp4", "clip2 players"]])

    def test_layers(self):
        far = {"kind": "depth", "name": "far away", "far": 5000, "as": "exr", "weapon": False}
        clips = [self.clip(1), self.clip(2, layers=["world", far]), self.clip(3, layers=[])]
        r = self.render({"demo": "ok.dem", "layers": ["players"], "clips": clips})
        self.assertEqual((r.returncode, self.starts()), (0, 1), r.stdout + r.stderr)
        lines = [line for line in self.read("plan1").splitlines() if line.startswith(("clip", "layer"))]
        self.assertEqual([line.split()[0] for line in lines], ["clip", "layer", "clip", "layer", "layer", "clip"])
        self.assertEqual([lines[1], lines[3], lines[4]], ["layer players", "layer world", 'layer depth as="exr" far="5000" name="far away" weapon="off"'])
        first, second, third = self.result()["clips"]
        self.assertEqual(first["layers"], [{"name": "players", "file": self.path("clip1 players.mov")}])
        self.assertEqual([layer["file"] for layer in second["layers"]], [self.path("clip2 world.mp4"), self.path("clip2 far away")])
        self.assertNotIn("layers", third)
        self.assertIn("clip 2: " + self.path("clip2.mp4") + " (10.0 s) and 2 more files", r.stdout)

    def test_looks_of_layers(self):
        rules = [{"player": "clip", "tint": "#ff8000"}, {"part": "figures", "look": "cover"}]
        layers = [{"kind": "players", "rules": rules}, {"kind": "clean", "blur": True, "variables": {"mat_postprocess_enable": 0}}]
        other = "76561198000000001"
        job = {"demo": "ok.dem", "layers": layers, "clips": [self.clip(1), self.clip(2, player=other)]}
        r = self.render(job)
        self.assertEqual((r.returncode, self.starts()), (0, 1), r.stdout + r.stderr)
        lines = [line for line in self.read("plan1").splitlines() if line.startswith("layer")]
        self.assertEqual([lines[0], lines[2]], [f'layer players [player="{player}" tint="#ff8000"] [look="cover" part="figures"]' for player in (PLAYER, other)])
        self.assertEqual(lines[1], 'layer clean blur="on" variables="mat_postprocess_enable=0"')

    def test_wrong_looks_of_layers(self):
        camera = {key: value for key, value in self.clip(camera=GOOD_PATH).items() if key != "player"}
        for clip, problem in [(self.clip(layers=[{"kind": "clean", "rules": [{"part": "wall"}]}]), "clip 1: layers, number 1: rule 1: part must be one of"),
                              (self.clip(layers=[{"kind": "clean", "variables": {"sv_cheats": 1}}]), "'sv_cheats' is not a variable of the picture"),
                              (camera | {"layers": [{"kind": "players", "rules": [{"player": "clip", "look": "show"}]}]}, 'a rule for the player "clip" needs a clip with player')]:
            with self.subTest(problem):
                r = self.render({"demo": "ok.dem", "clips": [clip]})
                self.assertEqual((r.returncode, self.starts()), (2, 0))
                self.assertIn(problem, r.stderr)

    def test_wrong_layers(self):
        for layers, problem in [(["smoke"], "clip 1: layers, number 1: unknown kind of layer 'smoke'. There are: clean, world, players, hud"),
                                ("world", "clip 1: layers must be a list"), (["hud", "hud"], "number 2: there is already a layer 'hud'")]:
            with self.subTest(layers):
                r = self.render({"demo": "ok.dem", "clips": [self.clip(layers=layers)]})
                self.assertEqual((r.returncode, self.starts()), (2, 0))
                self.assertIn(problem, r.stderr)
        r = self.render({"demo": "ok.dem", "layers": ["sky"], "clips": [self.clip()]})
        self.assertTrue(r.returncode == 2 and "layers, number 1: unknown kind" in r.stderr, r.stderr)

    def test_files_of_layers_that_exist(self):
        job = {"demo": "ok.dem", "layers": ["hud", {"kind": "depth", "as": "exr"}], "clips": [self.clip()]}
        self.write("clip1 hud.mov", b"mine")
        r = self.render(job)
        self.assertEqual((r.returncode, self.starts()), (2, 0))
        self.assertIn(f"clip 1: output {self.path('clip1 hud.mov')} already exists", r.stderr)
        os.remove(self.path("clip1 hud.mov"))
        os.mkdir(self.path("clip1 depth"))
        self.assertIn(f"output {self.path('clip1 depth')} already exists", self.render(job).stderr)
        twice = [self.clip(1, layers=["world"]), self.clip(2, output="clip1 world.mp4")]
        self.assertIn(f"clip 2: output {self.path('clip1 world.mp4')} is used twice", self.render({"demo": "ok.dem", "clips": twice}).stderr)

    def test_nothing_of_a_clip_with_layers_stays_after_a_stop(self):
        job = {"demo": "ok.dem", "layers": ["hud", {"kind": "depth", "as": "exr"}], "clips": [self.clip(1), self.clip(2)]}
        process = self.start(job, "slow_layers", timeout="60")
        while process.stdout.readline() != "clip 1: finished\n":
            self.assertIsNone(process.poll())
        process.send_signal(signal.SIGTERM)
        process.communicate(timeout=10)
        self.assertEqual([name for name in os.listdir(self.dir) if name.startswith("clip2")], [])
        self.assertEqual(self.notes(), [])
        r = self.render(job)
        self.assertEqual((r.returncode, len(self.result()["clips"][1]["layers"])), (0, 2), r.stderr)

    def test_camera_path_inside_the_job(self):
        with open(GOOD_PATH, encoding="utf-8") as f:
            path = json.load(f)
        clips = [self.clip(1, player=None, camera=GOOD_PATH), self.clip(2, player=None, camera=path)]
        self.assertEqual(self.render({"demo": "ok.dem", "clips": clips}).returncode, 0)
        lines = self.read("plan1").splitlines()
        first, second = (i for i, line in enumerate(lines) if line.startswith("clip"))
        self.assertEqual(second - first, 2)
        self.assertEqual(lines[first + 1:second], lines[second + 1:])

    def test_mistake_in_a_path_inside_the_job(self):
        point = {"tick": 1, "position": [0, 0, 0], "angles": [0, 0, 0], "fov": 90}
        for points, problem in [([point], "at least two points"), ([point, {**point, "tick": 2, "fov": 300}], "point 2: fov must be")]:
            r = self.render({"demo": "ok.dem", "clips": [self.clip(player=None, camera={"points": points})]})
            self.assertEqual((r.returncode, self.starts()), (2, 0))
            self.assertIn("clip 1: camera: " + ("a path needs " if len(points) == 1 else ""), r.stderr)
            self.assertIn(problem, r.stderr)

    def test_slow_motion(self):
        r = self.render({"demo": "ok.dem", "clips": [self.clip(1, slow=5), self.clip(2)]})
        self.assertEqual((r.returncode, self.starts()), (0, 1), r.stdout + r.stderr)
        plan = self.read("plan1")
        self.assertIn(f"clip 1 1000 2280 39734272 full 5 {self.path('clip1.mp4')}\n", plan)
        self.assertIn(f"clip 2 1000 2280 39734272 full 1 {self.path('clip2.mp4')}\n", plan)

    def test_path_files(self):
        problems = {
            "bad_cut": "not valid JSON", "bad_one_point": "at least two points", "bad_order": "point 2: ticks must increase",
            "bad_fov": "point 2: fov must be from", "bad_no_fov": "point 2: fov is missing", "bad_list": "list named points",
            "bad_position": "point 1: position must be three numbers", "bad_tick": "point 1: tick must be a number",
            "bad_nan": "not valid JSON", "bad_bool": "fov must be", "bad_unknown": "unknown setting: zoom",
        }
        bad = {name[:-5] for name in os.listdir(PATHS) if name.startswith("bad")}
        self.assertEqual(bad, set(problems))
        for name, problem in problems.items():
            with self.subTest(name):
                camera = os.path.join(PATHS, name + ".json")
                r = self.render({"demo": "ok.dem", "clips": [self.clip(player=None, camera=camera)]})
                self.assertEqual((r.returncode, self.starts()), (2, 0))
                self.assertIn(f"clip 1: camera: {camera}: ", r.stderr)
                self.assertIn(problem, r.stderr)

    def test_size_warning(self):
        self.render({"demo": "ok.dem", "width": 1920, "height": 1080, "clips": [self.clip()]})
        self.assertIn("rendered at 1280x720", self.result()["clips"][0]["warning"])

    def test_failed_clip_is_not_retried(self):
        r = self.render({"demo": "ok.dem", "clips": [self.clip(1), self.clip(2)]}, "missing")
        self.assertEqual((r.returncode, self.starts()), (1, 1))
        self.assertEqual([c["status"] for c in self.result()["clips"]], ["failed", "finished"])
        self.assertIn("may be dead", self.result()["clips"][1]["warning"])

    def test_crash_keeps_finished_clips(self):
        r = self.render({"demo": "ok.dem", "clips": [self.clip(1), self.clip(2)]}, "crash_once")
        self.assertEqual((r.returncode, self.starts()), (0, 2), r.stdout)
        self.assertNotIn("clip 1 ", self.read("plan2"))

    def test_exit_during_startup_is_retried(self):
        r = self.render({"demo": "ok.dem", "clips": [self.clip()]}, "early_exit")
        self.assertEqual((r.returncode, self.starts()), (0, 2), r.stdout)
        self.assertIn("exit code 255", r.stdout)
        self.assertIn("loaded", self.read("job.json.game.log"))

    def test_second_crash_fails(self):
        r = self.render({"demo": "ok.dem", "clips": [self.clip()]}, "crash")
        self.assertEqual((r.returncode, self.starts()), (1, 2))
        self.assertIn("ended unexpectedly", self.result()["clips"][0]["error"])
        self.assertEqual([f for f in os.listdir(self.dir) if f.startswith("clip") or f.endswith(".WAV")], [])
        self.assertEqual(self.notes(), [])

    def test_reason_of_the_game_is_shown(self):
        r = self.render({"demo": "ok.dem", "clips": [self.clip()]}, "fatal")
        self.assertEqual((r.returncode, self.starts()), (1, 2))
        self.assertEqual(self.result()["clips"][0]["error"], "the game gave up: Failed to connect with Steam!")

    def test_stuck_game_is_stopped(self):
        r = self.render({"demo": "ok.dem", "clips": [self.clip()]}, "stuck", timeout="2")
        self.assertEqual((r.returncode, self.starts()), (1, 2))
        self.assertIn("no progress", self.result()["clips"][0]["error"])

    def test_saving_takes_longer_than_the_timeout(self):
        r = self.render({"demo": "ok.dem", "clips": [self.clip()]}, "saving", timeout="1")
        self.assertEqual((r.returncode, self.starts()), (0, 1), r.stdout)

    def test_log_that_cannot_be_written_does_not_matter(self):
        os.mkdir(self.path("job.json.game.log"))
        r = self.render({"demo": "ok.dem", "clips": [self.clip(1), self.clip(2)]}, "crash_once")
        self.assertEqual((r.returncode, self.starts()), (0, 2), r.stdout + r.stderr)

    def test_result_that_cannot_be_written(self):
        self.write("job.json", json.dumps({"demo": "ok.dem", "clips": [self.clip()]}).encode())
        r = subprocess.run([FRAGFX, "render", self.path("job.json"), "--check", "--result", "/nonexistent/r.json"],
                           capture_output=True, text=True, timeout=30)
        self.assertEqual(r.returncode, 2)
        self.assertIn("choose another file with --result", r.stderr)

    def test_effects(self):
        os.mkdir(self.path("fx"))
        self.write("fx/Black.fx", b"void V(uint i : SV_VertexID, out float4 p : SV_Position) { p = float4(i == 2 ? 3 : -1, i == 1 ? 3 : -1, 0, 1); }\n"
                                  b"float4 P(float4 p : SV_Position) : SV_Target { return 0; }\n"
                                  b"technique Black { pass { VertexShader = V; PixelShader = P; } }\n")
        self.write("film.ini", b"Techniques=Black@Black.fx,Gone@Gone.fx\n")
        film = {"kind": "clean", "effects": "film.ini", "effect_folders": ["fx"], "effect_changes": ["Black@Black.fx on"]}
        job = {"demo": "ok.dem", "clips": [self.clip(layers=[film])]}
        told = "clip 1: layers, number 1: the effect Gone is left out: it needs the file Gone.fx"
        r = self.render(job, more=["--check"])
        self.assertEqual((r.returncode, self.starts()), (0, 0))
        self.assertIn(told, r.stderr)
        r = self.render(job)
        self.assertEqual((r.returncode, self.starts()), (0, 1))
        self.assertEqual(r.stderr.count(told + ", which"), 1, r.stderr)
        self.assertIn(told, self.result()["clips"][0]["warning"])
        line = next(l for l in self.read("plan1").splitlines() if l.startswith("layer clean"))
        for part in [f'effects="{self.path("film.ini")}"', f'folder="{self.path("fx")}"', 'change="Black@Black.fx on"']:
            self.assertIn(part, line)
        film["effects"] = "gone.ini"
        job["clips"] = [self.clip(2, layers=[film])]
        r = self.render(job)
        self.assertEqual((r.returncode, self.starts()), (2, 1))
        self.assertIn("Invalid job: clip 1: layers, number 1: ", r.stderr)
        self.assertIn(self.path("gone.ini"), r.stderr)

    def test_nobody_reads_the_output(self):
        process = self.start({"demo": "ok.dem", "clips": [self.clip()]})
        process.stdout.close()
        process.stderr.close()
        self.assertEqual(process.wait(timeout=30), 0)
        self.assertEqual(self.result()["status"], "finished")

    def test_game_that_runs_already(self):
        self.write("job.json.result.json", b"{}")
        self.program("pgrep", "#!/bin/bash\n")
        r = self.render({"demo": "ok.dem", "clips": [self.clip()]})
        self.assertEqual((r.returncode, self.starts(), self.result()), (1, 0, {}))
        self.assertIn("already running", r.stderr)

    def test_steam_is_closed(self):
        r = self.render({"demo": "ok.dem", "clips": [self.clip()]}, running="")
        self.assertEqual((r.returncode, self.starts()), (1, 0))
        self.assertIn("Start Steam", self.result()["clips"][0]["error"])

    def test_library_does_not_load(self):
        r = self.render({"demo": "ok.dem", "clips": [self.clip()]}, "blocked")
        self.assertEqual((r.returncode, self.starts()), (1, 1))
        self.assertIn("did not start: library not loaded", self.result()["clips"][0]["error"])

    def test_interruption(self):
        process = self.start({"demo": "ok.dem", "clips": [self.clip(1), self.clip(2)]}, "slow", timeout="60")
        self.assertEqual([process.stdout.readline(), process.stdout.readline()][1], "clip 1: finished\n")
        game = int(self.read("pid"))
        process.send_signal(signal.SIGTERM)
        process.communicate(timeout=10)
        self.assertEqual((process.returncode, self.starts()), (1, 1))
        self.assertRaises(ProcessLookupError, os.kill, game, 0)
        self.assertFalse(os.path.exists(self.path("clip2.mp4.part-video")))
        self.assertEqual(self.notes(), [])
        self.assertEqual([c.get("error") for c in self.result()["clips"]], [None, "cancelled"])


if __name__ == "__main__":
    sys.exit(unittest.main())

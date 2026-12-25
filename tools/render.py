"""Renders the clips of a job file: checks it, runs the game, watches it and reports the result.

Exit codes: 0 all clips finished, 1 at least one clip failed, 2 invalid job (the game was not started).
"""
import argparse
import json
import math
import os
import shutil
import signal
import struct
import subprocess
import sys
import tempfile
import time

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
STEAM_ID_BASE = 76561197960265728  # SteamID64 of account 0
PRESETS = {"h264": ".mp4", "prores": ".mov"}
HUD_CHOICES = ("full", "killfeed", "none")
LOADED = "[afx-mac]"  # printed as soon as the game process has loaded the tool
PREROLL_SECONDS = 2  # the game needs this much of the demo before a clip


class JobError(Exception):
    pass


def read_demo_header(path):
    try:
        with open(path, "rb") as f:
            data = f.read(1072)
    except OSError as e:
        raise JobError(f"demo: cannot read {path}: {e.strerror}")
    if data[:7] == b"PBDEMS2":
        raise JobError(f"demo: {path} is a CS2 demo; only CS:GO demos can be rendered")
    if data[:7] != b"HL2DEMO" or len(data) < 1072:
        raise JobError(f"demo: {path} is not a CS:GO demo")
    seconds, ticks = struct.unpack_from("<fi", data, 1056)
    if not (0 < seconds < 1e6) or ticks <= 0:
        raise JobError(f"demo: {path} is damaged or incomplete: its header has no length")
    return {"map": data[536:796].split(b"\0")[0].decode("utf-8", "replace"), "ticks": ticks, "tickrate": ticks / seconds}


def integer(obj, key, where, low, high, default=None):
    value = obj.get(key, default)
    if isinstance(value, bool) or not isinstance(value, int) or not low <= value <= high:
        raise JobError(f"{where}{key} must be a whole number from {low} to {high}")
    return value


def path_value(obj, key, where, base):
    value = obj.get(key)
    if not isinstance(value, str) or not value:
        raise JobError(f"{where}{key} is missing")
    if any(c in value for c in '"\n\r'):
        raise JobError(f"{where}{key} must not contain quotes or line breaks")
    return os.path.normpath(os.path.join(base, os.path.expanduser(value)))


def load_path(path):
    """Reads a camera path with the same rules as campath.cpp in the game. Returns (tick, seven numbers) per point."""
    try:
        with open(path, encoding="utf-8") as f:
            raw = json.load(f)
    except OSError as e:
        raise JobError(f"cannot read {path}: {e.strerror}")
    except ValueError as e:
        raise JobError(f"{path} is not valid JSON: {e}")
    if not isinstance(raw, dict) or set(raw) != {"points"} or not isinstance(raw["points"], list):
        raise JobError(f"{path} must be a JSON object with a list named points")

    def is_number(v):
        return isinstance(v, (int, float)) and not isinstance(v, bool) and math.isfinite(v)

    points = []
    for number, point in enumerate(raw["points"], 1):
        where = f"{path}: point {number}: "
        if not isinstance(point, dict):
            raise JobError(where + "must be a JSON object")
        keys = ("tick", "position", "angles", "fov")
        for key in keys:
            if key not in point:
                raise JobError(f"{where}{key} is missing")
        unknown = set(point) - set(keys)
        if unknown:
            raise JobError(f"{where}unknown setting: {', '.join(sorted(unknown))}")
        tick, fov = point["tick"], point["fov"]
        if not is_number(tick) or tick != int(tick) or not 0 <= tick <= 1e9:
            raise JobError(where + "tick must be a whole number and not negative")
        if points and tick <= points[-1][0]:
            raise JobError(where + "ticks must increase from point to point")
        for key, limit, problem in (("position", 65536, "is outside the map"), ("angles", 360, "must be from -360 to 360")):
            if not isinstance(point[key], list) or len(point[key]) != 3 or not all(map(is_number, point[key])):
                raise JobError(f"{where}{key} must be three numbers")
            if any(abs(v) > limit for v in point[key]):
                raise JobError(f"{where}{key} {problem}")
        if not is_number(fov) or not 1 <= fov <= 170:
            raise JobError(where + "fov must be from 1 to 170")
        points.append((int(tick), [float(v) for v in (*point["position"], *point["angles"], fov)]))
    if len(points) < 2:
        raise JobError(f"{path}: a path needs at least two points")
    return points


def load_job(path):
    try:
        with open(path, encoding="utf-8") as f:
            raw = json.load(f)
    except OSError as e:
        raise JobError(f"cannot read {path}: {e.strerror}")
    except ValueError as e:
        raise JobError(f"{path} is not valid JSON: {e}")
    if not isinstance(raw, dict):
        raise JobError("the job must be a JSON object")
    base = os.path.dirname(os.path.abspath(path))
    unknown = set(raw) - {"demo", "width", "height", "fps", "preset", "clips"}
    if unknown:
        raise JobError(f"unknown setting: {', '.join(sorted(unknown))}")

    preset = raw.get("preset", "h264")
    if preset not in PRESETS:
        raise JobError(f"preset must be one of: {', '.join(PRESETS)}")
    job = {
        "demo": path_value(raw, "demo", "", base),
        "width": integer(raw, "width", "", 640, 7680, 1280),
        "height": integer(raw, "height", "", 480, 4320, 720),
        "fps": integer(raw, "fps", "", 24, 2000, 60),
        "preset": preset,
        "clips": [],
    }
    job.update(read_demo_header(job["demo"]))
    if not isinstance(raw.get("clips"), list) or not raw["clips"]:
        raise JobError("clips must be a list with at least one clip")

    earliest = int(PREROLL_SECONDS * job["tickrate"]) + 1
    outputs = set()
    for number, clip in enumerate(raw["clips"], 1):
        where = f"clip {number}: "
        if not isinstance(clip, dict):
            raise JobError(where + "must be a JSON object")
        unknown = set(clip) - {"start", "end", "player", "camera", "hud", "output"}
        if unknown:
            raise JobError(f"{where}unknown setting: {', '.join(sorted(unknown))}")
        start = integer(clip, "start", where, earliest, job["ticks"])
        end = integer(clip, "end", where, 1, job["ticks"])
        if end <= start:
            raise JobError(f"{where}end must be after start")
        player, points = clip.get("player"), None
        if ("player" in clip) == ("camera" in clip):
            raise JobError(f"{where}needs either player or camera")
        if "camera" in clip:
            try:
                points = load_path(path_value(clip, "camera", "", base))
            except JobError as e:
                raise JobError(where + ("" if str(e).startswith("camera") else "camera: ") + str(e))
        elif not isinstance(player, str) or not player.isdigit() or not 0 < int(player) - STEAM_ID_BASE < 2**32:
            raise JobError(f"{where}player must be a SteamID64 in quotes, like \"76561198000000000\"")
        hud = clip.get("hud", "full")
        if hud not in HUD_CHOICES:
            raise JobError(f"{where}hud must be one of: {', '.join(HUD_CHOICES)}")
        output = path_value(clip, "output", where, base)
        if not output.endswith(PRESETS[preset]):
            raise JobError(f"{where}output must end in {PRESETS[preset]} for preset {preset}")
        if os.path.exists(output):
            raise JobError(f"{where}output {output} already exists")
        if output in outputs:
            raise JobError(f"{where}output {output} is used twice")
        if not os.access(os.path.dirname(output), os.W_OK):
            raise JobError(f"{where}cannot write to folder {os.path.dirname(output)}")
        outputs.add(output)
        job["clips"].append({"number": number, "start": start, "end": end, "player": player, "points": points,
                             "hud": hud, "output": output})
    return job


def write_plan(job, clips, path):
    """The line-based form read by the job player in the game (src/core/jobs.cpp)."""
    with open(path, "w", encoding="utf-8") as f:
        f.write(f"demo {job['demo']}\nfps {job['fps']}\npreset {job['preset']}\ntickrate {job['tickrate']:.4f}\n")
        for c in clips:
            account = int(c["player"]) - STEAM_ID_BASE if c["player"] else 0
            f.write(f"clip {c['number']} {c['start']} {c['end']} {account} {c['hud']} {c['output']}\n")
            for tick, values in c["points"] or ():
                f.write(f"point {tick} {' '.join(map(repr, values))}\n")


def parse_status(lines, results):
    """Adds finished and failed clips to results. Returns True once the job player is done."""
    finished = False
    for line in lines:
        kind, _, rest = line.partition(" ")
        if kind == "done":
            n, frames, width, height, first, last, other = map(int, rest.split())
            results[n] = {"status": "finished", "frames": frames, "width": width, "height": height,
                          "first_tick": first, "last_tick": last, "other_view": bool(other)}
        elif kind == "failed":
            n, _, message = rest.partition(" ")
            results[int(n)] = {"status": "failed", "error": message}
        elif kind == "finished":
            finished = True
    return finished


def stop(process):
    if process.poll() is None:
        process.terminate()
        try:
            process.wait(5)
        except subprocess.TimeoutExpired:
            process.kill()
            process.wait()


def run_game(job, clips, workdir, timeout, results):
    """Runs the game once. Returns None, or why it ended before all clips were handled."""
    plan, status, log = (os.path.join(workdir, n) for n in ("plan", "status", "game.log"))
    write_plan(job, clips, plan)
    open(status, "w").close()
    env = dict(os.environ, AFX_JOB=plan, AFX_JOB_STATUS=status)
    launcher = os.environ.get("AFX_LAUNCHER", os.path.join(ROOT, "launch.sh"))
    command = [launcher, "-novid", "-windowed", "-w", str(job["width"]), "-h", str(job["height"])]
    with open(log, "wb") as out:
        process = subprocess.Popen(command, stdin=subprocess.DEVNULL, stdout=out, stderr=out, env=env)
    try:
        size, changed, seen = 0, time.monotonic(), set()
        while True:
            ended = process.poll() is not None
            with open(status, encoding="utf-8", errors="replace") as f:
                text = f.read()
            if len(text) != size:
                size, changed = len(text), time.monotonic()
            finished = parse_status(text[:text.rfind("\n") + 1].splitlines(), results)
            for n in sorted(set(results) - seen):
                seen.add(n)
                if n in {c["number"] for c in clips}:
                    print(f"clip {n}: {results[n]['status']}", flush=True)
            if finished:
                try:
                    process.wait(20)
                except subprocess.TimeoutExpired:
                    pass
                return None
            if ended:
                with open(log, encoding="utf-8", errors="replace") as f:
                    output = f.read()
                if LOADED not in output:  # launch.sh refused
                    lines = output.split("\n") if output.strip() else ["no output"]
                    return "the game did not start: " + [line for line in lines if line.strip()][-1].strip()
                return f"the game ended unexpectedly (exit code {process.returncode})"
            if time.monotonic() - changed > timeout:
                return f"the game made no progress for {timeout:g} seconds"
            time.sleep(0.25)
    finally:
        stop(process)
        remove_leftovers(clips, process.pid)


def remove_leftovers(clips, pid):
    """A crashed game cannot remove its own temporary files."""
    game = os.environ.get("GAME_DIR") or os.path.expanduser(
        "~/Library/Application Support/Steam/steamapps/common/csgo legacy")
    paths = [os.path.join(game, "csgo", f"afx_rec_{pid}.WAV")]
    paths += [c["output"] + s for c in clips for s in (".part", ".part-video", ".part-sound", ".part-log")]
    for p in paths:
        try:
            os.unlink(p)
        except FileNotFoundError:
            pass


def main():
    parser = argparse.ArgumentParser(prog="render.sh", description="Renders clips from a CS:GO demo.")
    parser.add_argument("job", help="job file (JSON)")
    parser.add_argument("--result", help="result file (default: <job>.result.json)")
    parser.add_argument("--timeout", type=float, default=120, help="seconds without progress before giving up")
    parser.add_argument("--check", action="store_true", help="only check the job file")
    args = parser.parse_args()
    signal.signal(signal.SIGTERM, lambda *_: sys.exit(1))  # run the cleanup in run_game()

    try:
        job = load_job(args.job)
        own = os.environ.get("AFX_FFMPEG")
        if not (os.access(own, os.X_OK) if own else shutil.which("ffmpeg", path=os.environ.get("PATH", "") +
                                                                ":/opt/homebrew/bin:/usr/local/bin:/usr/bin")):
            raise JobError("ffmpeg not found: install it or set AFX_FFMPEG to its path")
    except JobError as e:
        print(f"Invalid job: {e}", file=sys.stderr)
        return 2
    print(f"{job['map']}, {job['ticks']} ticks, {job['tickrate']:.0f} per second, {len(job['clips'])} clip(s)", flush=True)
    if args.check:
        return 0

    results, problem = {}, None
    workdir = tempfile.mkdtemp(prefix="afx-job-")
    try:
        for attempt in (1, 2):
            pending = [c for c in job["clips"] if c["number"] not in results]
            if not pending:
                break
            problem = run_game(job, pending, workdir, args.timeout, results)
            if problem:
                shutil.copy(os.path.join(workdir, "game.log"), args.job + ".game.log")
                print(problem + ("; trying the unfinished clips again" if attempt == 1 else ""), flush=True)
                if "did not start" in problem:
                    break  # trying again cannot help: Steam is closed, the game is missing or already running
    finally:
        shutil.rmtree(workdir, ignore_errors=True)

    report = []
    for c in job["clips"]:
        r = results.get(c["number"], {"status": "failed", "error": problem or "not rendered"})
        entry = {"clip": c["number"], "output": c["output"], **r}
        if r["status"] == "finished":
            entry["duration"] = round(r["frames"] / job["fps"], 3)
            warnings = []
            if entry.pop("other_view"):
                warnings.append("the watched player's body may be missing at the start" if c["points"] else
                                "the player's view was not available at the start; they may be dead")
            if (r["width"], r["height"]) != (job["width"], job["height"]):
                warnings.append(f"requested {job['width']}x{job['height']}, "
                                f"but the game rendered at {r['width']}x{r['height']}")
            if warnings:
                entry["warning"] = "; ".join(warnings)
        report.append(entry)
        print(f"clip {c['number']}: " + (f"{c['output']} ({entry['duration']} s)" if "duration" in entry else r["error"])
              + (f" [warning: {entry['warning']}]" if "warning" in entry else ""))
    ok = all(e["status"] == "finished" for e in report)
    with open(args.result or args.job + ".result.json", "w", encoding="utf-8") as f:
        json.dump({"status": "finished" if ok else "failed", "demo": job["demo"], "clips": report}, f, indent=2,
                  ensure_ascii=False)
        f.write("\n")
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())

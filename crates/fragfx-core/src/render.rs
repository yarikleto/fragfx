//! Renders the clips of a job: runs the game, watches it, tries again after a crash and reports the result.
use crate::campath;
use crate::display;
use crate::game;
use crate::job::{Clip, Job, View, steam_id};
use crate::killrules;
use crate::layers::{self, LayerFile};
use crate::leftovers;
use crate::settings;
use crate::setup::{CONTROL, Setup};
use serde::Serialize;
use std::collections::BTreeMap;
use std::fmt::Write as _;
use std::fs::{self, File};
use std::io;
use std::path::{Path, PathBuf};
use std::process::{Child, ExitStatus, Stdio};
use std::sync::atomic::{AtomicBool, Ordering};
use std::thread::sleep;
use std::time::{Duration, Instant};

/// Printed as soon as the game process has loaded the library.
const LOADED: &str = "[FragFX]";
/// Putting a long video together takes the game a while, and it reports nothing meanwhile.
const SAVING: Duration = Duration::from_secs(30 * 60);

#[derive(Serialize, Clone, Copy, PartialEq, Debug)]
#[serde(rename_all = "lowercase")]
pub enum Status {
    Finished,
    Failed,
}

pub enum Event<'a> {
    /// The share of this clip that is recorded, from 0 to 1.
    Progress { number: usize, share: f64 },
    /// The game is done with this clip. `error`: why it has no video.
    Clip { number: usize, error: Option<&'a str> },
    /// The game stopped before all clips were handled. `again`: the unfinished clips are tried once more.
    Problem { text: &'a str, again: bool },
    /// What became of a recording that an earlier game did not complete.
    Interrupted { text: &'a str },
    /// The display has this size, in points, until the job is done.
    Display { width: i64, height: i64 },
}

/// The result file.
#[derive(Serialize)]
pub struct Report {
    pub status: Status,
    pub demo: PathBuf,
    pub clips: Vec<ClipReport>,
}

#[derive(Serialize)]
pub struct ClipReport {
    pub clip: usize,
    pub output: PathBuf,
    pub status: Status,
    #[serde(flatten)]
    pub video: Option<Video>,
    #[serde(skip_serializing_if = "Vec::is_empty")]
    pub layers: Vec<LayerFile>,
    #[serde(skip_serializing_if = "Option::is_none")]
    pub error: Option<String>,
    #[serde(skip_serializing_if = "Option::is_none")]
    pub warning: Option<String>,
}

#[derive(Serialize)]
pub struct Video {
    pub frames: i64,
    pub width: i64,
    pub height: i64,
    pub first_tick: i64,
    pub last_tick: i64,
    /// In seconds.
    pub duration: f64,
}

/// What the game reported about a clip.
enum Outcome {
    Done { numbers: [i64; 5], other_view: bool },
    Failed(String),
}

type Outcomes = BTreeMap<usize, Outcome>;

/// Why the game ended before all clips were handled.
enum Stopped {
    /// It did not start, or was cancelled. Trying again cannot help.
    ForGood(String),
    Unexpectedly(String),
}

pub struct Options<'a> {
    /// How long to wait without progress before giving up.
    pub timeout: Duration,
    /// Keeps the output of a game that failed.
    pub game_log: &'a Path,
    /// Set this to stop: the game is closed and the unfinished clips are reported as cancelled.
    pub cancelled: &'a AtomicBool,
    /// Never changes the resolution of the display, even if the window of the game does not fit.
    pub keep_display: bool,
}

/// Fails only if the temporary files cannot be written. Problems with clips and the game are in the report.
pub fn render(setup: &Setup, job: &Job, options: &Options, on_event: &mut dyn FnMut(Event)) -> io::Result<Report> {
    let mut outcomes = Outcomes::new();
    let mut problem = None;
    let mut display = None;
    clean_up(on_event);
    for attempt in 1..=2 {
        let pending: Vec<&Clip> = job.clips.iter().filter(|c| !outcomes.contains_key(&c.number)).collect();
        if pending.is_empty() {
            break;
        }
        let run = Run { setup, job, clips: &pending, options };
        let (text, again) = match run.start(&mut outcomes, &mut display, on_event)? {
            None => continue,
            Some(Stopped::ForGood(text)) => (text, false),
            Some(Stopped::Unexpectedly(text)) => (text, attempt == 1),
        };
        on_event(Event::Problem { text: &text, again });
        problem = Some(text);
        if !again {
            break;
        }
    }
    let problem = problem.as_deref().unwrap_or("not rendered");
    let clips: Vec<_> = job.clips.iter().map(|c| report(job, c, outcomes.remove(&c.number), problem)).collect();
    let ok = clips.iter().all(|c| c.status == Status::Finished);
    Ok(Report { status: if ok { Status::Finished } else { Status::Failed }, demo: job.demo.path.clone(), clips })
}

fn clean_up(on_event: &mut dyn FnMut(Event)) {
    leftovers::clean_up(&settings::folder()).iter().for_each(|text| on_event(Event::Interrupted { text }));
}

fn report(job: &Job, clip: &Clip, outcome: Option<Outcome>, problem: &str) -> ClipReport {
    let (numbers, other_view) = match outcome {
        Some(Outcome::Done { numbers, other_view }) => (numbers, other_view),
        other => {
            let error = if let Some(Outcome::Failed(error)) = other { error } else { problem.into() };
            let (clip, output) = (clip.number, clip.output.clone());
            let (status, layers) = (Status::Failed, Vec::new());
            return ClipReport { clip, output, status, video: None, layers, error: Some(error), warning: None };
        }
    };
    let [frames, width, height, first_tick, last_tick] = numbers;
    let mut warnings = Vec::new();
    if other_view {
        warnings.push(match clip.view {
            View::Path(_) => "the watched player's body may be missing at the start".to_string(),
            View::Player(_) => "the player's view was not available at the start; they may be dead".to_string(),
        });
    }
    if (width, height) != (job.width, job.height) {
        let (w, h) = (job.width, job.height);
        warnings.push(format!("requested {w}x{h}, but the game rendered at {width}x{height}"));
    }
    let duration = (frames as f64 / job.fps as f64 * 1000.0).round() / 1000.0;
    ClipReport {
        clip: clip.number,
        output: clip.output.clone(),
        status: Status::Finished,
        video: Some(Video { frames, width, height, first_tick, last_tick, duration }),
        layers: clip.layers(),
        error: None,
        warning: (!warnings.is_empty()).then(|| warnings.join("; ")),
    }
}

struct Running(Child);

impl Drop for Running {
    fn drop(&mut self) {
        game::stop(&mut self.0);
    }
}

/// One start of the game.
struct Run<'a> {
    setup: &'a Setup,
    job: &'a Job,
    clips: &'a [&'a Clip],
    options: &'a Options<'a>,
}

impl Run<'_> {
    fn start(
        &self,
        outcomes: &mut Outcomes,
        display: &mut Option<display::Changed>,
        on_event: &mut dyn FnMut(Event),
    ) -> io::Result<Option<Stopped>> {
        let demo = &self.job.demo.path;
        if !demo.is_file() {
            // The game would wait for it until the timeout.
            return Ok(Some(Stopped::ForGood(format!("the demo {} is no longer there", demo.display()))));
        }
        let folder = tempfile::Builder::new().prefix("fragfx-job-").tempdir()?;
        let [plan, status, log] = ["plan", "status", "game.log"].map(|name| folder.path().join(name));
        fs::write(&plan, self.plan())?;
        File::create(&status)?;

        let mut command = match self.setup.game_command() {
            Ok(command) => command,
            Err(problem) => return Ok(Some(Stopped::ForGood(format!("the game did not start: {problem}")))),
        };
        let output = File::create(&log)?;
        command
            .args(game::window_options(self.job.width, self.job.height, false))
            .env_remove(CONTROL)
            .env("AFX_JOB", &plan)
            .env("AFX_JOB_STATUS", &status)
            .stdin(Stdio::null())
            .stdout(output.try_clone()?)
            .stderr(output);
        if display.is_none() && !self.options.keep_display {
            *display = display::fit(self.job.width, self.job.height);
            if let Some(changed) = display {
                on_event(Event::Display { width: changed.width, height: changed.height });
            }
        }
        let mut game = match command.spawn() {
            Ok(game) => Running(game),
            Err(e) => return Ok(Some(Stopped::ForGood(format!("the game did not start: {e}")))),
        };
        let stopped = self.watch(&mut game.0, &status, &log, outcomes, on_event);
        game::stop(&mut game.0);
        clean_up(on_event);
        if matches!(stopped, Ok(Some(_))) && !self.options.cancelled.load(Ordering::Relaxed) {
            let _ = fs::copy(&log, self.options.game_log); // the log is a help, not a reason to lose the result
        }
        stopped
    }

    /// The line-based form read by the job player in the game (src/core/jobs.cpp).
    fn plan(&self) -> String {
        let job = self.job;
        let mut plan = format!("demo {}\nfps {}\npreset {}\n", job.demo.path.display(), job.fps, job.preset);
        let _ = writeln!(plan, "tickrate {:.4}", job.demo.tickrate);
        if let Some(crf) = job.crf {
            let _ = writeln!(plan, "crf {crf}");
        }
        if let Some(speed) = job.encoder_speed {
            let _ = writeln!(plan, "speed {speed}");
        }
        for c in self.clips {
            let (account, path) = match &c.view {
                View::Player(account) => (*account, None),
                View::Path(path) => (0, Some(path)),
            };
            let _ = writeln!(
                plan,
                "clip {} {} {} {account} {} {} {}",
                c.number,
                c.start,
                c.end,
                c.look.hud,
                c.slow,
                c.output.display()
            );
            if c.look.kills_of.is_some() || c.look.keep_kills {
                let player = c.look.kills_of.map_or("0".into(), steam_id);
                let _ = writeln!(plan, "killfeed {player} {}", i32::from(c.look.keep_kills));
            }
            if let Some(account) = c.look.mark_kills_of {
                let _ = writeln!(plan, "mark {}", steam_id(account));
            }
            if c.look.kill_seconds.is_some() || c.look.own_kill_seconds.is_some() {
                let seconds = [c.look.kill_seconds, c.look.own_kill_seconds].map(|s| s.unwrap_or(0.0));
                let _ = writeln!(plan, "seconds {} {}", seconds[0], seconds[1]);
            }
            for rule in &c.look.kill_rules {
                let _ = writeln!(plan, "rule {}", killrules::words(rule));
            }
            for fake in &c.look.fakes {
                let _ = writeln!(plan, "fake {} {}", fake.tick, killrules::words(&fake.kill));
            }
            if !c.look.mute.is_empty() {
                let _ = writeln!(plan, "mute {}", c.look.mute.join(" "));
            }
            for name in &c.look.mute_sounds {
                let _ = writeln!(plan, "mutename {name}");
            }
            let player = if let View::Player(account) = c.view { steam_id(account) } else { String::new() };
            for layer in &layers::for_player(&c.look.layers, &player) {
                let _ = writeln!(plan, "layer {}", layers::words(layer));
            }
            for (name, value) in &c.look.game_settings {
                let _ = writeln!(plan, "set {name} {value}");
            }
            if let Some(path) = path {
                // Such a clip has no player to return to before and after the path.
                let path = campath::CameraPath { hold: true, ..path.clone() };
                let _ = writeln!(plan, "path {}", campath::to_json(&path));
            }
        }
        plan
    }

    /// Waits for the game to handle all clips.
    fn watch(
        &self,
        game: &mut Child,
        status: &Path,
        log: &Path,
        outcomes: &mut Outcomes,
        on_event: &mut dyn FnMut(Event),
    ) -> io::Result<Option<Stopped>> {
        let mut read = 0;
        let mut patience = self.options.timeout;
        let mut changed = Instant::now();
        loop {
            let ended = game.try_wait()?; // before reading, so that the last lines are not missed
            let text = String::from_utf8_lossy(&fs::read(status)?).into_owned();
            let complete = text.rfind('\n').map_or(0, |at| at + 1); // the game may be writing a line right now
            if complete > read {
                changed = Instant::now();
                let finished = parse_status(&text[read..complete], self.clips, outcomes, on_event);
                let saves = text[..complete].lines().last().is_some_and(|line| line.starts_with("saving "));
                patience = if saves { SAVING.max(self.options.timeout) } else { self.options.timeout };
                read = complete;
                if finished {
                    let done = Instant::now();
                    while !game::wait(game, Duration::from_millis(100))
                        && done.elapsed() < Duration::from_secs(20)
                        && !self.options.cancelled.load(Ordering::Relaxed)
                    {}
                    return Ok(None);
                }
            }
            if self.options.cancelled.load(Ordering::Relaxed) {
                return Ok(Some(Stopped::ForGood("cancelled".into())));
            }
            if let Some(ended) = ended {
                return Ok(Some(why_ended(ended, &String::from_utf8_lossy(&fs::read(log)?))));
            }
            if changed.elapsed() > patience {
                let seconds = patience.as_secs_f64();
                return Ok(Some(Stopped::Unexpectedly(format!("the game made no progress for {seconds} seconds"))));
            }
            sleep(Duration::from_millis(250));
        }
    }
}

fn why_ended(status: ExitStatus, output: &str) -> Stopped {
    if !output.contains(LOADED) {
        let last = output.lines().map(str::trim).rfind(|line| !line.is_empty()).unwrap_or("no output");
        return Stopped::ForGood(format!("the game did not start: {last}"));
    }
    // The game says what is wrong before it gives up, for example that it cannot reach Steam.
    if let Some(reason) = game::fatal_error(output) {
        return Stopped::Unexpectedly(format!("the game gave up: {reason}"));
    }
    let how = status.code().map_or_else(|| status.to_string(), |code| format!("exit code {code}"));
    Stopped::Unexpectedly(format!("the game ended unexpectedly ({how})"))
}

/// Adds finished and failed clips. Returns true once the job player is done.
fn parse_status(lines: &str, clips: &[&Clip], outcomes: &mut Outcomes, on_event: &mut dyn FnMut(Event)) -> bool {
    for line in lines.lines() {
        let (kind, rest) = line.split_once(' ').unwrap_or((line, ""));
        let (number, rest) = rest.split_once(' ').unwrap_or((rest, ""));
        let outcome = match kind {
            "recording" => {
                let clip = clips.iter().find(|c| number.parse() == Ok(c.number));
                if let (Some(clip), Ok(tick)) = (clip, rest.parse::<i64>()) {
                    let share = (tick - clip.start) as f64 / (clip.end - clip.start) as f64;
                    on_event(Event::Progress { number: clip.number, share: share.clamp(0.0, 1.0) });
                }
                continue;
            }
            "finished" => return true,
            "failed" => Outcome::Failed(rest.into()),
            "done" => {
                let numbers: Vec<i64> = rest.split(' ').filter_map(|n| n.parse().ok()).collect();
                let &[frames, width, height, first, last, other] = &numbers[..] else { continue };
                let numbers = [frames, width, height, first, last];
                Outcome::Done { numbers, other_view: other != 0 }
            }
            _ => continue,
        };
        let Ok(number) = number.parse() else { continue };
        let error = if let Outcome::Failed(error) = &outcome { Some(error.as_str()) } else { None };
        on_event(Event::Clip { number, error });
        outcomes.insert(number, outcome);
    }
    false
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn progress_is_a_share_of_the_clip() {
        let look = crate::job::Look::default();
        let clip = Clip { number: 3, start: 1000, end: 1400, view: View::Player(1), look, slow: 1, output: "a".into() };
        let mut seen = Vec::new();
        let lines =
            "progress 4 1 90\nrecording 3 990\nrecording 3 1100\nrecording 3 1500\nrecording 9 1100\nrecording 3\n";
        let finished = parse_status(lines, &[&clip], &mut Outcomes::new(), &mut |event| {
            if let Event::Progress { number, share } = event {
                seen.push((number, share));
            }
        });
        assert!(!finished);
        assert_eq!(seen, [(3, 0.0), (3, 0.25), (3, 1.0)]);
    }
}

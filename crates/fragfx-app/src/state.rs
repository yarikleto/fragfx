//! What the app knows. The page gets a copy of it after each change and only draws it.
use fragfx_core::game::Game;
use fragfx_core::job::{Clip, Job, View};
use fragfx_core::render::{self, Event, Options, Status};
use fragfx_core::settings::{self, Settings};
use fragfx_core::setup::{self, Setup};
use serde::Serialize;
use std::fs;
use std::path::{Path, PathBuf};
use std::sync::atomic::{AtomicBool, Ordering};
use std::sync::{Arc, Mutex, MutexGuard};
use std::thread::{self, JoinHandle};
use std::time::{Duration, Instant};

/// Everything the page shows.
#[derive(Serialize, Clone, Default)]
#[serde(rename_all = "camelCase")]
pub struct Shown {
    version: &'static str,
    settings: Settings,
    /// The folder that is really used, also when none was chosen.
    game_dir: PathBuf,
    checks: Vec<Check>,
    game_runs: bool,
    rendering: bool,
    stopping: bool,
    jobs: Vec<ShownJob>,
    /// The last problem, until the user closes it or does something else.
    problem: Option<String>,
}

#[derive(Serialize, Clone)]
struct Check {
    name: &'static str,
    ok: bool,
    text: String,
}

#[derive(Serialize, Clone)]
struct ShownJob {
    id: usize,
    name: String,
    map: String,
    preset: &'static str,
    width: i64,
    height: i64,
    fps: i64,
    clips: Vec<ShownClip>,
}

#[derive(Serialize, Clone)]
struct ShownClip {
    number: usize,
    output: PathBuf,
    name: String,
    camera: bool,
    hud: &'static str,
    seconds: f64,
    state: ClipState,
    /// How much is recorded, from 0 to 1.
    share: f64,
    /// Why there is no video, or what to know about it.
    note: Option<String>,
}

#[derive(Serialize, Clone, Copy, PartialEq, Debug)]
#[serde(rename_all = "lowercase")]
enum ClipState {
    Waiting,
    Now,
    Ready,
    Failed,
}

#[derive(Default)]
struct Inner {
    shown: Shown,
    /// The checked jobs, in the same order as in `shown`.
    jobs: Vec<Job>,
    game: Option<Game>,
    next_id: usize,
    renderer: Option<JoinHandle<()>>,
}

pub struct App {
    inner: Mutex<Inner>,
    cancelled: AtomicBool,
    on_change: Box<dyn Fn(&Shown) + Send + Sync>,
}

impl App {
    pub fn new(on_change: impl Fn(&Shown) + Send + Sync + 'static) -> Arc<App> {
        let settings = Settings::load();
        let shown = Shown { version: fragfx_core::VERSION, settings, ..Shown::default() };
        let inner = Mutex::new(Inner { shown, ..Inner::default() });
        Arc::new(App { inner, cancelled: AtomicBool::new(false), on_change: Box::new(on_change) })
    }

    fn lock(&self) -> MutexGuard<'_, Inner> {
        self.inner.lock().unwrap_or_else(|broken| broken.into_inner())
    }

    /// Changes something and tells the page.
    fn change<T>(&self, change: impl FnOnce(&mut Inner) -> T) -> T {
        let mut inner = self.lock();
        let result = change(&mut inner);
        (self.on_change)(&inner.shown);
        result
    }

    pub fn shown(&self) -> Shown {
        self.lock().shown.clone()
    }

    pub fn settings(&self) -> Settings {
        self.lock().shown.settings.clone()
    }

    pub fn game_dir(&self) -> PathBuf {
        self.setup().game_dir
    }

    pub fn show_problem(&self, problem: Option<String>) {
        self.change(|a| a.shown.problem = problem);
    }

    fn setup(&self) -> Setup {
        Setup::find(&self.lock().shown.settings)
    }

    /// Looks again at what the game needs.
    pub fn check(&self) {
        let setup = self.setup();
        let check = |c: setup::Check| {
            let (ok, text) = c.result.map_or_else(|problem| (false, problem), |found| (true, found));
            Check { name: c.name, ok, text }
        };
        let checks = setup.checks().into_iter().map(check).collect();
        self.change(|a| (a.shown.checks, a.shown.game_dir) = (checks, setup.game_dir));
    }

    pub fn change_settings(&self, settings: Settings) {
        let saved = settings.save();
        self.change(|a| {
            a.shown.settings = settings;
            a.shown.problem = saved.err();
        });
    }

    pub fn start_game(self: &Arc<App>) -> Result<(), String> {
        if self.lock().shown.rendering {
            return Err("Clips are being rendered. Wait for them or stop first.".into());
        }
        let folder = settings::folder();
        fs::create_dir_all(&folder).map_err(|e| format!("cannot write to {}: {e}", folder.display()))?;
        let (setup, settings) = (self.setup(), self.lock().shown.settings.clone());
        let log = folder.join("game.log");
        let game = Game::start(&setup, &settings, &log)?;
        self.change(|a| (a.game, a.shown.game_runs, a.shown.problem) = (Some(game), true, None));
        let app = self.clone();
        thread::spawn(move || app.watch_game(&log));
        Ok(())
    }

    fn watch_game(&self, log: &Path) {
        let began = Instant::now();
        while self.lock().game.as_mut().is_some_and(Game::is_running) {
            thread::sleep(Duration::from_millis(300));
        }
        self.change(|a| {
            // close_game takes the game out, so it is still here only if it ended by itself.
            if a.game.take().is_some() && began.elapsed() < Duration::from_secs(5) {
                a.shown.problem =
                    Some(format!("CS:GO ended right after its start. Its messages are in {}", log.display()));
            }
            a.shown.game_runs = false;
        });
    }

    pub fn close_game(&self) {
        let game = self.lock().game.take();
        if let Some(mut game) = game {
            game.close();
        }
    }

    /// Checks these job files and adds the good ones. The first mistake is shown.
    pub fn add_jobs(&self, files: &[PathBuf]) {
        let mut problem = None;
        for file in files {
            let name = file.file_name().unwrap_or_default().to_string_lossy().into_owned();
            let added = match file.extension().is_some_and(|e| e.eq_ignore_ascii_case("dem")) {
                true => Err("this version opens job files; opening demos comes later".to_string()),
                false => Job::load(file).and_then(|job| self.add_job(&name, job)),
            };
            if let Err(mistake) = added {
                problem.get_or_insert(format!("{name}: {mistake}"));
            }
        }
        self.show_problem(problem);
    }

    fn add_job(&self, name: &str, job: Job) -> Result<(), String> {
        self.change(|a| {
            let mut known = a.jobs.iter().flat_map(|j| &j.clips).map(|c| &c.output);
            if let Some(twice) = known.find(|known| job.clips.iter().any(|c| c.output == **known)) {
                return Err(format!("a clip with the output {} is already in the list", twice.display()));
            }
            a.next_id += 1;
            a.shown.jobs.push(ShownJob {
                id: a.next_id,
                name: name.into(),
                map: job.demo.map.clone(),
                preset: job.preset,
                width: job.width,
                height: job.height,
                fps: job.fps,
                clips: job.clips.iter().map(|c| show_clip(c, job.demo.tickrate)).collect(),
            });
            a.jobs.push(job);
            Ok(())
        })
    }

    /// Takes a clip out of the list. Its video stays.
    pub fn remove_clip(&self, id: usize, number: usize) {
        self.change(|a| {
            let Some(at) = a.shown.jobs.iter().position(|j| j.id == id) else { return };
            // The game already has the list of clips of the job that it renders.
            let busy = a.shown.rendering && a.shown.jobs[at].clips.iter().any(|c| c.state == ClipState::Now);
            let waits = |c: &ShownClip| matches!(c.state, ClipState::Waiting | ClipState::Now);
            if busy && a.shown.jobs[at].clips.iter().any(|c| c.number == number && waits(c)) {
                return;
            }
            a.shown.jobs[at].clips.retain(|c| c.number != number);
            a.jobs[at].clips.retain(|c| c.number != number);
            if a.jobs[at].clips.is_empty() {
                a.shown.jobs.remove(at);
                a.jobs.remove(at);
            }
        });
    }

    /// The video of a finished clip.
    pub fn video(&self, id: usize, number: usize) -> Result<PathBuf, String> {
        let inner = self.lock();
        let clip = inner.shown.jobs.iter().filter(|j| j.id == id).flat_map(|j| &j.clips).find(|c| c.number == number);
        let clip = clip.filter(|c| c.state == ClipState::Ready).ok_or("this clip is not finished")?;
        match clip.output.is_file() {
            true => Ok(clip.output.clone()),
            false => Err(format!("{} is no longer there", clip.output.display())),
        }
    }

    /// Renders every clip that has no video yet.
    pub fn render(self: &Arc<App>) -> Result<(), String> {
        let setup = self.setup();
        setup::find_ffmpeg()?;
        setup.game_command()?; // so that a missing Steam does not turn every clip into a failed one
        let mut inner = self.lock();
        if inner.shown.rendering {
            return Ok(());
        }
        if let Some(old) = inner.renderer.take() {
            let _ = old.join(); // it is done; this only cleans up
        }
        self.cancelled.store(false, Ordering::Relaxed);
        (inner.shown.rendering, inner.shown.stopping, inner.shown.problem) = (true, false, None);
        for clip in inner.shown.jobs.iter_mut().flat_map(|j| &mut j.clips).filter(|c| c.state == ClipState::Failed) {
            (clip.state, clip.note) = (ClipState::Waiting, None);
        }
        (self.on_change)(&inner.shown);
        let app = self.clone();
        inner.renderer = Some(thread::spawn(move || app.render_all(&setup)));
        Ok(())
    }

    /// Asks the renderer to stop. The clips that are not finished wait again.
    pub fn stop(&self) {
        self.cancelled.store(true, Ordering::Relaxed);
        self.change(|a| a.shown.stopping = a.shown.rendering);
    }

    /// Before the app ends: stops rendering and waits until its game is gone.
    pub fn finish(&self) {
        self.cancelled.store(true, Ordering::Relaxed);
        let renderer = self.lock().renderer.take();
        if let Some(renderer) = renderer {
            let _ = renderer.join();
        }
    }

    fn render_all(&self, setup: &Setup) {
        // Jobs that are added meanwhile are rendered too.
        while !self.cancelled.load(Ordering::Relaxed) {
            let Some((id, job)) = self.change(next_job) else { break };
            self.render_job(setup, id, &job);
        }
        self.change(|a| (a.shown.rendering, a.shown.stopping) = (false, false));
    }

    fn render_job(&self, setup: &Setup, id: usize, job: &Job) {
        let log = settings::folder().join("game.log");
        let _ = fs::create_dir_all(settings::folder());
        let options = Options { timeout: Duration::from_secs(120), game_log: &log, cancelled: &self.cancelled };
        let report = render::render(setup, job, &options, &mut |event| {
            self.change(|a| match event {
                Event::Progress { number, share } => {
                    update(a, id, number, |c| (c.state, c.share) = (ClipState::Now, share))
                }
                Event::Clip { number, status } => {
                    let state = if status == Status::Finished { ClipState::Ready } else { ClipState::Failed };
                    update(a, id, number, |c| c.state = state);
                    mark_next(a, id, job, number);
                }
                Event::Problem { .. } => {} // the report has it, for each clip
            })
        });
        let cancelled = self.cancelled.load(Ordering::Relaxed);
        self.change(|a| match report {
            Ok(report) => {
                for clip in report.clips {
                    update(a, id, clip.clip, |c| {
                        (c.state, c.note) = match (clip.video, cancelled) {
                            (Some(video), _) => {
                                c.seconds = video.duration;
                                (ClipState::Ready, clip.warning)
                            }
                            // A clip that failed before the stop keeps its reason.
                            (None, true) if c.state != ClipState::Failed => (ClipState::Waiting, None),
                            (None, _) => (ClipState::Failed, clip.error),
                        }
                    });
                }
            }
            Err(e) => {
                for clip in &job.clips {
                    let note = format!("cannot write temporary files: {e}");
                    update(a, id, clip.number, |c| (c.state, c.note) = (ClipState::Failed, Some(note)));
                }
            }
        });
    }
}

fn show_clip(clip: &Clip, tickrate: f64) -> ShownClip {
    ShownClip {
        number: clip.number,
        name: clip.output.file_name().unwrap_or_default().to_string_lossy().into_owned(),
        output: clip.output.clone(),
        camera: matches!(clip.view, View::Path(_)),
        hud: clip.hud,
        seconds: (clip.end - clip.start) as f64 / tickrate,
        state: ClipState::Waiting,
        share: 0.0,
        note: None,
    }
}

fn update(a: &mut Inner, id: usize, number: usize, change: impl FnOnce(&mut ShownClip)) {
    let mut clips = a.shown.jobs.iter_mut().filter(|j| j.id == id).flat_map(|j| &mut j.clips);
    if let Some(clip) = clips.find(|c| c.number == number) {
        change(clip);
    }
}

/// The first job with waiting clips, reduced to these clips. The first of them is the one the game works on.
fn next_job(a: &mut Inner) -> Option<(usize, Job)> {
    let waits = |c: &ShownClip| c.state == ClipState::Waiting;
    let at = a.shown.jobs.iter().position(|j| j.clips.iter().any(waits))?;
    let numbers: Vec<_> = a.shown.jobs[at].clips.iter().filter(|c| waits(c)).map(|c| c.number).collect();
    let mut job = a.jobs[at].clone();
    job.clips.retain(|c| numbers.contains(&c.number));
    let id = a.shown.jobs[at].id;
    update(a, id, numbers[0], |c| (c.state, c.share) = (ClipState::Now, 0.0));
    Some((id, job))
}

fn mark_next(a: &mut Inner, id: usize, job: &Job, done: usize) {
    if let Some(next) = job.clips.iter().skip_while(|c| c.number != done).nth(1) {
        update(a, id, next.number, |c| (c.state, c.share) = (ClipState::Now, 0.0));
    }
}

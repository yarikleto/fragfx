//! What the app knows. The page gets a copy of it after each change and only draws it.
use fragfx_core::game::{self, Game};
use fragfx_core::job::{Clip, Job, View};
use fragfx_core::render::{self, Event, Options};
use fragfx_core::settings::{self, Settings};
use fragfx_core::setup::{self, Setup};
use serde::Serialize;
use serde_json::{Map, Value};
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
    game: GameState,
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

#[derive(Serialize, Clone, Copy, Default, PartialEq, Debug)]
#[serde(rename_all = "lowercase")]
enum GameState {
    #[default]
    Off,
    On,
    Closing,
    /// It runs, but this app did not start it, so it cannot close it either.
    Other,
}

#[derive(Serialize, Clone)]
struct ShownJob {
    id: usize,
    file: PathBuf,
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

    pub fn game_dir(&self) -> PathBuf {
        self.setup().game_dir
    }

    pub fn show_problem(&self, problem: Option<String>) {
        self.change(|a| a.shown.problem = problem);
    }

    pub fn is_rendering(&self) -> bool {
        self.lock().shown.rendering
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
        let runs = game::runs();
        self.change(|a| {
            (a.shown.checks, a.shown.game_dir) = (checks, setup.game_dir);
            // While clips are rendered, the game that runs is the renderer's.
            if a.game.is_none() && !a.shown.rendering && a.shown.game != GameState::Closing {
                a.shown.game = if runs { GameState::Other } else { GameState::Off };
            }
        });
    }

    /// Changes only these settings.
    pub fn change_settings(&self, changes: Map<String, Value>) {
        self.change(|a| {
            let changed = a.shown.settings.with(changes).and_then(|settings| {
                a.shown.settings = settings;
                a.shown.settings.save()
            });
            a.shown.problem = changed.err();
        });
        self.check();
    }

    pub fn choose_game_folder(&self, folder: &Path) {
        if setup::has_game(folder) {
            self.change_settings(Map::from_iter([("game_dir".into(), folder.to_string_lossy().into())]));
        } else {
            self.show_problem(Some(format!(
                "CS:GO is not in {}. In Steam, right-click the game, then choose Manage, Browse local files, to see its folder.",
                folder.display()
            )));
        }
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
        self.change(|a| (a.game, a.shown.game, a.shown.problem) = (Some(game), GameState::On, None));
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
            if a.game.take().is_none() {
                return;
            }
            a.shown.game = GameState::Off;
            let output = fs::read(log).unwrap_or_default();
            if let Some(reason) = game::fatal_error(&String::from_utf8_lossy(&output)) {
                a.shown.problem = Some(format!("CS:GO gave up: {reason}"));
            } else if began.elapsed() < Duration::from_secs(5) {
                a.shown.problem =
                    Some(format!("CS:GO ended right after its start. Its messages are in {}", log.display()));
            }
        });
    }

    pub fn close_game(&self) {
        let game = self.change(|a| {
            let game = a.game.take();
            if game.is_some() {
                a.shown.game = GameState::Closing;
            }
            game
        });
        if let Some(mut game) = game {
            game.close();
            self.change(|a| a.shown.game = GameState::Off);
        }
    }

    /// Checks these job files and adds the good ones. The first mistake is shown.
    pub fn add_jobs(&self, files: &[PathBuf]) {
        let mut problem = None;
        for file in files {
            if self.lock().jobs.iter().flat_map(|j| &j.clips).any(|c| c.output == *file) {
                continue; // a clip that was dragged out and dropped here again
            }
            let name = file.file_name().unwrap_or_default().to_string_lossy().into_owned();
            let kind = file.extension().unwrap_or_default().to_ascii_lowercase();
            let added = match kind.to_str() {
                Some("json") => Job::load(file).and_then(|job| self.add_job(file, &name, job)),
                Some("dem") => Err("this version opens job files; opening demos comes later".to_string()),
                _ => Err("this is not a job file; its name must end in .json".to_string()),
            };
            if let Err(mistake) = added {
                problem.get_or_insert(format!("{name}: {mistake}"));
            }
        }
        self.show_problem(problem);
    }

    /// A file that is in the list already takes the place of its older content.
    fn add_job(&self, file: &Path, name: &str, job: Job) -> Result<(), String> {
        self.change(|a| {
            let old = a.shown.jobs.iter().position(|j| j.file == file);
            let old_clips = old.map_or(&[][..], |at| &a.shown.jobs[at].clips);
            if old_clips.iter().any(|c| c.state == ClipState::Now) {
                return Err("it is being rendered. Stop or wait, then add it again.".to_string());
            }
            let others = a.jobs.iter().enumerate().filter(|(at, _)| Some(*at) != old);
            let mut known = others.flat_map(|(_, j)| &j.clips).map(|c| &c.output);
            if let Some(twice) = known.find(|known| job.clips.iter().any(|c| c.output == **known)) {
                return Err(format!("a clip with the output {} is already in the list", twice.display()));
            }
            let clips = job.clips.iter().map(|c| {
                let mut shown = show_clip(c, job.demo.tickrate);
                if c.output.exists() {
                    shown.state = ClipState::Ready;
                    match old_clips.iter().find(|o| o.output == c.output && o.state == ClipState::Ready) {
                        Some(o) => (shown.seconds, shown.note) = (o.seconds, o.note.clone()),
                        None => {
                            shown.note = Some(
                                "recorded before; to record it again, delete the video and add the file again".into(),
                            )
                        }
                    }
                }
                shown
            });
            let shown = ShownJob {
                id: a.next_id + 1,
                file: file.into(),
                name: name.into(),
                map: job.demo.map.clone(),
                preset: job.preset,
                width: job.width,
                height: job.height,
                fps: job.fps,
                clips: clips.collect(),
            };
            a.next_id += 1;
            match old {
                Some(at) => (a.shown.jobs[at], a.jobs[at]) = (shown, job),
                None => {
                    a.shown.jobs.push(shown);
                    a.jobs.push(job);
                }
            }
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
        let video = {
            let inner = self.lock();
            let clips = inner.shown.jobs.iter().filter(|j| j.id == id).flat_map(|j| &j.clips);
            let clip = clips.into_iter().find(|c| c.number == number && c.state == ClipState::Ready);
            clip.ok_or("this clip is not finished")?.output.clone()
        };
        if video.is_file() {
            return Ok(video);
        }
        self.change(|a| update(a, id, number, |c| (c.state, c.note) = (ClipState::Waiting, None)));
        Err(format!("{} is no longer there. You can render it again.", video.display()))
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
                Event::Clip { number, error } => {
                    let state = if error.is_none() { ClipState::Ready } else { ClipState::Failed };
                    update(a, id, number, |c| (c.state, c.note) = (state, error.map(Into::into)));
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
                    update(a, id, clip.number, |c| {
                        if matches!(c.state, ClipState::Waiting | ClipState::Now) {
                            (c.state, c.note) = (ClipState::Failed, Some(note));
                        }
                    });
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

#[cfg(test)]
mod tests {
    use super::*;

    /// A folder with a demo and an app that has nothing open.
    fn new() -> (tempfile::TempDir, Arc<App>) {
        let folder = tempfile::tempdir().unwrap();
        let mut demo = vec![0; 1072];
        demo[..7].copy_from_slice(b"HL2DEMO");
        demo[1056..1060].copy_from_slice(&100f32.to_le_bytes());
        demo[1060..1064].copy_from_slice(&12800i32.to_le_bytes());
        fs::write(folder.path().join("ok.dem"), demo).unwrap();
        (folder, App::new(|_| {}))
    }

    fn write_job(folder: &Path, name: &str, outputs: &[&str]) -> PathBuf {
        let clip =
            |o: &&str| format!(r#"{{"start": 1000, "end": 2280, "player": "76561198000000000", "output": "{o}"}}"#);
        let clips: Vec<_> = outputs.iter().map(clip).collect();
        let file = folder.join(name);
        fs::write(&file, format!(r#"{{"demo": "ok.dem", "clips": [{}]}}"#, clips.join(", "))).unwrap();
        file
    }

    fn states(app: &App) -> Vec<Vec<(String, ClipState)>> {
        let clips = |j: &ShownJob| j.clips.iter().map(|c| (c.name.clone(), c.state)).collect();
        app.lock().shown.jobs.iter().map(clips).collect()
    }

    fn problem(app: &App) -> String {
        app.lock().shown.problem.clone().unwrap_or_default()
    }

    #[test]
    fn a_corrected_file_replaces_the_old_one() {
        let (folder, app) = new();
        let folder = folder.path();
        let first = write_job(folder, "a.json", &["1.mp4", "2.mp4"]);
        app.add_jobs(&[first.clone(), write_job(folder, "b.json", &["3.mp4"])]);
        fs::write(folder.join("1.mp4"), "video").unwrap();
        app.change(|a| update(a, 1, 1, |c| (c.state, c.seconds) = (ClipState::Ready, 9.5)));
        app.change(|a| update(a, 1, 2, |c| c.state = ClipState::Failed));

        app.add_jobs(&[write_job(folder, "a.json", &["1.mp4", "2.mp4", "4.mp4"])]);
        assert_eq!(problem(&app), "");
        let state = |name: &str, state| (name.to_string(), state);
        let a = vec![
            state("1.mp4", ClipState::Ready),
            state("2.mp4", ClipState::Waiting),
            state("4.mp4", ClipState::Waiting),
        ];
        assert_eq!(states(&app), [a, vec![state("3.mp4", ClipState::Waiting)]]);
        let seconds = app.lock().shown.jobs[0].clips[0].seconds;
        assert_eq!(seconds, 9.5);

        // Only the clips without a video are rendered.
        let (_, job) = app.change(next_job).unwrap();
        assert_eq!(job.clips.iter().map(|c| c.number).collect::<Vec<_>>(), [2, 3]);
        app.add_jobs(&[first]);
        assert!(problem(&app).contains("being rendered"), "{}", problem(&app));
    }

    #[test]
    fn finished_clips_of_an_earlier_day_are_ready() {
        let (folder, app) = new();
        fs::write(folder.path().join("1.mp4"), "video").unwrap();
        app.add_jobs(&[write_job(folder.path(), "a.json", &["1.mp4", "2.mp4"])]);
        assert_eq!(states(&app)[0].iter().map(|c| c.1).collect::<Vec<_>>(), [ClipState::Ready, ClipState::Waiting]);

        let video = app.video(1, 1).unwrap();
        app.add_jobs(std::slice::from_ref(&video)); // dragged out and dropped again
        assert_eq!(problem(&app), "");
        fs::remove_file(video).unwrap();
        assert!(app.video(1, 1).unwrap_err().contains("render it again"));
        assert_eq!(states(&app)[0][0].1, ClipState::Waiting);
    }

    #[test]
    fn wrong_files_are_refused() {
        let (folder, app) = new();
        let folder = folder.path();
        app.add_jobs(&[folder.join("ok.dem")]);
        assert!(problem(&app).contains("opening demos comes later"));
        app.add_jobs(&[folder.join("movie.mov")]);
        assert!(problem(&app).contains("must end in .json"));
        app.add_jobs(&[write_job(folder, "a.json", &["1.mp4"]), write_job(folder, "b.json", &["1.mp4"])]);
        assert!(problem(&app).contains("already in the list"));
        assert_eq!(states(&app).len(), 1);
    }
}

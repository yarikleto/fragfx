use fragfx_core::campath::CameraPath;
use fragfx_core::clips::{self, Made, Part, Planned};
use fragfx_core::demo::Demo;
use fragfx_core::display;
use fragfx_core::game::{self, Game};
use fragfx_core::job::{Clip, Job, Look, View};
use fragfx_core::layers::{self, Layer};
use fragfx_core::leftovers;
use fragfx_core::matches::Match;
use fragfx_core::outputs::Blur;
use fragfx_core::render::{self, Event, Options};
use fragfx_core::settings::{ClipSettings, RecentDemo, Settings, StudioWindow};
use fragfx_core::setup::{self, Setup};
use fragfx_core::studio::{self, Link, Studio};
use serde::Serialize;
use serde_json::{Map, Value, json};
use std::fs;
use std::path::{Path, PathBuf};
use std::sync::atomic::{AtomicBool, Ordering};
use std::sync::{Arc, Mutex, MutexGuard, Weak};
use std::thread::{self, JoinHandle};
use std::time::{Duration, Instant};

#[derive(Serialize, Clone, Default)]
#[serde(rename_all = "camelCase")]
pub struct Shown {
    version: &'static str,
    settings: Settings,
    game_dir: PathBuf,
    checks: Vec<Check>,
    game: GameState,
    rendering: bool,
    stopping: bool,
    jobs: Vec<ShownJob>,
    demo: Option<ShownDemo>,
    reading: Option<String>,
    clip_folder: PathBuf,
    drawings: usize,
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
    Other,
}

#[derive(Serialize, Clone)]
struct ShownDemo {
    id: usize,
    name: String,
}

#[derive(Serialize, Clone)]
struct ShownJob {
    id: usize,
    file: PathBuf,
    made: bool,
    name: String,
    map: String,
    preset: String,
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
    slow: i64,
    layers: Vec<Layer>,
    blur: Option<Blur>,
    files: Vec<String>,
    seconds: f64,
    state: ClipState,
    share: f64,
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
    jobs: Vec<Job>,
    demo: Option<(Demo, Arc<Match>)>,
    game: Option<Game>,
    reopened: bool,
    next_id: usize,
    renderer: Option<JoinHandle<()>>,
}

pub struct App {
    folder: PathBuf,
    inner: Mutex<Inner>,
    cancelled: AtomicBool,
    on_change: Box<dyn Fn(&Shown) + Send + Sync>,
    pub studio: Arc<Studio>,
}

#[derive(PartialEq, Debug)]
pub enum OpenGame {
    No,
    CanClose,
    CannotClose,
}

impl App {
    pub fn new(
        folder: PathBuf,
        address: PathBuf,
        on_change: impl Fn(&Shown) + Send + Sync + 'static,
        on_studio: impl Fn(&studio::Shown) + Send + Sync + 'static,
    ) -> Arc<App> {
        let settings = Settings::read(&folder);
        let chosen = settings.clips.outputs.clone();
        let shown = Shown { version: fragfx_core::VERSION, settings, ..Shown::default() };
        let inner = Mutex::new(Inner { shown, ..Inner::default() });
        Arc::new_cyclic(|weak: &Weak<App>| {
            let (app, seen) = (weak.clone(), Mutex::new((Link::None, chosen.clone())));
            let changed = move |shown: &studio::Shown| {
                on_studio(shown);
                let mut seen = seen.lock().unwrap_or_else(|broken| broken.into_inner());
                let (old, outputs) = std::mem::replace(&mut *seen, (shown.link, shown.outputs.clone()));
                drop(seen);
                if outputs != shown.outputs {
                    let app = app.clone();
                    thread::spawn(move || app.upgrade().inspect(|app| app.take_outputs()));
                }
                if old != shown.link {
                    let app = app.clone();
                    thread::spawn(move || app.upgrade().inspect(|app| app.look_at_game()));
                }
            };
            let app = weak.clone();
            let record = move || {
                let app = app.clone();
                thread::spawn(move || app.upgrade().inspect(|app| app.show_if_failed(app.toggle_recording())));
            };
            let studio = Studio::new(address, &folder, changed, record);
            drop(studio.set_outputs(&chosen));
            App { folder, inner, cancelled: AtomicBool::new(false), on_change: Box::new(on_change), studio }
        })
    }

    pub fn reopen(&self) {
        let unfinished = self.lock().shown.settings.unfinished.clone();
        self.add_files(&unfinished, true);
        self.change(|a| a.reopened = true);
        self.clean_up();
    }

    fn lock(&self) -> MutexGuard<'_, Inner> {
        self.inner.lock().unwrap_or_else(|broken| broken.into_inner())
    }

    fn change<T>(&self, change: impl FnOnce(&mut Inner) -> T) -> T {
        let mut inner = self.lock();
        let result = change(&mut inner);
        inner.shown.clip_folder = inner.shown.settings.clips.folder();
        inner.shown.drawings = layers::drawings(&inner.shown.settings.clips.layers);
        let waits = |j: &&ShownJob| j.made && j.clips.iter().any(|c| c.state != ClipState::Ready);
        let unfinished: Vec<_> = inner.shown.jobs.iter().filter(waits).map(|j| j.file.clone()).collect();
        if inner.reopened && inner.shown.settings.unfinished != unfinished {
            inner.shown.settings.unfinished = unfinished;
            self.save(&mut inner);
        }
        (self.on_change)(&inner.shown);
        result
    }

    fn save(&self, inner: &mut Inner) {
        if let Err(e) = inner.shown.settings.write(&self.folder) {
            inner.shown.problem = Some(format!("cannot save the settings: {e}"));
        }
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

    pub fn show_result(&self, result: Result<(), String>) {
        let problem = result.err();
        if self.lock().shown.problem != problem {
            self.show_problem(problem);
        }
    }

    pub fn show_if_failed(&self, result: Result<(), String>) {
        if let Err(problem) = result {
            self.show_problem(Some(problem));
        }
    }

    fn clean_up(&self) {
        leftovers::clean_up(&self.folder).iter().for_each(|text| self.change(|a| add_message(a, text)));
    }

    fn look_at_game(&self) {
        self.check();
        self.clean_up();
    }

    pub fn is_rendering(&self) -> bool {
        self.lock().shown.rendering
    }

    fn setup(&self) -> Setup {
        Setup::find(&self.lock().shown.settings)
    }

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
            if a.game.is_none() && !a.shown.rendering && a.shown.game != GameState::Closing {
                a.shown.game = if runs { GameState::Other } else { GameState::Off };
            }
        });
    }

    pub fn change_settings(&self, changes: Map<String, Value>) {
        let only_clips = changes.keys().all(|k| k == "clips");
        self.change(|a| {
            a.shown.problem = None;
            let changed = a.shown.settings.with(changes).and_then(|settings| {
                restyle(a, &settings.clips)?;
                regroup(a, &settings.clips)?;
                a.shown.settings = settings;
                Ok(())
            });
            match changed {
                Ok(()) => self.save(a),
                Err(problem) => a.shown.problem = Some(problem),
            }
        });
        let outputs = self.lock().shown.settings.clips.outputs.clone();
        if self.studio.shown().outputs != outputs {
            self.show_if_failed(self.studio.set_outputs(&outputs));
        }
        if !only_clips {
            self.check();
        }
    }

    fn take_outputs(&self) {
        let outputs = self.studio.shown().outputs;
        if self.lock().shown.settings.clips.outputs != outputs {
            self.change_settings(Map::from_iter([("clips".into(), json!({"outputs": outputs}))]));
        }
    }

    pub fn choose_clip_folder(&self, folder: &Path) {
        if !fragfx_core::can_write(folder) {
            return self.show_problem(Some(format!("FragFX cannot save files in {}.", folder.display())));
        }
        let clips = ClipSettings { folder: Some(folder.into()), ..self.lock().shown.settings.clips.clone() };
        let clips = serde_json::to_value(clips).expect("settings are always valid JSON");
        self.change_settings(Map::from_iter([("clips".into(), clips)]));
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
        let folder = &self.folder;
        fs::create_dir_all(folder).map_err(|e| format!("cannot write to {}: {e}", folder.display()))?;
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
        self.clean_up();
    }

    pub fn open_game(&self) -> OpenGame {
        if self.lock().shown.rendering || !game::runs() && self.lock().game.is_none() {
            OpenGame::No
        } else if self.lock().game.is_some() || self.studio.shown().link == Link::On {
            OpenGame::CanClose
        } else {
            OpenGame::CannotClose
        }
    }

    pub fn close_game(&self) -> Result<(), String> {
        let studio = self.studio.shown();
        let mut game = self.lock().game.take();
        if game.is_none() && studio.link != Link::On {
            return Ok(());
        }
        self.change(|a| a.shown.game = GameState::Closing);
        let recording = !matches!(studio.game.recording.as_str(), "" | "off");
        if self.studio.quit_game() {
            let most = Duration::from_secs(if recording { 120 } else { 20 });
            let began = Instant::now();
            let mut runs = || game.as_mut().map_or_else(game::runs, Game::is_running);
            while runs() && began.elapsed() < most {
                thread::sleep(Duration::from_millis(100));
            }
        }
        if let Some(game) = &mut game {
            game.close();
        }
        let left = game::runs();
        self.change(|a| a.shown.game = if left { GameState::Other } else { GameState::Off });
        self.clean_up();
        if left { Err("CS:GO does not close. Close it in the game first.".into()) } else { Ok(()) }
    }

    pub fn open(&self, files: &[PathBuf]) {
        let is_demo = |f: &&PathBuf| f.extension().is_some_and(|e| e.eq_ignore_ascii_case("dem"));
        let (demos, others): (Vec<_>, Vec<_>) = files.iter().partition(is_demo);
        self.add_files(&others.into_iter().cloned().collect::<Vec<_>>(), false);
        if let Some(demo) = demos.first() {
            let problem = self.lock().shown.problem.clone();
            self.open_demo(demo);
            let more = (demos.len() > 1).then(|| "Only one demo can be open, so the first one was opened.".into());
            if let Some(problem) = problem.or(more) {
                self.change(|a| a.shown.problem = a.shown.problem.take().or(Some(problem)));
            }
        }
    }

    pub fn open_demo(&self, file: &Path) {
        let name = file.file_name().unwrap_or_default().to_string_lossy().into_owned();
        self.change(|a| (a.shown.reading, a.shown.problem) = (Some(name.clone()), None));
        let read = Demo::read(file.into()).and_then(|demo| Match::read(&demo).map(|m| (demo, m)));
        self.change(|a| {
            if a.shown.reading.as_ref() != Some(&name) {
                return;
            }
            a.shown.reading = None;
            match read {
                Ok((demo, m)) => {
                    let score = m.rounds.last().map_or([0, 0], |r| r.score);
                    a.shown.settings.opened(RecentDemo { file: file.into(), map: m.map.clone(), score });
                    a.next_id += 1;
                    a.shown.demo = Some(ShownDemo { id: a.next_id, name });
                    self.studio.set_demo(Some(&demo));
                    a.demo = Some((demo, Arc::new(m)));
                }
                Err(mistake) => {
                    if !file.exists() {
                        a.shown.settings.recent_demos.retain(|d| d.file != file);
                    }
                    a.shown.problem = Some(format!("{name}: {}", mistake.trim_start_matches("demo: ")));
                }
            }
            self.save(a);
        });
    }

    pub fn open_recent(&self, position: usize) {
        let file = self.lock().shown.settings.recent_demos.get(position).map(|d| d.file.clone());
        if let Some(file) = file {
            self.open_demo(&file);
        }
    }

    pub fn close_demo(&self) {
        self.change(|a| (a.demo, a.shown.demo) = (None, None));
        self.studio.set_demo(None);
    }

    pub fn match_data(&self) -> Option<Arc<Match>> {
        self.lock().demo.as_ref().map(|d| d.1.clone())
    }

    pub fn plan_clips(&self, kills: &[usize]) -> Vec<Planned> {
        let inner = self.lock();
        inner.demo.as_ref().map_or(Vec::new(), |(_, m)| clips::plan(m, kills, &inner.shown.settings.clips))
    }

    pub fn make_clips(&self, kills: &[usize]) -> Result<usize, String> {
        let folders = self.studio.shown().effect_folders;
        self.change(|a| {
            a.shown.problem = None;
            let settings = with_folders(&a.shown.settings.clips, &folders);
            let (_, m) = a.demo.clone().ok_or("no demo is open")?;
            let planned = clips::plan(&m, kills, &settings);
            if planned.is_empty() {
                return Err("There is nothing to record for these kills.".to_string());
            }
            add_to_made(a, |list| list.add(&planned, &settings))?;
            Ok(planned.len())
        })
    }

    pub fn effect_problems(&self, layer: Layer) -> Vec<String> {
        let folders = self.studio.shown().effect_folders;
        let clips = self.lock().shown.settings.clips.clone();
        let layers = layers::with_effect_folders(&[layer], &folders);
        layers.iter().flat_map(|layer| layers::effect_problems(layer, clips.width, clips.height)).collect()
    }

    pub fn change_effect_folders(&self, change: impl FnOnce(&mut Vec<String>)) -> Result<(), String> {
        let mut folders = self.studio.shown().effect_folders;
        change(&mut folders);
        self.studio.set_effect_folders(&folders)
    }

    pub fn use_as_clip(&self, camera_path: bool) -> Result<(), String> {
        let studio = self.studio.shown();
        let [start, end] = studio.range.ok_or("Mark the start and the end of the clip first.")?;
        let view = match camera_path {
            true if studio.path.points.len() < 2 => return Err("The camera path needs at least two points.".into()),
            true => View::Path(studio.path.unselected()),
            false => clips::view_of(&studio.game.watched).ok_or("The game does not show a player's view now.")?,
        };
        self.change(|a| {
            a.shown.problem = None;
            let settings = with_folders(&a.shown.settings.clips, &studio.effect_folders);
            let (_, m) = a.demo.clone().ok_or("no demo is open")?;
            let mut look = settings.look(&view)?;
            if let Some(now) = studio.game.look() {
                let layers = layers::with_effect_folders(&now.layers, &studio.effect_folders);
                look = Look { game_settings: look.game_settings, layers, ..now };
            }
            add_to_made(a, |list| list.add_part(&m, Part { start, end, view, look }, &settings))
        })
    }

    pub fn toggle_recording(&self) -> Result<(), String> {
        let game = self.studio.shown().game;
        if game.recording != "off" && !game.recording.is_empty() {
            return self.studio.stop_recording();
        }
        setup::find_ffmpeg()?;
        let (demo, m) = self.lock().demo.clone().ok_or("no demo is open")?;
        let settings = self.lock().shown.settings.clips.clone();
        let player = clips::view_of(&game.watched).filter(|_| game.camera == "off");
        let view = player.unwrap_or(View::Path(CameraPath::default()));
        let clips: Vec<_> = self.lock().jobs.iter().flat_map(Job::files).collect();
        let file = clips::recording(&m, &demo, game.tick, &view, &game.layers, &settings, &clips)?;
        self.studio.record(&file, settings.fps, settings.slow, &settings.preset, settings.quality())
    }

    pub fn shown_studio_window(&self) -> StudioWindow {
        self.lock().shown.settings.studio.clone()
    }

    pub fn remember_studio_window(&self, window: StudioWindow) {
        self.change(|a| {
            if a.shown.settings.studio != window {
                a.shown.settings.studio = window;
                self.save(a);
            }
        });
    }

    pub fn add_jobs(&self, files: &[PathBuf]) {
        self.add_files(files, false);
    }

    fn add_files(&self, files: &[PathBuf], made: bool) {
        let mut problem = None;
        for file in files {
            if self.lock().jobs.iter().any(|job| job.files().contains(file)) {
                continue;
            }
            let name = file.file_name().unwrap_or_default().to_string_lossy().into_owned();
            let added = match file.extension().is_some_and(|e| e.eq_ignore_ascii_case("json")) {
                true => Job::load(file).and_then(|job| self.add_job(file, &name, job, made)),
                false => Err("this is neither a demo (.dem) nor a job file (.json)".to_string()),
            };
            if let Err(mistake) = added {
                problem.get_or_insert(format!("{name}: {mistake}"));
            }
        }
        self.show_problem(problem);
    }

    fn add_job(&self, file: &Path, name: &str, job: Job, made: bool) -> Result<(), String> {
        self.change(|a| {
            let old = a.shown.jobs.iter().position(|j| j.file == file);
            let old_clips = old.map_or(&[][..], |at| &a.shown.jobs[at].clips);
            if old_clips.iter().any(|c| c.state == ClipState::Now) {
                return Err("it is being rendered. Stop or wait, then add it again.".to_string());
            }
            let others = a.jobs.iter().enumerate().filter(|(at, _)| Some(*at) != old);
            let known: Vec<_> = others.flat_map(|(_, job)| job.files()).collect();
            if let Some(twice) = job.files().into_iter().find(|file| known.contains(file)) {
                return Err(format!("a clip with the output {} is already in the list", twice.display()));
            }
            let clips = job.clips.iter().map(|c| {
                let mut shown = show_clip(&job, c);
                let (there, missing): (Vec<_>, Vec<_>) = job.files_of(c).into_iter().partition(|file| file.exists());
                if let ([first, ..], [_, ..]) = (&there[..], &missing[..]) {
                    shown.state = ClipState::Failed;
                    shown.note = Some(format!(
                        "{} is already there, but not every file of this clip. Move or delete it to record the clip",
                        first.file_name().unwrap_or_default().display()
                    ));
                } else if missing.is_empty() {
                    shown.state = ClipState::Ready;
                    match old_clips.iter().find(|o| o.output == c.output && o.state == ClipState::Ready) {
                        Some(o) => (shown.seconds, shown.note) = (o.seconds, o.note.clone()),
                        None => {
                            shown.note = Some(
                                "recorded before; to record it again, delete its files and add the file again".into(),
                            )
                        }
                    }
                }
                shown
            });
            let made = made || old.is_some_and(|at| a.shown.jobs[at].made);
            let clips = clips.collect();
            let mut shown = show_job(a.next_id + 1, file, made, &job, clips);
            if !made {
                shown.name = name.into();
            }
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

    pub fn remove_clip(&self, id: usize, number: usize) {
        self.change(|a| {
            let Some(at) = a.shown.jobs.iter().position(|j| j.id == id) else { return };
            let busy = a.shown.rendering && a.shown.jobs[at].clips.iter().any(|c| c.state == ClipState::Now);
            let waits = |c: &ShownClip| matches!(c.state, ClipState::Waiting | ClipState::Now);
            if busy && a.shown.jobs[at].clips.iter().any(|c| c.number == number && waits(c)) {
                return;
            }
            a.shown.jobs[at].clips.retain(|c| c.number != number);
            a.jobs[at].clips.retain(|c| c.number != number);
            if a.shown.jobs[at].made {
                a.shown.problem = write_made(a, at).err();
            }
            if a.jobs[at].clips.is_empty() {
                a.shown.jobs.remove(at);
                a.jobs.remove(at);
            }
        });
    }

    pub fn files(&self, id: usize, number: usize) -> Result<Vec<PathBuf>, String> {
        let video = self.video(id, number)?;
        let inner = self.lock();
        let known = inner.jobs.iter().find_map(|job| Some(job.files_of(job.clips.iter().find(|c| c.output == video)?)));
        Ok(known.unwrap_or_default().into_iter().filter(|file| file.exists()).collect())
    }

    pub fn video(&self, id: usize, number: usize) -> Result<PathBuf, String> {
        let video = {
            let inner = self.lock();
            let clips = inner.shown.jobs.iter().filter(|j| j.id == id).flat_map(|j| &j.clips);
            let clip = clips.into_iter().find(|c| c.number == number && c.state == ClipState::Ready);
            clip.ok_or("this clip is not finished")?.output.clone()
        };
        if video.exists() {
            return Ok(video);
        }
        self.change(|a| update(a, id, number, |c| (c.state, c.note) = (ClipState::Waiting, None)));
        Err(format!("{} is no longer there. You can render it again.", video.display()))
    }

    pub fn render(self: &Arc<App>) -> Result<(), String> {
        let setup = self.setup();
        setup::find_ffmpeg()?;
        setup.game_command()?;
        let mut inner = self.lock();
        if inner.shown.rendering {
            return Ok(());
        }
        if let Some(old) = inner.renderer.take() {
            let _ = old.join();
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

    pub fn changes_display(&self) -> bool {
        let sizes: Vec<_> = {
            let shown = &self.lock().shown;
            let waits = |j: &&ShownJob| j.clips.iter().any(|c| c.state != ClipState::Ready);
            let sizes = shown.jobs.iter().filter(waits).map(|j| (j.width, j.height));
            sizes.filter(|_| shown.settings.change_display).collect()
        };
        sizes.into_iter().any(|(width, height)| display::would_change(width, height))
    }

    pub fn stop(&self) {
        self.cancelled.store(true, Ordering::Relaxed);
        self.change(|a| a.shown.stopping = a.shown.rendering);
    }

    pub fn finish(&self) {
        self.cancelled.store(true, Ordering::Relaxed);
        let renderer = self.lock().renderer.take();
        if let Some(renderer) = renderer {
            let _ = renderer.join();
        }
    }

    fn render_all(&self, setup: &Setup) {
        while !self.cancelled.load(Ordering::Relaxed) {
            let Some((id, mut job)) = self.change(next_job) else { break };
            let folders = self.studio.shown().effect_folders;
            for clip in &mut job.clips {
                clip.look.layers = layers::with_effect_folders(&clip.look.layers, &folders);
            }
            self.render_job(setup, id, &job);
        }
        self.change(|a| (a.shown.rendering, a.shown.stopping) = (false, false));
    }

    fn render_job(&self, setup: &Setup, id: usize, job: &Job) {
        let log = self.folder.join("game.log");
        let _ = fs::create_dir_all(&self.folder);
        let options = Options {
            timeout: Duration::from_secs(120),
            game_log: &log,
            cancelled: &self.cancelled,
            keep_display: !self.lock().shown.settings.change_display,
        };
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
                Event::Display { .. } => {}
                Event::Problem { .. } => {}
                Event::Interrupted { text } => add_message(a, text),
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

fn with_folders(settings: &ClipSettings, folders: &[String]) -> ClipSettings {
    ClipSettings { layers: layers::with_effect_folders(&settings.layers, folders), ..settings.clone() }
}

fn add_message(a: &mut Inner, text: &str) {
    let shown = a.shown.problem.take().map(|old| old + " ");
    a.shown.problem = Some(shown.unwrap_or_default() + text);
}

fn show_clip(job: &Job, clip: &Clip) -> ShownClip {
    let name = |file: &PathBuf| file.file_name().unwrap_or_default().to_string_lossy().into_owned();
    ShownClip {
        number: clip.number,
        name: name(&clip.output),
        files: job.files_of(clip).iter().map(name).collect(),
        blur: clip.blur,
        output: clip.output.clone(),
        camera: matches!(clip.view, View::Path(_)),
        hud: clip.look.hud,
        slow: clip.slow,
        layers: clip.look.layers.clone(),
        seconds: (clip.end - clip.start) as f64 / job.demo.tickrate * clip.slow as f64,
        state: ClipState::Waiting,
        share: 0.0,
        note: None,
    }
}

fn show_job(id: usize, file: &Path, made: bool, job: &Job, clips: Vec<ShownClip>) -> ShownJob {
    ShownJob {
        id,
        file: file.into(),
        made,
        name: job.demo.path.file_name().unwrap_or_default().to_string_lossy().into_owned(),
        map: job.demo.map.clone(),
        preset: job.formats.names.clone(),
        width: job.width,
        height: job.height,
        fps: job.fps,
        clips,
    }
}

fn add_to_made(a: &mut Inner, add: impl FnOnce(&mut Made) -> Result<(), String>) -> Result<(), String> {
    let (demo, _) = a.demo.clone().ok_or("no demo is open")?;
    let settings = a.shown.settings.clips.clone();
    let old = (0..a.jobs.len()).find(|at| made(a, *at).is_some_and(|m| m.fits(&demo, &settings)));
    let mut list = match old {
        Some(at) => made(a, at).expect("just found"),
        None => Made::new(&demo, &settings)?,
    };
    add(&mut list)?;
    list.job.save(&list.file)?;
    show_made(a, old, list);
    Ok(())
}

fn made(a: &Inner, at: usize) -> Option<Made> {
    let shown = &a.shown.jobs[at];
    shown.made.then(|| Made { job: a.jobs[at].clone(), file: shown.file.clone() })
}

fn write_made(a: &Inner, at: usize) -> Result<(), String> {
    let (job, file) = (&a.jobs[at], &a.shown.jobs[at].file);
    if job.clips.is_empty() {
        return fs::remove_file(file).map_err(|e| format!("cannot remove {}: {e}", file.display()));
    }
    job.save(file)
}

fn show_made(a: &mut Inner, at: Option<usize>, list: Made) {
    let mut shown = at.map_or(Vec::new(), |at| a.shown.jobs[at].clips.clone());
    let new = list.job.clips.iter().filter(|c| !shown.iter().any(|s| s.number == c.number));
    let new: Vec<_> = new.map(|c| show_clip(&list.job, c)).collect();
    shown.extend(new);
    match at {
        Some(at) => (a.jobs[at], a.shown.jobs[at].clips) = (list.job, shown),
        None => {
            a.next_id += 1;
            a.shown.jobs.push(show_job(a.next_id, &list.file, true, &list.job, shown));
            a.jobs.push(list.job);
        }
    }
}

fn restyle(a: &mut Inner, settings: &ClipSettings) -> Result<(), String> {
    let before = a.shown.settings.clips.clone();
    settings.look(&View::Path(CameraPath::default()))?;
    let sound = fragfx_core::job::sound(&settings.outputs.sound)?;
    let mut changed = Vec::new();
    for at in 0..a.jobs.len() {
        let Some(mut list) = made(a, at) else { continue };
        let waits =
            |c: &&mut Clip| a.shown.jobs[at].clips.iter().any(|s| s.number == c.number && s.state != ClipState::Ready);
        let mut other = false;
        for clip in list.job.clips.iter_mut().filter(waits) {
            let old = clip.look.clone();
            settings.update(&before, &mut clip.look, &clip.view)?;
            other |= clip.look != old;
            if settings.outputs.blur != before.outputs.blur && clip.blur != settings.outputs.blur {
                (clip.blur, other) = (settings.outputs.blur, true);
            }
            if settings.outputs.sound != before.outputs.sound && clip.sound != settings.outputs.sound {
                (clip.sound, other) = (sound, true);
            }
        }
        other |= list.job.formats.learn(&settings.outputs.own);
        if other {
            changed.push((at, list));
        }
    }
    if a.shown.rendering && !changed.is_empty() {
        return Err("These settings can be changed when rendering is done.".into());
    }
    for (at, list) in changed {
        list.job.save(&list.file)?;
        for shown in &mut a.shown.jobs[at].clips {
            if let Some(clip) = list.job.clips.iter().find(|clip| clip.number == shown.number) {
                let new = show_clip(&list.job, clip);
                (shown.blur, shown.files) = (new.blur, new.files);
            }
        }
        a.jobs[at] = list.job;
    }
    Ok(())
}

fn regroup(a: &mut Inner, settings: &ClipSettings) -> Result<(), String> {
    let recorded = |a: &Inner, at: usize, number| {
        a.shown.jobs[at].clips.iter().any(|c| c.number == number && c.state == ClipState::Ready)
    };
    let mut lists: Vec<_> = (0..a.jobs.len()).map(|at| made(a, at)).collect();
    let mut new: Vec<Made> = Vec::new();
    let mut left = Vec::new();
    for at in 0..lists.len() {
        let Some(list) = lists[at].clone().filter(|l| !l.fits(&l.job.demo, settings)) else { continue };
        let (stay, go): (Vec<_>, Vec<_>) = list.job.clips.iter().cloned().partition(|c| recorded(a, at, c.number));
        if go.is_empty() {
            continue;
        }
        if a.shown.rendering {
            return Err("These settings can be changed when rendering is done.".into());
        }
        let demo = &list.job.demo;
        let old = (0..lists.len()).find(|i| lists[*i].as_ref().is_some_and(|l| l.fits(demo, settings)));
        let target = match old {
            Some(old) => lists[old].as_mut().expect("just found"),
            None => match new.iter().position(|l| l.fits(demo, settings)) {
                Some(known) => &mut new[known],
                None => {
                    let mut made = Made::new(demo, settings)?;
                    if stay.is_empty() && made.file.parent() == list.file.parent() {
                        made.file = list.file.clone();
                    }
                    new.push(made);
                    new.last_mut().expect("just added")
                }
            },
        };
        go.into_iter().try_for_each(|clip| target.take(clip))?;
        left.push((at, stay));
    }

    let grown = |at: &usize| lists[*at].as_ref().is_some_and(|l| l.job.clips.len() > a.jobs[*at].clips.len());
    let grown: Vec<_> = (0..lists.len()).filter(grown).collect();
    for list in grown.iter().filter_map(|at| lists[*at].as_ref()).chain(&new) {
        list.job.save(&list.file)?;
    }
    for at in grown {
        show_made(a, Some(at), lists[at].take().expect("only lists that were made grow"));
    }
    for (at, stay) in left.into_iter().rev() {
        a.shown.jobs[at].clips.retain(|c| stay.iter().any(|s| s.number == c.number));
        a.jobs[at].clips = stay;
        if !new.iter().any(|l| l.file == a.shown.jobs[at].file)
            && let Err(problem) = write_made(a, at)
        {
            a.shown.problem = Some(problem);
        }
        if a.jobs[at].clips.is_empty() {
            a.jobs.remove(at);
            a.shown.jobs.remove(at);
        }
    }
    new.into_iter().for_each(|list| show_made(a, None, list));
    Ok(())
}

fn update(a: &mut Inner, id: usize, number: usize, change: impl FnOnce(&mut ShownClip)) {
    let mut clips = a.shown.jobs.iter_mut().filter(|j| j.id == id).flat_map(|j| &mut j.clips);
    if let Some(clip) = clips.find(|c| c.number == number) {
        change(clip);
    }
}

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
    use fragfx_core::campath::{CameraView, Point};
    use fragfx_core::demo::samples::{Sample, Value::*};
    use fragfx_core::outputs::Format;

    fn new() -> (tempfile::TempDir, Arc<App>) {
        let folder = tempfile::tempdir().unwrap();
        let mut demo = vec![0; 1072];
        demo[..7].copy_from_slice(b"HL2DEMO");
        demo[1056..1060].copy_from_slice(&100f32.to_le_bytes());
        demo[1060..1064].copy_from_slice(&12800i32.to_le_bytes());
        fs::write(folder.path().join("ok.dem"), demo).unwrap();
        let app = start(folder.path());
        (folder, app)
    }

    fn start(folder: &Path) -> Arc<App> {
        let app = closed(folder);
        app.reopen();
        app
    }

    fn closed(folder: &Path) -> Arc<App> {
        App::new(folder.join("settings"), folder.join("game"), |_| {}, |_| {})
    }

    fn with_match() -> (tempfile::TempDir, Arc<App>) {
        let (folder, app) = new();
        let mut demo = Sample::new(40000);
        demo.player(0, 1, "kolt", 76561198000000001);
        demo.player(0, 2, "brisk", 76561198000000002);
        demo.event(0, "player_spawn", &[("userid", Number(1)), ("teamnum", Number(2))]);
        demo.event(0, "player_spawn", &[("userid", Number(2)), ("teamnum", Number(3))]);
        for (start, killer, kills) in [(1000, 1, 2), (20000, 2, 1)] {
            demo.event(start, "round_start", &[]);
            for kill in 0..kills {
                let values = [("userid", Number(3 - killer)), ("attacker", Number(killer)), ("weapon", Text("awp"))];
                demo.event(start + 5000 + kill * 100, "player_death", &values);
            }
            demo.event(start + 9000, "round_end", &[("winner", Number(killer + 1)), ("reason", Number(9))]);
        }
        fs::write(folder.path().join("match.dem"), demo.file()).unwrap();
        change_clips(&app, |c| c.folder = Some(folder.path().join("videos")));
        app.open(&[folder.path().join("match.dem")]);
        assert_eq!(problem(&app), "");
        (folder, app)
    }

    fn change_clips(app: &App, change: impl FnOnce(&mut ClipSettings)) {
        let mut clips = app.shown().settings.clips;
        change(&mut clips);
        app.change_settings(Map::from_iter([("clips".into(), serde_json::to_value(clips).unwrap())]));
    }

    fn saved(file: &Path) -> Vec<String> {
        let name = |c: &Clip| c.output.file_name().unwrap().to_string_lossy().into_owned();
        Job::load(file).unwrap().clips.iter().map(name).collect()
    }

    fn finish(app: &App, job: usize, clip: usize) {
        let output = app.lock().shown.jobs[job].clips[clip].output.clone();
        fs::write(output, "video").unwrap();
        app.change(|a| a.shown.jobs[job].clips[clip].state = ClipState::Ready);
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

        let (_, job) = app.change(next_job).unwrap();
        assert_eq!(job.clips.iter().map(|c| c.number).collect::<Vec<_>>(), [2, 3]);
        app.add_jobs(&[first]);
        assert!(problem(&app).contains("being rendered"), "{}", problem(&app));
    }

    #[test]
    fn a_clip_is_ready_only_with_all_its_layers() {
        let (folder, app) = new();
        let folder = folder.path();
        let file = write_job(folder, "a.json", &["1.mp4", "2.mp4", "3.mp4"]);
        let job = fs::read_to_string(&file).unwrap().replacen('{', r#"{"layers": ["world", "hud"], "#, 1);
        fs::write(&file, job).unwrap();
        for there in ["1.mp4", "1 world.mp4", "1 hud.mov", "2.mp4", "2 hud.mov"] {
            fs::write(folder.join(there), "").unwrap();
        }
        app.add_jobs(std::slice::from_ref(&file));
        let state = |name: &str, state| (name.to_string(), state);
        assert_eq!(
            states(&app)[0],
            [state("1.mp4", ClipState::Ready), state("2.mp4", ClipState::Failed), state("3.mp4", ClipState::Waiting)]
        );
        let note = app.shown().jobs[0].clips[1].note.clone().unwrap();
        assert!(note.starts_with("2.mp4 is already there"), "{note}");

        fs::remove_file(folder.join("2.mp4")).unwrap();
        app.add_jobs(std::slice::from_ref(&file));
        let note = app.shown().jobs[0].clips[1].note.clone().unwrap();
        assert!(note.starts_with("2 hud.mov is already there"), "{note}");
    }

    #[test]
    fn finished_clips_of_an_earlier_day_are_ready() {
        let (folder, app) = new();
        fs::write(folder.path().join("1.mp4"), "video").unwrap();
        app.add_jobs(&[write_job(folder.path(), "a.json", &["1.mp4", "2.mp4"])]);
        assert_eq!(states(&app)[0].iter().map(|c| c.1).collect::<Vec<_>>(), [ClipState::Ready, ClipState::Waiting]);

        let video = app.video(1, 1).unwrap();
        app.add_jobs(std::slice::from_ref(&video));
        assert_eq!(problem(&app), "");
        fs::remove_file(video).unwrap();
        assert!(app.video(1, 1).unwrap_err().contains("render it again"));
        assert_eq!(states(&app)[0][0].1, ClipState::Waiting);
    }

    #[test]
    fn an_interrupted_recording_is_reported_once() {
        let (folder, app) = new();
        let folder = folder.path();
        assert_eq!(problem(&app), "");
        let crash = |name: &str| {
            let files = folder.join(name).display().to_string();
            let note = format!("video {files}\npicture {files}.part-video\nmuxed {files}.part\n");
            fs::create_dir_all(folder.join("settings/recordings")).unwrap();
            fs::write(folder.join("settings/recordings/recording-1"), note).unwrap();
        };
        crash("lost.mp4");
        app.show_problem(Some("CS:GO gave up: no Steam".into()));
        app.look_at_game();
        let text = problem(&app);
        assert!(text.starts_with("CS:GO gave up: no Steam CS:GO ended") && text.contains("lost.mp4 is lost"), "{text}");
        app.show_problem(None);
        app.look_at_game();
        assert_eq!(problem(&app), "");

        crash("good.mp4");
        let ffmpeg = setup::find_ffmpeg().unwrap();
        let picture = folder.join("good.mp4.part-video");
        let source = ["-loglevel", "error", "-f", "lavfi", "-i", "testsrc=s=64x64:d=0.2", "-f", "mov"];
        assert!(std::process::Command::new(ffmpeg).args(source).arg(picture).status().unwrap().success());
        let app = start(folder);
        assert!(problem(&app).contains("good (recovered).mp4"), "{}", problem(&app));
        assert!(folder.join("good (recovered).mp4").is_file());
    }

    #[test]
    fn wrong_files_are_refused() {
        let (folder, app) = new();
        let folder = folder.path();
        app.add_jobs(&[folder.join("movie.mov")]);
        assert!(problem(&app).contains("neither a demo"));
        app.add_jobs(&[write_job(folder, "a.json", &["1.mp4"]), write_job(folder, "b.json", &["1.mp4"])]);
        assert!(problem(&app).contains("already in the list"));
        assert_eq!(states(&app).len(), 1);
    }

    #[test]
    fn demos_are_opened_and_remembered() {
        let (folder, app) = with_match();
        let m = app.match_data().unwrap();
        assert_eq!((m.kills.len(), m.rounds.last().unwrap().score), (3, [1, 1]));
        let recent = |app: &App| app.shown().settings.recent_demos.iter().map(|d| d.score).collect::<Vec<_>>();
        assert_eq!(recent(&start(folder.path())), [[1, 1]]);

        let id = app.shown().demo.unwrap().id;
        fs::write(folder.path().join("cs2.dem"), "PBDEMS2").unwrap();
        let job = write_job(folder.path(), "a.json", &["1.mp4"]);
        app.open(&[folder.path().join("cs2.dem"), job]);
        assert!(problem(&app).starts_with("cs2.dem: ") && problem(&app).contains("CS2"), "{}", problem(&app));
        assert_eq!((app.shown().demo.unwrap().id, app.shown().jobs.len(), app.shown().reading), (id, 1, None));

        fs::remove_file(folder.path().join("match.dem")).unwrap();
        app.open_recent(0);
        assert!(problem(&app).contains("no such file"), "{}", problem(&app));
        assert_eq!(recent(&app), [] as [[u32; 2]; 0]);
    }

    #[test]
    fn made_clips_are_saved_until_they_are_recorded() {
        let (folder, app) = with_match();
        let file = folder.path().join("videos/match/match.json");
        assert_eq!(app.make_clips(&[0, 1]), Ok(1));
        assert_eq!(app.make_clips(&[2]), Ok(1));
        assert_eq!(saved(&file), ["r01_kolt_2k.mov", "r02_brisk_1k.mov"]);
        assert_eq!(states(&app).len(), 1);

        let closed_early = closed(folder.path());
        change_clips(&closed_early, |c| c.slow = 2);
        let later = start(folder.path());
        assert_eq!(states(&later), states(&app));
        assert_eq!(later.shown().jobs[0].name, "match.dem");
        later.remove_clip(1, 1);
        assert_eq!(saved(&file), ["r02_brisk_1k.mov"]);
        later.remove_clip(1, 2);
        assert!(!file.exists());
        assert_eq!(start(folder.path()).shown().jobs.len(), 0);
    }

    #[test]
    fn layers_are_chosen_for_each_clip() {
        let (folder, app) = with_match();
        let layer = |kind: &str| Layer { kind: kind.into(), settings: Vec::new(), rules: Vec::new() };
        change_clips(&app, |c| c.layers = vec![layer("smoke")]);
        assert!(problem(&app).contains("Layers, number 1: unknown kind of layer 'smoke'"), "{}", problem(&app));
        change_clips(&app, |c| c.layers = vec![layer("world"), layer("players")]);
        assert_eq!((problem(&app), app.shown().drawings), (String::new(), 4));
        app.make_clips(&[0]).unwrap();
        change_clips(&app, |c| c.layers = Vec::new());
        app.make_clips(&[2]).unwrap();
        let layers = |app: &App| app.shown().jobs[0].clips.iter().map(|c| c.layers.len()).collect::<Vec<_>>();
        assert_eq!((layers(&app), app.shown().drawings), (vec![2, 0], 1));
        assert_eq!(layers(&start(folder.path())), [2, 0]);

        finish(&app, 0, 0);
        let videos = folder.path().join("videos/match");
        let map = videos.join("r01_kolt_1k world.mov");
        fs::write(&map, "").unwrap();
        let id = app.shown().jobs[0].id;
        assert_eq!(app.files(id, 1).unwrap(), [videos.join("r01_kolt_1k.mov"), map.clone()]);
        app.add_jobs(&[map]);
        assert_eq!(problem(&app), "");
    }

    #[test]
    fn settings_change_only_clips_that_wait() {
        let (folder, app) = with_match();
        let videos = folder.path().join("videos/match");
        let own = write_job(folder.path(), "own.json", &["own.mp4"]);
        app.add_jobs(std::slice::from_ref(&own));
        let written = fs::read(&own).unwrap();
        app.make_clips(&[0, 2]).unwrap();
        change_clips(&app, |c| c.preset = "h264".into());
        assert_eq!(saved(&videos.join("match.json")), ["r01_kolt_1k.mp4", "r02_brisk_1k.mp4"]);

        finish(&app, 1, 0);
        change_clips(&app, |c| c.fps = 30);
        assert_eq!(problem(&app), "");
        assert_eq!(saved(&videos.join("match.json")), ["r01_kolt_1k.mp4"]);
        assert_eq!(saved(&videos.join("match 2.json")), ["r02_brisk_1k.mp4"]);
        let shown = app.shown();
        assert_eq!(
            shown.jobs.iter().map(|j| (j.made, j.fps)).collect::<Vec<_>>(),
            [(false, 60), (true, 60), (true, 30)]
        );
        assert_eq!(shown.settings.unfinished, [videos.join("match 2.json")]);
        assert_eq!(fs::read(&own).unwrap(), written);

        change_clips(&app, |c| c.fps = 60);
        assert_eq!(saved(&videos.join("match.json")), ["r01_kolt_1k.mp4", "r02_brisk_1k.mp4"]);
        assert!(!videos.join("match 2.json").exists());
        let state = |name: &str, state| (name.to_string(), state);
        let made = [state("r01_kolt_1k.mp4", ClipState::Ready), state("r02_brisk_1k.mp4", ClipState::Waiting)];
        assert_eq!(states(&app)[1], made);
    }

    #[test]
    fn a_new_look_reaches_the_clips_that_wait() {
        let (folder, app) = with_match();
        let file = folder.path().join("videos/match/match.json");
        let looks = || Job::load(&file).unwrap().clips.into_iter().map(|c| c.look).collect::<Vec<_>>();
        app.make_clips(&[0, 2]).unwrap();
        assert_eq!(
            looks().iter().map(|l| (l.kills_of, l.keep_kills)).collect::<Vec<_>>(),
            [(Some(39734273), true), (Some(39734274), true)]
        );
        finish(&app, 0, 0);
        change_clips(&app, |c| (c.own_kills, c.mute) = (false, vec!["radio".into()]));
        change_clips(&app, |c| c.game_settings = "viewmodel_fov 68".into());
        let looks = looks();
        assert_eq!((looks[0].kills_of, looks[0].mute.len(), looks[0].game_settings.len()), (Some(39734273), 0, 0));
        assert_eq!((looks[1].kills_of, looks[1].mute.len(), looks[1].game_settings.len()), (None, 1, 1));

        change_clips(&app, |c| c.game_settings = "viewmodel_fov 68\nfov".into());
        assert!(problem(&app).contains("line 2"), "{}", problem(&app));
        assert_eq!(app.shown().settings.clips.game_settings, "viewmodel_fov 68");
        app.change(|a| a.shown.rendering = true);
        change_clips(&app, |c| c.keep_kills = false);
        assert!(problem(&app).contains("when rendering is done"));
    }

    #[test]
    fn formats_blur_and_sound_reach_the_clips_that_wait() {
        let (folder, app) = with_match();
        let file = folder.path().join("videos/match/match.json");
        let small = |options: &str| Format { name: "small".into(), ending: "mp4".into(), options: options.into() };
        app.make_clips(&[0, 2]).unwrap();
        finish(&app, 0, 0);
        let blur = Some(Blur { samples: 8, shutter: 180.0, trail: 0.0 });
        change_clips(&app, |c| (c.outputs.blur, c.outputs.sound) = (blur, "both".into()));
        assert_eq!((problem(&app), app.studio.shown().outputs.blur), (String::new(), blur));
        let clips = Job::load(&file).unwrap().clips;
        assert_eq!(clips.iter().map(|c| (c.blur, c.sound)).collect::<Vec<_>>(), [(None, "video"), (blur, "both")]);
        assert_eq!(app.shown().jobs[0].clips[1].files, ["r02_brisk_1k.mov", "r02_brisk_1k.wav"]);

        change_clips(&app, |c| c.outputs.own = vec![small("-c:v libx264 -crf 26")]);
        assert_eq!(app.shown().jobs.len(), 1);
        change_clips(&app, |c| c.preset = "prores,small".into());
        let files = |app: &App| {
            app.shown().jobs.iter().flat_map(|j| j.clips.clone()).map(|c| c.files.len()).collect::<Vec<_>>()
        };
        assert_eq!((problem(&app), files(&app)), (String::new(), vec![1, 3]));
        change_clips(&app, |c| c.outputs.own = vec![small("-c:v libx264 -f null")]);
        assert!(problem(&app).contains("The format small: "), "{}", problem(&app));
        change_clips(&app, |c| c.outputs.own.clear());
        assert!(problem(&app).contains("small"), "{}", problem(&app));
        assert_eq!(app.shown().settings.clips.outputs.own.len(), 1);
        let later = start(folder.path());
        assert_eq!((files(&later), later.studio.shown().outputs.blur), (vec![3], blur));
    }

    #[test]
    fn while_rendering_clips_are_added_but_not_changed() {
        let (_folder, app) = with_match();
        app.make_clips(&[0]).unwrap();
        app.change(|a| a.shown.rendering = true);
        let (id, _) = app.change(next_job).unwrap();
        change_clips(&app, |c| c.fps = 30);
        assert!(problem(&app).contains("when rendering is done"));
        assert_eq!(app.shown().settings.clips.fps, 60);
        change_clips(&app, |c| c.after = 1.0);
        assert_eq!(app.make_clips(&[2]), Ok(1));
        app.change(|a| update(a, id, 1, |c| c.state = ClipState::Ready));
        let (again, job) = app.change(next_job).unwrap();
        assert_eq!((again, job.clips.iter().map(|c| c.number).collect::<Vec<_>>()), (id, vec![2]));
    }

    #[test]
    fn a_folder_that_cannot_be_used_changes_nothing() {
        let (folder, app) = with_match();
        app.make_clips(&[0]).unwrap();
        let before = states(&app);
        fs::write(folder.path().join("file"), "").unwrap();
        change_clips(&app, |c| c.folder = Some(folder.path().join("file")));
        assert!(problem(&app).contains("cannot use the folder"), "{}", problem(&app));
        assert_eq!((states(&app), app.shown().settings.clips.folder), (before, Some(folder.path().join("videos"))));
        app.choose_clip_folder(Path::new("/"));
        assert!(problem(&app).contains("cannot save files in /"));
    }

    #[test]
    fn a_range_with_the_camera_path_becomes_a_clip() {
        let (_folder, app) = with_match();
        let view = CameraView { position: [1.5, 0.1, -3.0], angles: [0.0; 3], fov: 90.0 };
        let point = |tick: i32| Point { tick: tick.into(), view: view.clone(), selected: false };
        let through = |points: &[Point]| CameraPath { points: points.to_vec(), ..CameraPath::default() };
        let path = |app: &App| match &app.lock().jobs[0].clips[0].view {
            View::Path(path) => path.points.clone(),
            View::Player(_) => vec![],
        };
        assert!(app.use_as_clip(true).unwrap_err().contains("Mark the start"));
        app.studio.set_range(Some([6000, 7000]));
        app.studio.set_path(&through(&[point(6000)]), 1).unwrap();
        assert!(app.use_as_clip(true).unwrap_err().contains("two points"));
        assert!(app.use_as_clip(false).unwrap_err().contains("player's view"));
        assert!(app.shown().jobs.is_empty());

        app.studio.set_path(&through(&[point(6000), point(7000)]), 2).unwrap();
        app.use_as_clip(true).unwrap();
        app.studio.set_path(&through(&[point(6000), point(6500)]), 3).unwrap();
        assert_eq!(path(&app), [point(6000), point(7000)]);
        app.use_as_clip(true).unwrap();
        app.make_clips(&[0]).unwrap();
        let file = app.shown().jobs[0].file.clone();
        assert_eq!(saved(&file), ["r01_camera.mov", "r01_camera 2.mov", "r01_kolt_1k.mov"]);

        change_clips(&app, |c| c.fps = 30);
        assert_eq!(path(&app), [point(6000), point(7000)]);
    }
}

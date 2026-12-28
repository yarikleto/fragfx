use crate::campath::{self, CameraPath, Clock, Views};
use crate::demo::Demo;
use crate::job::{self, Look};
use crate::killrules::{self, Options};
use crate::layers::{self, Layer};
use crate::outputs::Choices;
use crate::platform::{self, Connection};
use serde::{Deserialize, Serialize};
use serde_json::{Value, json};
use std::collections::{BTreeMap, HashMap};
use std::io::{ErrorKind, Read, Write};
use std::path::{Path, PathBuf};
use std::sync::{Arc, Condvar, Mutex, MutexGuard, Weak};
use std::thread;
use std::time::{Duration, Instant};

const TRY_AGAIN: Duration = Duration::from_millis(500);
const SILENCE: Duration = Duration::from_millis(2500);
const ANSWER: Duration = Duration::from_secs(5);
const FLIGHT_FILE: &str = "camera.json";
const LAYERS_FILE: &str = "layers.json";
const EFFECT_FOLDERS_FILE: &str = "effect-folders.json";
const MOST_UNDO: usize = 200;

#[derive(Serialize, Deserialize, Clone, Default, PartialEq, Debug)]
#[serde(rename_all = "camelCase")]
pub struct GameState {
    pub playing: bool,
    pub tick: i64,
    pub total: i64,
    pub paused: bool,
    pub moving: bool,
    pub camera: String,
    pub position: [f64; 3],
    pub angles: [f64; 3],
    pub fov: f64,
    pub speed: f64,
    pub start: i64,
    pub rate: f64,
    pub drawing: Drawing,
    pub watched: String,
    pub hud: String,
    pub kills: String,
    pub keep: bool,
    pub mark: String,
    pub kill_seconds: f64,
    pub own_kill_seconds: f64,
    pub rules: Vec<Options>,
    pub numbers: String,
    pub muted: Vec<String>,
    pub muted_names: Vec<String>,
    pub layers: Vec<Layer>,
    pub shown_layer: String,
    pub drawings: usize,
    pub recording: String,
    pub seconds: f64,
    pub outputs: Choices,
    pub variables: String,
    pub picking: bool,
}

#[derive(Serialize, Deserialize, Clone, Default, PartialEq, Debug)]
#[serde(default)]
pub struct Hit {
    pub part: String,
    pub material: String,
    pub group: String,
    pub shader: String,
    pub model: String,
    pub player: Option<String>,
    pub name: Option<String>,
}

#[derive(Serialize, Clone, PartialEq, Debug)]
pub struct Picked {
    pub layer: String,
    pub hits: Vec<Hit>,
}

#[derive(Serialize, Deserialize, Clone, Default, PartialEq, Debug)]
pub struct Drawing {
    pub on: bool,
    pub axes: bool,
    pub cameras: bool,
    pub numbers: f64,
}

impl GameState {
    #[allow(clippy::cast_precision_loss)]
    fn clock(&self) -> Option<Clock> {
        let known = self.playing && self.start >= 0 && self.rate > 0.0;
        known.then(|| Clock { zero: self.start as f64 / self.rate, rate: self.rate })
    }

    pub fn look(&self) -> Option<Look> {
        let seconds = |seconds: f64| Some(seconds).filter(|s| *s > 0.0);
        let look = Look {
            hud: job::hud(&self.hud).ok()?,
            kills_of: job::account(&self.kills),
            keep_kills: self.keep,
            mark_kills_of: job::account(&self.mark),
            kill_seconds: seconds(self.kill_seconds),
            own_kill_seconds: seconds(self.own_kill_seconds),
            kill_rules: self.rules.clone(),
            mute: self.sounds()?,
            mute_sounds: self.muted_names.clone(),
            layers: self.layers.clone(),
            ..Look::default()
        };
        Some(look.fitting())
    }

    fn sounds(&self) -> Option<Vec<&'static str>> {
        job::sounds(&self.muted.iter().map(String::as_str).collect::<Vec<_>>()).ok()
    }
}

#[derive(Serialize, Deserialize, Clone, PartialEq, Debug)]
pub struct Recorded {
    pub seconds: f64,
    pub problem: Option<String>,
    pub files: Vec<PathBuf>,
}

#[derive(Serialize, Clone, Copy, Default, PartialEq, Debug)]
#[serde(rename_all = "camelCase")]
pub enum Link {
    #[default]
    None,
    OtherVersion,
    On,
}

#[derive(Serialize, Clone, Default, PartialEq, Debug)]
#[serde(rename_all = "camelCase")]
pub struct Shown {
    pub link: Link,
    pub busy: bool,
    pub right_demo: bool,
    pub cannot_open: bool,
    pub game: GameState,
    pub path: CameraPath,
    pub views: Views,
    pub flight: Value,
    pub range: Option<[i64; 2]>,
    pub can_undo: bool,
    pub recorded: Option<Recorded>,
    pub kills: Value,
    pub sounds: Value,
    pub picked: Option<Picked>,
    pub effects: Value,
    pub effect_folders: Vec<String>,
    pub outputs: Choices,
}

#[derive(Serialize, Deserialize, Default)]
struct Kept {
    #[serde(flatten)]
    path: CameraPath,
    range: Option<[i64; 2]>,
}

struct Open {
    demo: Demo,
    target: Option<i64>,
}

#[derive(Default)]
struct Inner {
    shown: Shown,
    connection: Option<Connection>,
    heard: Option<Instant>,
    next_line: u64,
    path_line: u64,
    move_line: u64,
    last_answer: u64,
    play_on: bool,
    game_path: Option<(CameraPath, i64)>,
    game_views: Option<(String, Views)>,
    flight_line: u64,
    views_line: u64,
    layers_line: u64,
    folders_line: u64,
    outputs_line: u64,
    layers_refused: bool,
    layers: Vec<Layer>,
    picks_in: Option<String>,
    pick_line: u64,
    flight: BTreeMap<String, String>,
    settled: bool,
    views_settled: bool,
    answers: HashMap<u64, Option<String>>,
    past: Vec<CameraPath>,
    step: Option<u64>,
    open: Option<Open>,
    opening: bool,
}

type OnChange = Box<dyn Fn(&Shown) + Send + Sync>;
type OnRecordKey = Box<dyn Fn() + Send + Sync>;

pub struct Studio {
    address: PathBuf,
    folder: PathBuf,
    inner: Mutex<Inner>,
    answered: Condvar,
    on_change: OnChange,
    on_record_key: OnRecordKey,
}

pub fn address() -> PathBuf {
    platform::control_address()
}

impl Studio {
    pub fn new(
        address: PathBuf,
        folder: &Path,
        on_change: impl Fn(&Shown) + Send + Sync + 'static,
        on_record_key: impl Fn() + Send + Sync + 'static,
    ) -> Arc<Studio> {
        let flight = std::fs::read(folder.join(FLIGHT_FILE)).unwrap_or_default();
        let mut inner = Inner {
            flight: serde_json::from_slice(&flight).unwrap_or_default(),
            layers: read(&folder.join(LAYERS_FILE), |text| serde_json::from_slice(text).ok()),
            ..Inner::default()
        };
        inner.shown.effect_folders = read(&folder.join(EFFECT_FOLDERS_FILE), |text| serde_json::from_slice(text).ok());
        let studio = Arc::new(Studio {
            address,
            folder: folder.into(),
            inner: Mutex::new(inner),
            answered: Condvar::new(),
            on_change: Box::new(on_change),
            on_record_key: Box::new(on_record_key),
        });
        let weak = Arc::downgrade(&studio);
        thread::spawn(move || Studio::stay_connected(&weak));
        studio
    }

    fn lock(&self) -> MutexGuard<'_, Inner> {
        self.inner.lock().unwrap_or_else(|broken| broken.into_inner())
    }

    fn change<T>(&self, change: impl FnOnce(&mut Inner) -> T) -> T {
        let mut inner = self.lock();
        let before = inner.shown.clone();
        let result = change(&mut inner);
        inner.shown.can_undo = !inner.past.is_empty();
        inner.shown.right_demo =
            inner.link_is_on() && inner.shown.game.playing && inner.shown.game.total == inner.ticks();
        if inner.shown != before {
            if (&inner.shown.path, inner.shown.range) != (&before.path, before.range) {
                self.keep(&inner);
            }
            if inner.shown.views != before.views {
                self.keep_views(&inner);
            }
            (self.on_change)(&inner.shown);
        }
        result
    }

    pub fn shown(&self) -> Shown {
        self.lock().shown.clone()
    }

    fn stay_connected(weak: &Weak<Studio>) {
        while let Some(studio) = weak.upgrade() {
            if let Ok(connection) = platform::connect(&studio.address)
                && let Ok(writer) = connection.try_clone()
                && connection.set_read_timeout(Some(TRY_AGAIN)).is_ok()
            {
                studio.change(|s| (s.connection, s.heard) = (Some(writer), Some(Instant::now())));
                drop(studio);
                Studio::listen(weak, connection);
                let Some(studio) = weak.upgrade() else { return };
                studio.change(Inner::lost);
                studio.answered.notify_all();
            }
            thread::sleep(TRY_AGAIN);
        }
    }

    fn listen(weak: &Weak<Studio>, mut connection: Connection) {
        let mut text = Vec::new();
        let mut part = [0; 65536];
        loop {
            let read = connection.read(&mut part);
            let Some(studio) = weak.upgrade() else { return };
            match read {
                Ok(0) => return,
                Ok(size) => text.extend_from_slice(&part[..size]),
                Err(e) if matches!(e.kind(), ErrorKind::WouldBlock | ErrorKind::TimedOut) => {
                    studio.change(|s| s.shown.busy = s.heard.is_some_and(|heard| heard.elapsed() > SILENCE));
                    continue;
                }
                Err(e) if e.kind() == ErrorKind::Interrupted => continue,
                Err(_) => return,
            }
            while let Some(end) = text.iter().position(|b| *b == b'\n') {
                let line: Vec<u8> = text.drain(..=end).collect();
                if let Ok(Value::Object(message)) = serde_json::from_slice(&line) {
                    for (kind, value) in &message {
                        studio.hear(kind, value, &message);
                    }
                }
            }
        }
    }

    fn hear(&self, kind: &str, value: &Value, message: &serde_json::Map<String, Value>) {
        if kind == "key" {
            return (self.on_record_key)();
        }
        self.change(|s| {
            (s.heard, s.shown.busy) = (Some(Instant::now()), false);
            match kind {
                "hello" if value == crate::VERSION => {
                    s.shown.link = Link::On;
                    s.send_flight();
                    if !s.shown.effect_folders.is_empty() {
                        let folders = format!("@effect-folders {}", s.shown.effect_folders.join("|"));
                        s.folders_line = s.send(&folders).unwrap_or_default();
                    }
                    if s.shown.outputs != Choices::default() {
                        drop(s.send_outputs());
                    }
                    if !s.layers.is_empty() {
                        let kept = format!("@kept-layers {}", layers::all_words(&s.layers, "|"));
                        s.layers_line = s.send(&kept).unwrap_or_default();
                    }
                }
                "hello" => s.shown.link = Link::OtherVersion,
                _ if !s.link_is_on() => {}
                "effects" => {
                    s.shown.effects = value["layers"].clone();
                    if s.last_answer >= s.folders_line
                        && let Ok(folders) = Vec::deserialize(&value["folders"])
                        && s.shown.effect_folders != folders
                    {
                        s.shown.effect_folders = folders;
                        write(&self.folder.join(EFFECT_FOLDERS_FILE), &json!(s.shown.effect_folders));
                    }
                }
                "state" => {
                    if let Ok(mut state) = GameState::deserialize(value) {
                        state.moving |= s.last_answer < s.move_line;
                        s.settled &= !state.playing || state.total == s.ticks();
                        s.layers_refused &= state.layers.is_empty();
                        if s.last_answer >= s.layers_line && !s.layers_refused && s.layers != state.layers {
                            s.layers = state.layers.clone();
                            write(&self.folder.join(LAYERS_FILE), &json!(s.layers));
                        }
                        if s.last_answer >= s.outputs_line && s.shown.outputs != state.outputs {
                            s.shown.outputs = state.outputs.clone();
                        }
                        if !state.picking && s.last_answer >= s.pick_line {
                            s.picks_in = None;
                        }
                        s.shown.game = state;
                        s.follow();
                    }
                }
                "path" => {
                    let line = message.get("from").and_then(Value::as_u64).unwrap_or(0);
                    let demo = message.get("demo").and_then(Value::as_i64).unwrap_or(0);
                    if let Ok(path) = CameraPath::deserialize(value) {
                        s.path_from_game(path, line, demo);
                    }
                }
                "answer" => {
                    let problem = message.get("problem").and_then(Value::as_str).map(Into::into);
                    s.last_answer = value.as_u64().unwrap_or(0);
                    s.layers_refused |= s.last_answer == s.layers_line && problem.is_some();
                    if let Some(answer) = s.answers.get_mut(&s.last_answer) {
                        *answer = Some(problem.unwrap_or_default());
                    }
                }
                "flight" if s.last_answer >= s.flight_line => {
                    s.shown.flight = value.clone();
                    let flight = unusual(value);
                    if flight != s.flight {
                        self.keep_flight(&flight);
                        s.flight = flight;
                    }
                }
                "views" if s.last_answer >= s.views_line => {
                    if let Ok(views) = Views::deserialize(value) {
                        let map = message.get("map").and_then(Value::as_str).unwrap_or_default();
                        s.views_settled &= s.is_our_map(map);
                        s.game_views = Some((map.into(), views.clone()));
                        if s.views_settled {
                            s.shown.views = views;
                        }
                        s.follow();
                    }
                }
                "kills" => s.shown.kills = value.clone(),
                "sounds" => s.shown.sounds = value.clone(),
                "picked" => {
                    if let (Some(layer), Ok(hits)) = (s.picks_in.take(), Vec::deserialize(value)) {
                        s.shown.picked = Some(Picked { layer, hits });
                    }
                }
                "recorded" => s.shown.recorded = Recorded::deserialize(value).ok(),
                _ => {}
            }
        });
        self.answered.notify_all();
    }

    fn ask(&self, command: &str) -> Result<(), String> {
        let line = self.change(|s| {
            let line = s.send(command)?;
            s.answers.insert(line, None);
            Ok::<_, String>(line)
        })?;
        self.wait_for(line)
    }

    fn wait_for(&self, line: u64) -> Result<(), String> {
        let mut inner = self.lock();
        let began = Instant::now();
        loop {
            if let Some(Some(problem)) = inner.answers.get(&line).cloned() {
                inner.answers.remove(&line);
                return if problem.is_empty() { Ok(()) } else { Err(problem) };
            }
            if inner.connection.is_none() || began.elapsed() > ANSWER {
                inner.answers.remove(&line);
                return Err("CS:GO does not answer. It may still be loading.".into());
            }
            inner = self.answered.wait_timeout(inner, TRY_AGAIN).unwrap_or_else(|broken| broken.into_inner()).0;
        }
    }

    pub fn set_demo(&self, demo: Option<&Demo>) {
        self.change(|s| {
            if s.open.as_ref().map(|o| &o.demo.path) == demo.map(|d| &d.path) {
                return;
            }
            s.open = demo.map(|d| Open { demo: d.clone(), target: None });
            (s.opening, s.settled, s.views_settled, s.shown.cannot_open) = (false, false, false, false);
            let kept = demo.map_or_else(Kept::default, |d| self.kept(d));
            (s.shown.path, s.shown.range) = (kept.path, kept.range);
            s.shown.views = demo.map_or_else(Views::new, |d| self.kept_views(d));
            (s.past, s.step) = (Vec::new(), None);
            s.follow();
        });
    }

    pub fn open_at(&self, tick: i64) -> Result<(), String> {
        self.change(|s| {
            let tick = tick.max(1);
            s.open.as_mut().ok_or("no demo is open")?.target = Some(tick);
            s.shown.cannot_open = false;
            if s.link_is_on() { s.go_or_load() } else { Ok(()) }
        })
    }

    pub fn play(&self, on: bool) -> Result<(), String> {
        self.change(|s| s.send(if on { "demo_resume" } else { "demo_pause" }).map(drop))
    }

    pub fn jump(&self, tick: i64) -> Result<(), String> {
        self.change(|s| {
            if !s.shown.game.moving {
                s.play_on = !s.shown.game.paused;
            }
            s.move_to(&format!("@jump {} {}", tick.clamp(1, s.ticks().max(1)), i32::from(s.play_on)))
        })
    }

    pub fn camera(&self, on: bool) -> Result<(), String> {
        self.ask(if on { "afx_cam on" } else { "afx_cam off" })
    }

    pub fn set_camera(&self, setting: CameraSetting, value: f64) -> Result<(), String> {
        let name = match setting {
            CameraSetting::Fov => "fov",
            CameraSetting::Roll => "roll",
            CameraSetting::Speed => "speed",
        };
        self.ask(&format!("afx_cam {name} {value}"))
    }

    pub fn hud(&self, choice: &str) -> Result<(), String> {
        self.ask(&format!("afx_hud {}", job::hud(choice)?))
    }

    pub fn kills_of(&self, player: Option<&str>) -> Result<(), String> {
        let Some(player) = player else { return self.ask("afx_killfeed all") };
        let account = job::account(player).ok_or("Bots cannot be chosen.")?;
        self.ask(&format!("afx_killfeed player {}", job::steam_id(account)))
    }

    pub fn set_layers(&self, layers: &[Layer]) -> Result<(), String> {
        layers::check(layers).map_err(|e| format!("Layers, {e}."))?;
        let layers = layers::for_player(layers, layers::WATCHED);
        self.ask(&format!("@layers {}", layers::all_words(&layers, "|")))?;
        self.change(|s| {
            s.shown.game.drawings = layers::drawings(&layers);
            s.shown.game.layers = layers;
        });
        Ok(())
    }

    pub fn set_effect_folders(&self, folders: &[String]) -> Result<(), String> {
        if folders.iter().any(|folder| folder.contains(['|', '"', '\n', '\r'])) {
            return Err("The names of these folders must not contain quotes, | or line breaks.".into());
        }
        if layers::are_too_many_folders(folders) {
            return Err("These are too many folders with effects. Remove one that you do not need.".into());
        }
        if self.shown().link == Link::On {
            self.ask(&format!("@effect-folders {}", folders.join("|")))?;
        }
        self.change(|s| s.shown.effect_folders = folders.to_vec());
        write(&self.folder.join(EFFECT_FOLDERS_FILE), &json!(folders));
        Ok(())
    }

    pub fn set_outputs(&self, outputs: &Choices) -> Result<(), String> {
        outputs.line()?;
        let line = self.change(|s| {
            s.shown.outputs = outputs.clone();
            if !s.link_is_on() {
                return Ok(None);
            }
            let line = s.send_outputs()?;
            s.answers.insert(line, None);
            Ok::<_, String>(Some(line))
        })?;
        line.map_or(Ok(()), |line| self.wait_for(line))
    }

    pub fn save_effects(&self, layer: &str, file: &Path) -> Result<(), String> {
        self.ask(&format!("@save-effects \"{layer}\" \"{}\"", file.display()))
    }

    pub fn show_layer(&self, name: &str) -> Result<(), String> {
        self.ask(&format!("afx_layer show \"{name}\""))
    }

    pub fn pick(&self, layer: &str, on: bool) -> Result<(), String> {
        if !on {
            self.change(|s| s.picks_in = None);
            return self.ask("@pick 0");
        }
        self.show_layer(layer)?;
        self.change(|s| {
            (s.shown.picked, s.picks_in) = (None, Some(layer.into()));
            s.pick_line = s.next_line + 1;
        });
        self.ask("@pick 1").inspect_err(|_| self.change(|s| s.picks_in = None))
    }

    pub fn set_variables(&self, variables: &str) -> Result<(), String> {
        self.ask(&format!("@variables {variables}"))
    }

    pub fn keep_kills(&self, on: bool) -> Result<(), String> {
        self.ask(if on { "afx_killfeed keep on" } else { "afx_killfeed keep off" })
    }

    pub fn mute(&self, sounds: &[String]) -> Result<(), String> {
        let sounds = job::sounds(&sounds.iter().map(String::as_str).collect::<Vec<_>>())?;
        self.ask(&format!("afx_mute {}", if sounds.is_empty() { "none".into() } else { sounds.join(" ") }))
    }

    pub fn watch(&self, kills: bool, sounds: bool) -> Result<(), String> {
        let connected = self.change(|s| {
            if !kills {
                s.shown.kills = Value::Null;
            }
            if !sounds {
                s.shown.sounds = Value::Null;
            }
            s.link_is_on()
        });
        if !connected && !kills && !sounds {
            return Ok(());
        }
        self.ask(&format!("@watch {} {}", i32::from(kills), i32::from(sounds)))
    }

    pub fn mark_kills_of(&self, player: Option<&str>) -> Result<(), String> {
        let Some(player) = player else { return self.ask("afx_killfeed mark none") };
        let account = job::account(player).ok_or("Bots cannot be chosen.")?;
        self.ask(&format!("afx_killfeed mark {}", job::steam_id(account)))
    }

    pub fn kill_seconds(&self, own: bool, seconds: Option<f64>) -> Result<(), String> {
        let name = if own { "own-seconds" } else { "seconds" };
        self.ask(&format!("afx_killfeed {name} {}", seconds.map_or("default".into(), |s| s.to_string())))
    }

    pub fn kill_numbers(&self, choice: &str) -> Result<(), String> {
        self.ask(&format!("afx_killfeed numbers {}", if ["on", "only"].contains(&choice) { choice } else { "off" }))
    }

    pub fn set_kill_rule(&self, position: Option<usize>, rule: &Options) -> Result<(), String> {
        let rule = killrules::checked(rule, false)?;
        let words = killrules::words(&rule);
        let Some(position) = position else { return self.ask(&format!("afx_killfeed rule add {words}")) };
        let old = self.lock().shown.game.rules.get(position).cloned().unwrap_or_default();
        let gone = old.iter().filter(|(name, _)| !rule.iter().any(|(kept, _)| kept == name));
        let gone: String = gone.map(|(name, _)| format!(" -{name}")).collect();
        self.ask(&format!("afx_killfeed rule edit {} {words}{gone}", position + 1))
    }

    pub fn move_kill_rule(&self, from: usize, to: usize) -> Result<(), String> {
        self.ask(&format!("afx_killfeed rule move {} {}", from + 1, to + 1))
    }

    pub fn remove_kill_rule(&self, position: Option<usize>) -> Result<(), String> {
        self.ask(&position.map_or("afx_killfeed rule clear".into(), |p| format!("afx_killfeed rule remove {}", p + 1)))
    }

    pub fn show_fake_kill(&self, kill: &Options) -> Result<(), String> {
        self.ask(&format!("afx_killfeed fake {}", killrules::words(&killrules::checked(kill, true)?)))
    }

    pub fn mute_sound(&self, name: &str, on: bool) -> Result<(), String> {
        if !killrules::is_sound_name(name) {
            return Err("This is not a part of the name of a sound.".into());
        }
        self.ask(&format!("afx_mute {} \"{name}\"", if on { "add" } else { "remove" }))
    }

    pub fn path_command(&self, words: &str) -> Result<(), String> {
        self.ask(&format!("afx_path {words}"))
    }

    pub fn camera_command(&self, words: &str) -> Result<(), String> {
        self.ask(&format!("afx_cam {words}"))
    }

    pub fn save_views(&self, file: &Path) -> Result<(), String> {
        let views = self.lock().shown.views.clone();
        if views.is_empty() {
            return Err("There are no stored views.".into());
        }
        campath::save_views(&views, file)
    }

    pub fn open_views(&self, file: &Path) -> Result<(), String> {
        let views = campath::load_views(file)?;
        self.change(|s| {
            s.shown.views.extend(views);
            if s.views_settled { s.send_views() } else { Ok(()) }
        })
    }

    pub fn add_point(&self) -> Result<(), String> {
        self.ask("afx_path add")
    }

    pub fn set_path(&self, path: &CameraPath, step: u64) -> Result<(), String> {
        let path = checked(path)?;
        self.change(|s| {
            if s.step != Some(step) && s.differs(&path) {
                s.remember();
                s.step = Some(step);
            }
            s.set_path(path)
        })
    }

    pub fn undo(&self) -> Result<(), String> {
        self.change(|s| match s.past.pop() {
            Some(path) => {
                s.step = None;
                s.set_path(path)
            }
            None => Ok(()),
        })
    }

    pub fn show_point(&self, position: usize) -> Result<(), String> {
        self.ask(&format!("@show {}", position + 1))
    }

    pub fn play_path(&self, on: bool) -> Result<(), String> {
        self.ask(if on { "@play" } else { "@stop" })
    }

    pub fn save_path(&self, file: &Path) -> Result<(), String> {
        let shown = self.shown();
        campath::save(&shown.path, file, shown.clock())
    }

    pub fn open_path(&self, file: &Path) -> Result<(), String> {
        let path = campath::load(file, self.shown().clock())?;
        self.change(|s| {
            s.remember();
            s.set_path(path)
        })
    }

    pub fn set_range(&self, range: Option<[i64; 2]>) {
        self.change(|s| s.shown.range = range.filter(|[start, end]| start < end));
    }

    pub fn record(&self, file: &Path, fps: i64, slow: i64, preset: &str, crf: Option<i64>) -> Result<(), String> {
        self.change(|s| s.shown.recorded = None);
        self.ask(&format!("@record {fps} {slow} {preset} {} {}", crf.unwrap_or(0), file.display()))
    }

    pub fn stop_recording(&self) -> Result<(), String> {
        self.ask("afx_record stop")
    }

    pub fn quit_game(&self) -> bool {
        self.change(|s| s.send("quit").is_ok())
    }

    fn file(&self, demo: &Demo) -> PathBuf {
        let name = demo.path.file_stem().unwrap_or_default().to_string_lossy();
        self.folder.join("paths").join(format!("{name} {}.json", demo.ticks))
    }

    fn kept(&self, demo: &Demo) -> Kept {
        read(&self.file(demo), |text| {
            let kept: Kept = serde_json::from_slice(text).ok()?;
            Some(Kept { path: checked(&kept.path).ok()?, ..kept })
        })
    }

    fn keep(&self, inner: &Inner) {
        let Some(open) = &inner.open else { return };
        let kept = json!(Kept { path: inner.shown.path.clone(), range: inner.shown.range });
        write(&self.file(&open.demo), &kept);
    }

    fn views_file(&self, demo: &Demo) -> PathBuf {
        self.folder.join("views").join(format!("{}.json", demo.map.replace(['/', '\\'], " ")))
    }

    fn kept_views(&self, demo: &Demo) -> Views {
        read(&self.views_file(demo), |text| campath::parse_views(text).ok())
    }

    fn keep_views(&self, inner: &Inner) {
        let Some(open) = &inner.open else { return };
        write(&self.views_file(&open.demo), &campath::views_to_json(&inner.shown.views));
    }

    fn keep_flight(&self, flight: &BTreeMap<String, String>) {
        write(&self.folder.join(FLIGHT_FILE), &json!(flight));
    }
}

#[derive(Deserialize, Clone, Copy)]
#[serde(rename_all = "lowercase")]
pub enum CameraSetting {
    Fov,
    Roll,
    Speed,
}

fn checked(path: &CameraPath) -> Result<CameraPath, String> {
    campath::parse(campath::to_json(path).to_string().as_bytes(), 0, None)
}

fn short_map(demo: &Demo) -> &str {
    demo.map.rsplit(['/', '\\']).next().unwrap_or_default()
}

fn read<T: Default>(file: &Path, understand: impl FnOnce(&[u8]) -> Option<T>) -> T {
    let Ok(text) = std::fs::read(file) else { return T::default() };
    understand(&text).unwrap_or_else(|| {
        let _ = std::fs::rename(file, file.with_extension("unreadable.json"));
        T::default()
    })
}

fn write(file: &Path, content: &Value) {
    if let Some(folder) = file.parent() {
        let _ = std::fs::create_dir_all(folder);
    }
    let _ = crate::replace_file(file, &format!("{content}\n"));
}

fn unusual(flight: &Value) -> BTreeMap<String, String> {
    let changed = flight.as_array().into_iter().flatten().filter(|s| s["usual"] == false);
    changed.filter_map(|s| Some((s["name"].as_str()?.into(), s["value"].as_str()?.into()))).collect()
}

impl Shown {
    fn clock(&self) -> Option<Clock> {
        self.game.clock().filter(|_| self.right_demo)
    }
}

impl Inner {
    fn link_is_on(&self) -> bool {
        self.shown.link == Link::On
    }

    fn is_our_map(&self, map: &str) -> bool {
        self.open.as_ref().is_some_and(|o| short_map(&o.demo) == map)
    }

    fn ticks(&self) -> i64 {
        self.open.as_ref().map_or(0, |o| o.demo.ticks)
    }

    fn lost(&mut self) {
        (self.connection, self.heard) = (None, None);
        (self.shown.link, self.shown.busy, self.shown.game) = (Link::None, false, GameState::default());
        (self.shown.kills, self.shown.sounds) = (Value::Null, Value::Null);
        (self.shown.picked, self.picks_in) = (None, None);
        (self.opening, self.settled, self.game_path) = (false, false, None);
        (self.views_settled, self.game_views, self.shown.flight) = (false, None, Value::Null);
        (self.flight_line, self.views_line, self.layers_line, self.pick_line) = (0, 0, 0, 0);
        (self.folders_line, self.shown.effects) = (0, Value::Null);
        self.layers_refused = false;
        (self.next_line, self.path_line, self.move_line, self.last_answer) = (0, 0, 0, 0);
    }

    fn move_to(&mut self, command: &str) -> Result<(), String> {
        self.move_line = self.send(command)?;
        self.shown.game.moving = true;
        Ok(())
    }

    fn send_outputs(&mut self) -> Result<u64, String> {
        let line = self.shown.outputs.line()?;
        self.outputs_line = self.send(&format!("@outputs {line}"))?;
        Ok(self.outputs_line)
    }

    fn send(&mut self, command: &str) -> Result<u64, String> {
        if !self.link_is_on() {
            return Err("CS:GO is not connected.".into());
        }
        if command.contains(['\n', '\r']) {
            return Err("Names with line breaks cannot be used.".into());
        }
        self.next_line += 1;
        let text = format!("{} {command}\n", self.next_line);
        let connection = self.connection.as_mut().ok_or("CS:GO is not connected.")?;
        connection.write_all(text.as_bytes()).map_err(|e| format!("CS:GO cannot be reached: {e}"))?;
        Ok(self.next_line)
    }

    fn go_or_load(&mut self) -> Result<(), String> {
        let Some(open) = &self.open else { return Ok(()) };
        let game = &self.shown.game;
        if game.playing && game.total == open.demo.ticks {
            let target = self.open.as_mut().and_then(|o| o.target.take());
            self.play_on = false;
            return target.map_or(Ok(()), |tick| self.move_to(&format!("@jump {tick} 0")));
        }
        if self.opening {
            return Ok(());
        }
        let command = format!("@open {}", open.demo.path.display());
        (self.opening, self.settled, self.views_settled) = (true, false, false);
        self.move_to(&command)
    }

    fn follow(&mut self) {
        let Some(open) = &self.open else { return };
        let game = &self.shown.game;
        if !self.link_is_on() || game.moving {
            return;
        }
        let wanted = open.target.is_some();
        if game.playing && game.total == open.demo.ticks {
            self.opening = false;
            self.settle();
            if wanted {
                let _ = self.go_or_load();
            }
        } else if std::mem::take(&mut self.opening) {
            self.shown.cannot_open = true;
            self.open.iter_mut().for_each(|o| o.target = None);
        } else if wanted {
            let _ = self.go_or_load();
        }
    }

    fn settle(&mut self) {
        if !self.settled
            && let Some((path, demo)) = self.game_path.clone()
        {
            self.settled = true;
            let of_another_demo = demo != 0 && demo != self.ticks();
            if path.points.is_empty() || of_another_demo && !self.shown.path.points.is_empty() {
                let _ = self.send_path();
            } else {
                self.take_path(path);
            }
        }
        if !self.views_settled
            && let Some((map, views)) = self.game_views.clone()
            && self.is_our_map(&map)
        {
            self.views_settled = true;
            self.shown.views.extend(views.clone());
            if self.shown.views != views {
                let _ = self.send_views();
            }
        }
    }

    fn differs(&self, path: &CameraPath) -> bool {
        path.unselected() != self.shown.path.unselected()
    }

    fn take_path(&mut self, path: CameraPath) {
        if self.differs(&path) {
            self.remember();
        }
        self.shown.path = path;
    }

    fn remember(&mut self) {
        self.past.push(self.shown.path.clone());
        if self.past.len() > MOST_UNDO {
            self.past.remove(0);
        }
        self.step = None;
    }

    fn set_path(&mut self, path: CameraPath) -> Result<(), String> {
        self.shown.path = path;
        if self.link_is_on() { self.send_path() } else { Ok(()) }
    }

    fn send_path(&mut self) -> Result<(), String> {
        let command = format!("@path {}", campath::to_json(&self.shown.path));
        self.path_line = self.send(&command)?;
        Ok(())
    }

    fn send_views(&mut self) -> Result<(), String> {
        let map = self.open.as_ref().map_or("", |o| short_map(&o.demo));
        let command = format!("@views {map} {}", campath::views_to_json(&self.shown.views));
        self.views_line = self.send(&command)?;
        Ok(())
    }

    fn send_flight(&mut self) {
        let words: String = self.flight.iter().map(|(name, value)| format!(" {name} {value}")).collect();
        self.flight_line = self.send(&format!("@flight{words}")).unwrap_or_default();
    }

    fn path_from_game(&mut self, path: CameraPath, line: u64, demo: i64) {
        self.game_path = Some((path.clone(), demo));
        let old_news = line != 0 && line < self.path_line;
        let of_another_demo = line == 0 && demo != 0 && demo != self.ticks();
        if self.settled && !old_news && !of_another_demo {
            self.take_path(path);
        }
        self.follow();
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    use crate::campath::{CameraView, Point, Way};
    use std::io::{BufRead, BufReader};
    use std::os::unix::net::{UnixListener, UnixStream};
    use std::sync::atomic::{AtomicUsize, Ordering};

    const TICKS: i32 = 12800;

    struct Stand {
        listener: UnixListener,
        lines: BufReader<UnixStream>,
        state: Value,
    }

    impl Stand {
        fn say(&mut self, message: &Value) {
            self.lines.get_mut().write_all(format!("{message}\n").as_bytes()).unwrap();
        }
        fn state(&mut self, changes: Value) {
            self.state.as_object_mut().unwrap().extend(changes.as_object().unwrap().clone());
            let state = json!({"state": self.state.clone()});
            self.say(&state);
        }
        fn next(&mut self) -> String {
            self.next_with(None)
        }
        fn next_with(&mut self, problem: Option<&str>) -> String {
            let mut line = String::new();
            self.lines.read_line(&mut line).unwrap();
            let (number, command) = line.trim_end().split_once(' ').expect("a number and a command");
            self.say(&json!({"answer": number.parse::<u64>().unwrap(), "problem": problem}));
            command.to_string()
        }
        fn quiet(&mut self) -> bool {
            self.lines.get_mut().set_read_timeout(Some(Duration::from_millis(200))).unwrap();
            let quiet = self.lines.fill_buf().is_err();
            self.lines.get_mut().set_read_timeout(Some(Duration::from_secs(10))).unwrap();
            quiet
        }
        fn meet(listener: UnixListener, version: &str) -> Stand {
            let (stream, _) = listener.accept().unwrap();
            stream.set_read_timeout(Some(Duration::from_secs(10))).unwrap();
            let state = json!({
                "playing": false, "tick": 0, "total": 0, "paused": false, "moving": false, "camera": "off",
                "position": [0, 0, 0], "angles": [0, 0, 0], "fov": 90, "speed": 400, "start": 1280, "rate": 128,
                "drawing": {"on": false, "axes": false, "cameras": true, "numbers": 24}, "watched": "0", "hud": "full",
                "kills": "0", "keep": false, "mark": "0", "killSeconds": 0, "ownKillSeconds": 0, "rules": [],
                "numbers": "off", "muted": [], "mutedNames": [], "layers": [], "shownLayer": "none", "drawings": 1,
                "recording": "off", "seconds": 0, "variables": "none", "picking": false,
                "outputs": {"own": [], "blur": null, "sound": "video"}
            });
            let mut stand = Stand { listener, lines: BufReader::new(stream), state };
            stand.say(&json!({"hello": version}));
            if version == crate::VERSION {
                assert!(stand.next().starts_with("@flight"));
            }
            stand
        }
        fn again(self) -> Stand {
            let Stand { listener, lines, .. } = self;
            drop(lines);
            Stand::meet(listener, crate::VERSION)
        }
        fn path(&mut self, points: &[Point], from: u64) {
            let mut message = json!({"path": campath::to_json(&through(points))});
            message["from"] = from.into();
            self.say(&message);
        }
    }

    struct Place {
        folder: tempfile::TempDir,
        demo: Demo,
        keys: Arc<AtomicUsize>,
    }

    fn place() -> Place {
        let folder = tempfile::tempdir().unwrap();
        let demo = crate::job::tests::demo(folder.path(), "my demo.dem", TICKS);
        Place { folder, demo, keys: Arc::default() }
    }

    impl Place {
        fn studio(&self) -> Arc<Studio> {
            let keys = self.keys.clone();
            let pressed = move || {
                keys.fetch_add(1, Ordering::Relaxed);
            };
            Studio::new(self.folder.path().join("s"), self.folder.path(), |_| {}, pressed)
        }
        fn listener(&self) -> UnixListener {
            let _ = std::fs::remove_file(self.folder.path().join("s"));
            UnixListener::bind(self.folder.path().join("s")).unwrap()
        }
        fn game(&self) -> Stand {
            Stand::meet(self.listener(), crate::VERSION)
        }
    }

    fn until(studio: &Studio, wanted: impl Fn(&Shown) -> bool) -> Shown {
        let began = Instant::now();
        loop {
            let shown = studio.shown();
            if wanted(&shown) {
                return shown;
            }
            assert!(began.elapsed() < Duration::from_secs(10), "{shown:?}");
            thread::sleep(Duration::from_millis(5));
        }
    }

    fn point(tick: i32) -> Point {
        let view = CameraView { position: [0.1, 2.0, 3.0], angles: [0.0, 90.0, 0.0], fov: 90.0 };
        Point { tick: tick.into(), view, selected: false }
    }
    fn through(points: &[Point]) -> CameraPath {
        CameraPath { points: points.to_vec(), ..CameraPath::default() }
    }
    fn ticks(path: &CameraPath) -> Vec<f64> {
        path.points.iter().map(|p| p.tick).collect()
    }

    #[test]
    fn a_moment_is_opened_once_the_game_is_there() {
        let place = place();
        let studio = place.studio();
        assert!(studio.open_at(700).is_err());
        studio.set_demo(Some(&place.demo));
        studio.open_at(700).unwrap();
        let mut game = place.game();
        game.path(&[], 0);
        game.state(json!({}));
        assert_eq!(game.next(), format!("@open {}", place.demo.path.display()));
        game.state(json!({"moving": true}));
        assert!(!until(&studio, |s| s.game.moving).right_demo);
        assert!(game.quiet());
        game.state(json!({"playing": true, "total": TICKS, "tick": 5, "moving": false}));
        assert_eq!(game.next(), "@path {\"points\":[]}");
        assert_eq!(game.next(), "@jump 700 0");
        game.state(json!({"tick": 700, "paused": true}));
        assert!(until(&studio, |s| s.game.tick == 700 && !s.game.moving).right_demo);
        studio.open_at(900).unwrap();
        assert_eq!(game.next(), "@jump 900 0");
    }

    #[test]
    fn a_demo_that_does_not_load_is_not_tried_for_ever() {
        let place = place();
        let studio = place.studio();
        studio.set_demo(Some(&place.demo));
        studio.open_at(700).unwrap();
        let mut game = place.game();
        game.state(json!({}));
        assert!(game.next().starts_with("@open"));
        game.state(json!({}));
        until(&studio, |s| s.cannot_open);
        game.state(json!({"tick": 1}));
        assert!(game.quiet());
    }

    #[test]
    fn jumps_keep_playing_or_paused() {
        let place = place();
        let studio = place.studio();
        studio.set_demo(Some(&place.demo));
        let mut game = place.game();
        game.state(json!({"playing": true, "total": TICKS, "tick": 5}));
        until(&studio, |s| s.right_demo);
        studio.jump(500).unwrap();
        assert_eq!(game.next(), "@jump 500 1");
        game.state(json!({"moving": true, "paused": true}));
        until(&studio, |s| s.game.paused);
        studio.jump(99_999_999).unwrap();
        assert_eq!(game.next(), format!("@jump {TICKS} 1"));
        game.state(json!({"moving": false, "paused": true}));
        until(&studio, |s| !s.game.moving);
        studio.jump(-5).unwrap();
        assert_eq!(game.next(), "@jump 1 0");
    }

    #[test]
    fn undo_takes_back_steps_and_changes_from_the_game() {
        let place = place();
        let studio = place.studio();
        studio.set_demo(Some(&place.demo));
        let mut game = place.game();
        game.path(&[], 0);
        game.state(json!({"playing": true, "total": TICKS}));
        assert!(game.next().starts_with("@path"));
        until(&studio, |s| s.right_demo);
        game.path(&[point(100)], 0);
        until(&studio, |s| s.path.points.len() == 1);
        for (line, tick) in [(2, 110), (3, 120), (4, 130)] {
            studio.set_path(&through(&[point(tick)]), 1).unwrap();
            assert!(game.next().starts_with("@path"));
            game.path(&[point(tick - 10)], line - 1);
        }
        studio.set_path(&through(&[point(130), point(200)]), 2).unwrap();
        game.next();
        assert!(studio.set_path(&through(&[point(5), point(5)]), 3).unwrap_err().contains("ticks must increase"));
        let mut seen = vec![ticks(&studio.shown().path)];
        while studio.shown().can_undo {
            studio.undo().unwrap();
            game.next();
            seen.push(ticks(&studio.shown().path));
        }
        assert_eq!(seen, [vec![130.0, 200.0], vec![130.0], vec![100.0], vec![]]);
    }

    #[test]
    fn path_and_range_survive() {
        let place = place();
        let first = place.studio();
        first.set_demo(Some(&place.demo));
        first.set_path(&through(&[point(100), point(200)]), 1).unwrap();
        first.set_range(Some([90, 210]));
        drop(first);

        let studio = place.studio();
        studio.set_demo(Some(&place.demo));
        let shown = studio.shown();
        assert_eq!((ticks(&shown.path), shown.range, shown.can_undo), (vec![100.0, 200.0], Some([90, 210]), false));
        let mut game = place.game();
        game.path(&[], 0);
        game.state(json!({"playing": true, "total": TICKS}));
        assert!(game.next().contains("\"tick\":200"));

        let mut game = game.again();
        game.path(&[point(300)], 0);
        game.state(json!({"playing": true, "total": TICKS}));
        assert!(until(&studio, |s| ticks(&s.path) == [300.0]).can_undo);
        assert!(game.quiet());

        drop(game);
        until(&studio, |s| s.link == Link::None);
        studio.set_demo(None);
        assert!(studio.shown().path.points.is_empty());
        std::fs::write(studio.file(&place.demo), "{\"points\": [{").unwrap();
        studio.set_demo(Some(&place.demo));
        assert_eq!((studio.shown().path, studio.shown().range), (CameraPath::default(), None));
    }

    #[test]
    fn a_selection_is_shared_but_is_no_step() {
        let place = place();
        let studio = place.studio();
        studio.set_demo(Some(&place.demo));
        let mut game = place.game();
        game.path(&[point(100), point(200)], 0);
        game.state(json!({"playing": true, "total": TICKS}));
        until(&studio, |s| s.path.points.len() == 2);
        while studio.shown().can_undo {
            studio.undo().unwrap();
            game.next();
        }
        studio.set_path(&through(&[point(100), point(200)]), 1).unwrap();
        game.next();
        let mut chosen = through(&[point(100), Point { selected: true, ..point(200) }]);
        studio.set_path(&chosen, 2).unwrap();
        assert!(game.next().contains("\"selected\":true") && studio.shown().path.points[1].selected);
        game.path(&[Point { selected: true, ..point(100) }, point(200)], 0);
        until(&studio, |s| s.path.points[0].selected && !s.path.points[1].selected);
        (chosen.smooth.fov, chosen.hold, chosen.offset) = (Way::Line, false, 12.5);
        studio.set_path(&chosen, 3).unwrap();
        assert!(game.next().contains("\"fov\":\"line\""));
        studio.undo().unwrap();
        let shown = studio.shown();
        assert_eq!((shown.path.smooth.fov, shown.path.hold, shown.path.points[0].selected), (Way::Curve, true, true));
        studio.undo().unwrap();
        assert!(!studio.shown().can_undo && studio.shown().path.points.is_empty());
    }

    #[test]
    fn paths_of_hlae_need_the_time_of_the_match() {
        let place = place();
        let studio = place.studio();
        studio.set_demo(Some(&place.demo));
        studio.set_path(&through(&[point(100), point(200)]), 1).unwrap();
        let file = place.folder.path().join("path.xml");
        assert!(studio.save_path(&file).unwrap_err().contains("open its demo") && !file.exists());
        let mut game = place.game();
        game.path(&[], 0);
        game.state(json!({"playing": true, "total": TICKS}));
        until(&studio, |s| s.right_demo);
        studio.save_path(&file).unwrap();
        assert!(std::fs::read_to_string(&file).unwrap().contains("<p t=\"10.78125\""));
        studio.set_path(&CameraPath::default(), 2).unwrap();
        studio.open_path(&file).unwrap();
        let shown = studio.shown();
        assert!((shown.path.points[1].tick - 200.0).abs() < 1e-3 && shown.path.points[0].view.position[0] == 0.1);
        studio.save_path(&place.folder.path().join("path.json")).unwrap();
        drop(game);
        until(&studio, |s| s.link == Link::None);
        assert!(studio.open_path(&file).is_err() && studio.open_path(&place.folder.path().join("path.json")).is_ok());
    }

    #[test]
    fn camera_settings_and_views_survive() {
        let place = place();
        let setting = |value: &str, usual| json!({"name": "smooth", "value": value, "usual": usual});
        let view = json!({"position": [1, 2, 3], "angles": [0, 0, 0], "fov": 90});
        {
            let studio = place.studio();
            studio.set_demo(Some(&place.demo));
            let mut game = place.game();
            game.say(&json!({"flight": [setting("off", true)]}));
            game.say(&json!({"views": {}, "map": place.demo.map}));
            game.path(&[], 0);
            game.state(json!({"playing": true, "total": TICKS}));
            assert!(game.next().starts_with("@path"));
            game.say(&json!({"flight": [setting("on", false)]}));
            game.say(&json!({"views": {"A site": view}, "map": place.demo.map}));
            until(&studio, |s| s.flight[0]["value"] == "on" && s.views.len() == 1);
            studio.save_views(&place.folder.path().join("v.xml")).unwrap();
        }
        let studio = place.studio();
        let (stream, _) = {
            let listener = place.listener();
            listener.accept().unwrap()
        };
        let mut lines = BufReader::new(stream);
        lines.get_mut().write_all(format!("{}\n", json!({"hello": crate::VERSION})).as_bytes()).unwrap();
        let mut line = String::new();
        lines.read_line(&mut line).unwrap();
        assert_eq!(line, "1 @flight smooth on\n");
        lines.get_mut().write_all(format!("{}\n", json!({"flight": [setting("off", true)]})).as_bytes()).unwrap();
        lines.get_mut().write_all(b"{\"answer\":1,\"problem\":null}\n{\"key\":\"record\"}\n").unwrap();
        until(&studio, |_| place.keys.load(Ordering::Relaxed) == 1);
        assert!(studio.shown().flight.is_null());

        studio.set_demo(Some(&place.demo));
        assert_eq!(studio.shown().views["A site"].position, [1.0, 2.0, 3.0]);
        let elsewhere = Demo { map: "workshop/1/de_other".into(), path: "/other.dem".into(), ..place.demo.clone() };
        studio.set_demo(Some(&elsewhere));
        assert!(studio.shown().views.is_empty());
        studio.open_views(&place.folder.path().join("v.xml")).unwrap();
        assert_eq!(studio.shown().views.len(), 1);
        assert!(place.folder.path().join("views/workshop 1 de_other.json").exists());
    }

    #[test]
    fn layers_are_kept_for_the_next_start() {
        let place = place();
        let far = json!({"kind": "depth", "name": "far away", "far": "5000"});
        {
            let studio = place.studio();
            let mut game = place.game();
            game.state(json!({"layers": [{"kind": "world"}]}));
            until(&studio, |s| s.game.layers.len() == 1);
            game.state(json!({"layers": [far, {"kind": "hud"}], "drawings": 3}));
            let look = until(&studio, |s| s.game.layers.len() == 2).game.look().unwrap();
            assert_eq!(json!(look.layers), json!([far, {"kind": "hud"}]));

            for wrong in ["a\"b", "a|hud"] {
                let layer =
                    Layer { kind: "hud".into(), settings: vec![("name".into(), wrong.into())], rules: Vec::new() };
                assert!(studio.set_layers(&[layer]).unwrap_err().starts_with("Layers, number 1: "));
            }
            let red: Layer =
                serde_json::from_value(json!({"kind": "players", "rules": [{"player": "clip", "color": "#ff0000"}]}))
                    .unwrap();
            game.state(json!({"layers": [{"kind": "clean", "rules": [{"part": "map", "color": "#000000"}]}]}));
            until(&studio, |s| s.game.layers.len() == 1 && s.game.layers[0].rules.len() == 1);
            let asked = studio.clone();
            let done = thread::spawn(move || asked.set_layers(&[red]));
            assert_eq!(game.next(), "@layers players [color=\"#ff0000\" player=\"watched\"]");
            done.join().unwrap().unwrap();
            let (asked, layers) = (studio.clone(), look.layers[..1].to_vec());
            let done = thread::spawn(move || asked.set_layers(&layers));
            assert_eq!(game.next(), "@layers depth far=\"5000\" name=\"far away\"");
            done.join().unwrap().unwrap();
            assert_eq!((studio.shown().game.layers.len(), studio.shown().game.drawings), (1, 1));
            game.state(json!({"layers": [far]}));
            game.say(&json!({"key": "record"}));
            until(&studio, |_| place.keys.load(Ordering::Relaxed) == 1);
        }
        let studio = place.studio();
        let mut game = place.game();
        game.state(json!({"layers": []}));
        assert_eq!(game.next(), "@kept-layers depth far=\"5000\" name=\"far away\"");
        game.state(json!({"layers": [far], "tick": 5}));
        until(&studio, |s| s.game.tick == 5);
        assert_eq!(studio.lock().layers.len(), 1);
    }

    #[test]
    fn choices_for_the_files_go_both_ways() {
        let place = place();
        let studio = place.studio();
        let small = json!({"name": "small", "ending": "mp4", "options": "-c:v libx264"});
        let blur = json!({"samples": 8, "shutter": 180.0, "trail": 0.0});
        let chosen: Choices = serde_json::from_value(json!({"own": [small], "blur": blur, "sound": "both"})).unwrap();
        studio.set_outputs(&chosen).unwrap();
        let mut game = place.game();
        assert_eq!(game.next(), "@outputs both|8 180 0|small mp4 -c:v libx264");
        game.state(json!({"outputs": {"own": [small], "blur": null, "sound": "file"}, "tick": 5}));
        let shown = until(&studio, |s| s.game.tick == 5);
        assert_eq!((shown.outputs.blur, &*shown.outputs.sound), (None, "file"));
        let asked = studio.clone();
        let done = thread::spawn(move || asked.set_outputs(&Choices::default()));
        assert_eq!(game.next_with(Some("the layer hud uses the format small.")), "@outputs video|off");
        assert!(done.join().unwrap().unwrap_err().contains("layer hud"));
        game.state(json!({"tick": 6}));
        assert_eq!(until(&studio, |s| s.game.tick == 6).outputs.sound, "file");
    }

    #[test]
    fn folders_with_effects_are_kept() {
        let place = place();
        let folders = |shown: &Shown| shown.effect_folders.clone();
        {
            let studio = place.studio();
            studio.set_effect_folders(&["/a b".into()]).unwrap();
            assert!(studio.set_effect_folders(&["/a|b".into()]).unwrap_err().contains("quotes"));
            let many: Vec<String> = (0..17).map(|number| format!("/{number}")).collect();
            assert!(studio.set_effect_folders(&many).unwrap_err().contains("too many"));
        }
        let studio = place.studio();
        assert_eq!(folders(&studio.shown()), ["/a b"]);
        let mut game = place.game();
        assert_eq!(game.next(), "@effect-folders /a b");
        let film = json!({"layer": "clean", "problem": null, "effects": [], "files": []});
        game.say(&json!({"effects": {"folders": ["/a b", "/c"], "layers": [film]}}));
        assert_eq!(folders(&until(&studio, |s| s.effect_folders.len() == 2)), ["/a b", "/c"]);
        assert_eq!(studio.shown().effects, json!([film]));
        let asked = studio.clone();
        let done = thread::spawn(move || asked.save_effects("far away", Path::new("/x/new one.ini")));
        assert_eq!(
            game.next_with(Some("cannot write /x/new one.ini.")),
            "@save-effects \"far away\" \"/x/new one.ini\""
        );
        assert_eq!(done.join().unwrap().unwrap_err(), "cannot write /x/new one.ini.");
        let asked = studio.clone();
        let done = thread::spawn(move || asked.set_effect_folders(&[]));
        assert_eq!(game.next(), "@effect-folders");
        done.join().unwrap().unwrap();
        let kept: Vec<String> =
            read(&place.folder.path().join(EFFECT_FOLDERS_FILE), |text| serde_json::from_slice(text).ok());
        assert_eq!((kept.len(), studio.shown().effect_folders.len()), (0, 0));
    }

    #[test]
    fn layers_that_the_game_refuses_stay_stored() {
        let read_json = |file: &Path| -> Value { serde_json::from_slice(&std::fs::read(file).unwrap()).unwrap() };
        let place = place();
        let file = place.folder.path().join(LAYERS_FILE);
        write(&file, &json!([{"kind": "world"}, {"kind": "clean"}]));
        let studio = place.studio();
        let mut game = place.game();
        assert_eq!(game.next_with(Some("not in this version.")), "@kept-layers world|clean");
        game.state(json!({"layers": [], "tick": 5}));
        until(&studio, |s| s.game.tick == 5);
        assert_eq!(read_json(&file), json!([{"kind": "world"}, {"kind": "clean"}]));
        game.state(json!({"layers": [{"kind": "hud"}], "tick": 6}));
        until(&studio, |s| s.game.tick == 6);
        assert_eq!(read_json(&file), json!([{"kind": "hud"}]));
    }

    #[test]
    fn a_pick_that_ends_in_the_game_leaves_nothing_behind() {
        let place = place();
        let studio = place.studio();
        let mut game = place.game();
        until(&studio, |s| s.link == Link::On);
        let pick = |game: &mut Stand, problem| {
            let asked = studio.clone();
            let done = thread::spawn(move || asked.pick("world", true));
            game.next();
            assert_eq!(game.next_with(problem), "@pick 1");
            done.join().unwrap()
        };
        assert!(pick(&mut game, Some("play a demo first.")).is_err());
        assert_eq!(studio.lock().picks_in, None);
        pick(&mut game, None).unwrap();
        game.state(json!({"picking": true, "tick": 1}));
        until(&studio, |s| s.game.tick == 1);
        assert_eq!(studio.lock().picks_in.as_deref(), Some("world"));
        game.state(json!({"picking": false, "tick": 2}));
        until(&studio, |s| s.game.tick == 2);
        game.say(&json!({"picked": []}));
        game.state(json!({"tick": 3}));
        assert_eq!(until(&studio, |s| s.game.tick == 3).picked, None);
    }

    #[test]
    fn a_click_picks_in_one_layer() {
        let place = place();
        let studio = place.studio();
        let mut game = place.game();
        let hit = json!({"part": "players", "material": "m", "group": "g", "shader": "s", "model": "x.mdl", "player": "7", "name": "a"});
        until(&studio, |s| s.link == Link::On);
        game.say(&json!({"picked": [hit]}));
        let asked = studio.clone();
        let done = thread::spawn(move || {
            asked.pick("far away", true).unwrap();
            asked.set_variables("r_drawdecals=0").unwrap();
        });
        assert_eq!(
            [game.next(), game.next(), game.next()],
            ["afx_layer show \"far away\"", "@pick 1", "@variables r_drawdecals=0"]
        );
        done.join().unwrap();
        assert_eq!(studio.shown().picked, None);
        game.say(&json!({"picked": [hit, {"part": "map", "material": "wall"}]}));
        let picked = until(&studio, |s| s.picked.is_some()).picked.unwrap();
        assert_eq!((picked.layer.as_str(), picked.hits.len()), ("far away", 2));
        assert_eq!((picked.hits[0].player.as_deref(), picked.hits[1].player.as_deref()), (Some("7"), None));
        drop(game);
        until(&studio, |s| s.picked.is_none());
    }

    #[test]
    fn another_demo_does_not_get_this_path() {
        let place = place();
        let studio = place.studio();
        studio.set_demo(Some(&place.demo));
        studio.set_path(&through(&[point(100)]), 1).unwrap();
        let mut game = place.game();
        game.path(&[point(7)], 0);
        game.state(json!({"playing": true, "total": 77}));
        let shown = until(&studio, |s| s.game.playing);
        assert_eq!((shown.right_demo, ticks(&shown.path)), (false, vec![100.0]));
        assert!(game.quiet());
    }

    #[test]
    fn a_demo_opened_in_the_console_takes_nothing_from_this_one() {
        let place = place();
        let studio = place.studio();
        let map = short_map(&place.demo).to_string();
        let view = json!({"position": [1, 2, 3], "angles": [0, 0, 0], "fov": 90});
        let mine = studio.views_file(&place.demo);
        write(&mine, &json!({"views": {"Mine": view}}));
        studio.set_demo(Some(&place.demo));
        studio.set_path(&through(&[point(100)]), 1).unwrap();
        let mut game = place.game();
        let foreign = |game: &mut Stand, tick| {
            let path = campath::to_json(&through(&[point(tick)]));
            game.say(&json!({"path": path, "from": 0, "demo": 77}));
        };
        game.say(&json!({"views": {"Theirs": view}, "map": "de_other"}));
        foreign(&mut game, 7);
        game.state(json!({"playing": true, "total": TICKS}));
        assert!(game.next().starts_with("@path") && ticks(&studio.shown().path) == [100.0]);
        game.say(&json!({"views": {"Theirs": view}, "map": map}));
        assert!(game.next().starts_with(&format!("@views {map} {{")));
        assert!(studio.shown().views.keys().eq(["Mine", "Theirs"]));

        game.say(&json!({"views": {"Elsewhere": view}, "map": "de_other"}));
        foreign(&mut game, 8);
        game.state(json!({"total": 77}));
        foreign(&mut game, 9);
        until(&studio, |s| s.game.total == 77);
        game.state(json!({"tick": 5}));
        let shown = until(&studio, |s| s.game.tick == 5);
        assert_eq!((ticks(&shown.path), shown.views.len()), (vec![100.0], 2));
        game.state(json!({"total": TICKS}));
        assert!(game.next().starts_with("@path"));
        assert_eq!(ticks(&studio.shown().path), [100.0]);
        assert!(std::fs::read_to_string(&mine).unwrap().contains("Mine"));
    }

    #[test]
    fn files_that_cannot_be_read_are_kept() {
        let place = place();
        let studio = place.studio();
        let [path, views] = [studio.file(&place.demo), studio.views_file(&place.demo)];
        let far = json!({"position": [1e9, 0, 0], "angles": [0, 0, 0], "fov": 90});
        write(&views, &json!({"views": {"Far": far}}));
        write(&path, &json!({"points": [{"tick": -5}]}));
        studio.set_demo(Some(&place.demo));
        assert!(studio.shown().views.is_empty() && studio.shown().path.points.is_empty());
        for file in [path, views] {
            assert!(!file.exists() && file.with_extension("unreadable.json").exists());
        }
    }

    #[test]
    fn a_game_of_another_version_gets_nothing() {
        let place = place();
        let studio = place.studio();
        let mut game = Stand::meet(place.listener(), "0.0.1");
        game.state(json!({"playing": true}));
        until(&studio, |s| s.link == Link::OtherVersion);
        assert!(studio.hud("none").is_err() && !studio.quit_game() && !studio.shown().game.playing);
        assert!(game.quiet());
    }

    #[test]
    fn silence_and_the_end_of_the_game_are_noticed() {
        let place = place();
        let studio = place.studio();
        let mut game = place.game();
        game.state(json!({"playing": true, "tick": 9}));
        until(&studio, |s| s.game.tick == 9 && !s.busy);
        until(&studio, |s| s.busy);
        game.say(&json!({"key": "record"}));
        game.say(&json!({"recorded": {"seconds": 2.5, "problem": null, "files": ["/a.mov"]}}));
        until(&studio, |s| !s.busy && s.recorded.as_ref().is_some_and(|r| r.seconds == 2.5));
        assert_eq!(place.keys.load(Ordering::Relaxed), 1);
        drop(game);
        assert_eq!(until(&studio, |s| s.link == Link::None).game, GameState::default());
    }

    #[test]
    fn a_clip_looks_like_the_game_now() {
        let place = place();
        let studio = place.studio();
        assert_eq!(studio.shown().game.look(), None);
        let mut game = place.game();
        let (player, muted) = ("76561198000000001", json!(["radio", "music"]));
        game.state(json!({"playing": true, "hud": "crosshair", "kills": player, "keep": true, "muted": muted}));
        let look = until(&studio, |s| s.game.playing).game.look().unwrap();
        assert_eq!((look.hud, look.kills_of, look.keep_kills), ("crosshair", Some(39734273), true));
        assert_eq!(look.mute, ["radio", "music"]);
        let rule = json!([["weapon", "knife*"], ["show", "no"]]);
        game.state(json!({"mark": player, "killSeconds": 3, "rules": [rule], "mutedNames": ["weapons/awp"]}));
        let look = until(&studio, |s| !s.game.rules.is_empty()).game.look().unwrap();
        assert_eq!((look.mark_kills_of, look.kill_seconds, look.own_kill_seconds), (Some(39734273), Some(3.0), None));
        assert_eq!(
            (killrules::words(&look.kill_rules[0]).as_str(), &look.mute_sounds[0][..]),
            ("weapon=\"knife*\" show=\"no\"", "weapons/awp")
        );
        game.state(json!({"hud": "none"}));
        let look = until(&studio, |s| s.game.hud == "none").game.look().unwrap();
        assert_eq!(
            (look.kills_of, look.keep_kills, look.kill_rules.len(), look.mute_sounds.len()),
            (None, false, 0, 1)
        );

        let asked = thread::spawn(move || {
            studio.kills_of(Some(player)).unwrap();
            studio.kills_of(None).unwrap();
            studio.keep_kills(true).unwrap();
            studio.mute(&["voice".into(), "radio".into()]).unwrap();
            studio.mute(&[]).unwrap();
            assert!(studio.kills_of(Some("0")).is_err() && studio.mute(&["steps".into()]).is_err());

            let options =
                |list: &[(&str, &str)]| list.iter().map(|(n, v)| (n.to_string(), v.to_string())).collect::<Options>();
            studio.mark_kills_of(Some(player)).unwrap();
            studio.mark_kills_of(None).unwrap();
            studio.kill_seconds(false, Some(2.5)).unwrap();
            studio.kill_seconds(true, None).unwrap();
            studio.kill_numbers("only").unwrap();
            studio.set_kill_rule(None, &options(&[("killer", "#3"), ("killer-name", "A B")])).unwrap();
            studio.set_kill_rule(Some(0), &options(&[("show", "no")])).unwrap();
            studio.move_kill_rule(1, 0).unwrap();
            studio.remove_kill_rule(Some(1)).unwrap();
            studio.remove_kill_rule(None).unwrap();
            studio.show_fake_kill(&options(&[("victim", "#4"), ("weapon", "awp")])).unwrap();
            studio.mute_sound("weapons/a b", true).unwrap();
            studio.mute_sound("weapons/a b", false).unwrap();
            assert!(studio.set_kill_rule(None, &options(&[("show", "maybe")])).unwrap_err().contains("show must be"));
            assert!(studio.set_kill_rule(None, &options(&[("killer-name", "a\" show=\"no")])).is_err());
            assert!(
                studio.show_fake_kill(&options(&[("weapon", "awp")])).is_err() && studio.mute_sound("*", true).is_err()
            );
        });
        for command in [
            "killfeed player 76561198000000001",
            "killfeed all",
            "killfeed keep on",
            "mute radio voice",
            "mute none",
            "killfeed mark 76561198000000001",
            "killfeed mark none",
            "killfeed seconds 2.5",
            "killfeed own-seconds default",
            "killfeed numbers only",
            "killfeed rule add killer=\"#3\" killer-name=\"A B\"",
            "killfeed rule edit 1 show=\"no\" -weapon",
            "killfeed rule move 2 1",
            "killfeed rule remove 2",
            "killfeed rule clear",
            "killfeed fake victim=\"#4\" weapon=\"awp\"",
            "mute add \"weapons/a b\"",
            "mute remove \"weapons/a b\"",
        ] {
            assert_eq!(game.next(), format!("afx_{command}"));
        }
        asked.join().unwrap();
    }

    #[test]
    fn kills_and_sounds_are_shown_while_they_are_watched() {
        let place = place();
        let studio = place.studio();
        let mut game = place.game();
        game.state(json!({"playing": true}));
        until(&studio, |s| s.game.playing);
        let asked = thread::spawn({
            let studio = studio.clone();
            move || studio.watch(true, true)
        });
        assert_eq!(game.next(), "@watch 1 1");
        asked.join().unwrap().unwrap();
        game.say(&json!({"kills": [{"id": 1}]}));
        game.say(&json!({"sounds": [{"name": "a"}]}));
        until(&studio, |s| s.kills[0]["id"] == 1 && s.sounds[0]["name"] == "a");
        let asked = thread::spawn({
            let studio = studio.clone();
            move || studio.watch(true, false)
        });
        assert_eq!(game.next(), "@watch 1 0");
        asked.join().unwrap().unwrap();
        assert!(studio.shown().sounds.is_null() && studio.shown().kills.is_array());
    }

    #[test]
    fn problems_of_the_game_are_passed_on() {
        let place = place();
        let studio = place.studio();
        let mut game = place.game();
        game.state(json!({"playing": true}));
        until(&studio, |s| s.game.playing);
        let asked = thread::spawn(move || studio.record(Path::new("/a b.mov"), 60, 5, "h264", Some(12)));
        let mut line = String::new();
        game.lines.read_line(&mut line).unwrap();
        assert_eq!(line, "2 @record 60 5 h264 12 /a b.mov\n");
        game.say(&json!({"answer": 2, "problem": "ffmpeg not found."}));
        assert_eq!(asked.join().unwrap(), Err("ffmpeg not found.".into()));
    }
}

use crate::campath::{self, CameraPath};
use crate::demo::Demo;
use crate::killrules::{self, Fake, Options};
use crate::layers::{self, Layer};
use crate::outputs::{self, Blur, Format, Formats, OutputFile, SOUND_CHOICES};
use crate::platform;
use serde::Deserialize;
use serde_json::{Map, Value, json};
use std::collections::HashSet;
use std::fs::File;
use std::io::Read;
use std::path::{Path, PathBuf};

const STEAM_ID_BASE: u64 = 76561197960265728;
const HUD_CHOICES: &[&str] = &["full", "killfeed", "crosshair", "none"];
const SOUNDS: &[&str] = &["radio", "announcer", "music", "voice"];
const ENCODER_SPEEDS: &[&str] =
    &["ultrafast", "superfast", "veryfast", "faster", "fast", "medium", "slow", "slower", "veryslow"];
const OWN_SETTINGS: &[&str] = &[
    "cl_draw_only_deathnotices",
    "cl_drawhud",
    "cl_drawhud_force_deathnotices",
    "engine_no_focus_sleep",
    "host_framerate",
    "snd_mute_losefocus",
    "voice_enable",
];
const LAYERS: &str = "layers";
const PRESET: &str = "preset";
const FORMATS: &str = "formats";
const BLUR: &str = "blur";
const SOUND: &str = "sound";
const LONGEST_VALUE: usize = 200;
const LARGEST_JOB: u64 = 16 << 20;
const MOST_FPS: i64 = 2000;
const PREROLL_SECONDS: f64 = 2.0;

#[derive(Clone)]
pub struct Job {
    pub demo: Demo,
    pub width: i64,
    pub height: i64,
    pub fps: i64,
    pub formats: Formats,
    pub crf: Option<i64>,
    pub encoder_speed: Option<&'static str>,
    pub clips: Vec<Clip>,
}

#[derive(Clone)]
pub struct Clip {
    pub number: usize,
    pub start: i64,
    pub end: i64,
    pub view: View,
    pub look: Look,
    pub slow: i64,
    pub blur: Option<Blur>,
    pub sound: &'static str,
    pub output: PathBuf,
}

#[derive(Clone, PartialEq, Debug)]
pub struct Look {
    pub hud: &'static str,
    pub kills_of: Option<u32>,
    pub keep_kills: bool,
    pub mark_kills_of: Option<u32>,
    pub kill_seconds: Option<f64>,
    pub own_kill_seconds: Option<f64>,
    pub kill_rules: Vec<Options>,
    pub fakes: Vec<Fake>,
    pub mute: Vec<&'static str>,
    pub mute_sounds: Vec<String>,
    pub layers: Vec<Layer>,
    pub game_settings: GameSettings,
}

pub type GameSettings = Vec<(String, String)>;

impl Default for Look {
    fn default() -> Look {
        Look {
            hud: HUD_CHOICES[0],
            kills_of: None,
            keep_kills: false,
            mark_kills_of: None,
            kill_seconds: None,
            own_kill_seconds: None,
            kill_rules: Vec::new(),
            fakes: Vec::new(),
            mute: Vec::new(),
            mute_sounds: Vec::new(),
            layers: Vec::new(),
            game_settings: Vec::new(),
        }
    }
}

impl Look {
    pub(crate) fn fitting(self) -> Look {
        if self.hud != "none" {
            return self;
        }
        let Look { hud, mute, mute_sounds, layers, game_settings, .. } = self;
        Look { hud, mute, mute_sounds, layers, game_settings, ..Look::default() }
    }
}

#[derive(Clone)]
pub enum View {
    Player(u32),
    Path(CameraPath),
}

struct Settings<'a> {
    values: &'a Map<String, Value>,
    place: String,
    folder: &'a Path,
}

impl Settings<'_> {
    fn only(&self, known: &[&str]) -> Result<(), String> {
        let mut unknown: Vec<_> = self.values.keys().map(String::as_str).filter(|k| !known.contains(k)).collect();
        unknown.sort_unstable();
        match unknown.is_empty() {
            true => Ok(()),
            false => Err(format!("{}unknown setting: {}", self.place, unknown.join(", "))),
        }
    }

    fn integer(&self, key: &str, low: i64, high: i64, default: Option<i64>) -> Result<i64, String> {
        let value = match self.values.get(key) {
            Some(value) => value.as_i64(),
            None => default,
        };
        value
            .filter(|v| (low..=high).contains(v))
            .ok_or_else(|| format!("{}{key} must be a whole number from {low} to {high}", self.place))
    }

    fn choice(&self, key: &str, choices: &[&'static str]) -> Result<&'static str, String> {
        let Some(value) = self.values.get(key) else { return Ok(choices[0]) };
        value
            .as_str()
            .and_then(|v| known(v, choices))
            .ok_or_else(|| format!("{}{key} must be one of: {}", self.place, choices.join(", ")))
    }

    fn player(&self, key: &str) -> Result<Option<u32>, String> {
        let Some(value) = self.values.get(key) else { return Ok(None) };
        value
            .as_str()
            .and_then(account)
            .map(Some)
            .ok_or_else(|| format!("{}{key} must be a SteamID64 in quotes, like \"76561198000000000\"", self.place))
    }

    fn sounds(&self, key: &str) -> Result<Vec<&'static str>, String> {
        let Some(value) = self.values.get(key) else { return Ok(Vec::new()) };
        let names = value.as_array().and_then(|list| list.iter().map(Value::as_str).collect::<Option<Vec<_>>>());
        names
            .ok_or_else(|| "it is not a list of words in quotes".to_string())
            .and_then(|names| sounds(&names))
            .map_err(|e| format!("{}{key} must be a list with any of: {} ({e})", self.place, SOUNDS.join(", ")))
    }

    fn seconds(&self, key: &str) -> Result<Option<f64>, String> {
        let Some(value) = self.values.get(key) else { return Ok(None) };
        let seconds = value.as_f64().and_then(|seconds| killrules::check_seconds(seconds).ok());
        seconds.map(Some).ok_or_else(|| format!("{}{key} must be a number from 0.1 to 3600", self.place))
    }

    fn sound_names(&self, key: &str) -> Result<Vec<String>, String> {
        let Some(value) = self.values.get(key) else { return Ok(Vec::new()) };
        let names = value.as_array().and_then(|list| list.iter().map(Value::as_str).collect::<Option<Vec<_>>>());
        names
            .filter(|names| names.iter().all(|name| killrules::is_sound_name(name)))
            .map(|names| names.into_iter().map(String::from).collect())
            .ok_or_else(|| format!("{}{key} must be a list of names in quotes, like [\"weapons/ak47\"]", self.place))
    }

    fn list<T>(&self, key: &str, read: impl Fn(&Map<String, Value>) -> Result<T, String>) -> Result<Vec<T>, String> {
        let Some(value) = self.values.get(key) else { return Ok(Vec::new()) };
        let list = value.as_array().ok_or_else(|| format!("{}{key} must be a list", self.place))?;
        let entries = list.iter().enumerate().map(|(i, entry)| {
            let read = entry.as_object().ok_or("must be options in curly brackets".to_string()).and_then(&read);
            read.map_err(|e| format!("{}{key}, number {}: {e}", self.place, i + 1))
        });
        entries.collect()
    }

    fn layers(&self) -> Result<Option<Vec<Layer>>, String> {
        let layers = self.values.get(LAYERS).map(layers::from_json).transpose();
        let layers = layers.map(|all| all.map(|all| layers::with_paths_from(all, self.folder)));
        layers.map_err(|e| format!("{}{LAYERS}{}{e}", self.place, if e.starts_with("must") { " " } else { ", " }))
    }

    fn formats(&self) -> Result<Formats, String> {
        let wrong = || format!("{PRESET} must be the name of a format, or a list of names like [\"prores\", \"h264\"]");
        let names = self.values.get(PRESET).map_or(Some(outputs::H264.into()), Formats::names_from_json);
        let example =
            "must be a list, like [{\"name\": \"small\", \"ending\": \"mp4\", \"options\": \"-c:v libx264 -crf 26\"}]";
        let own = self.values.get(FORMATS).map_or(Ok(Vec::new()), Vec::<Format>::deserialize);
        let own = outputs::checked(&own.map_err(|_| format!("{FORMATS} {example}"))?);
        let formats = Formats { names: names.ok_or_else(wrong)?, own: own.map_err(|e| format!("{FORMATS}: {e}"))? };
        formats.check(&[]).map_err(|e| format!("{PRESET}: {e}"))?;
        Ok(formats)
    }

    fn blur(&self) -> Result<Option<Option<Blur>>, String> {
        let blur = self.values.get(BLUR).map(Blur::from_json).transpose();
        blur.map_err(|e| format!("{}{BLUR} {e}", self.place))
    }

    fn sound(&self) -> Result<Option<&'static str>, String> {
        self.values.contains_key(SOUND).then(|| self.choice(SOUND, SOUND_CHOICES)).transpose()
    }

    fn game_settings(&self, key: &str) -> Result<GameSettings, String> {
        let Some(value) = self.values.get(key) else { return Ok(Vec::new()) };
        let example = "must be names and values in curly brackets, like {\"viewmodel_fov\": 68}";
        let values = value.as_object().ok_or_else(|| format!("{}{key} {example}", self.place))?;
        let settings = values.iter().map(|(name, value)| match value {
            Value::String(text) => game_setting(name, text),
            Value::Number(number) => game_setting(name, &number.to_string()),
            _ => Err(format!("the value of {name} must be a number or a text in quotes")),
        });
        settings.collect::<Result<_, _>>().map_err(|e| format!("{}{key}: {e}", self.place))
    }

    fn path(&self, key: &str) -> Result<PathBuf, String> {
        let value = self.values.get(key).and_then(Value::as_str).filter(|v| !v.is_empty());
        let value = value.ok_or_else(|| format!("{}{key} is missing", self.place))?;
        let path = crate::full_path(Path::new(value), self.folder);
        if path.to_str().is_none_or(|p| p.contains(['"', '\n', '\r'])) {
            let shown = path.display();
            return Err(format!(
                "{}{key}: file and folder names must not contain quotes or line breaks: {shown}",
                self.place
            ));
        }
        Ok(path)
    }
}

fn read_json(file: &Path) -> Result<Value, String> {
    let mut text = Vec::new();
    File::open(file)
        .and_then(|f| f.take(LARGEST_JOB + 1).read_to_end(&mut text))
        .map_err(|e| crate::cannot_read(file, &e))?;
    let shown = file.display();
    if text.len() as u64 > LARGEST_JOB {
        return Err(format!("{shown} is not a job file: it is too large"));
    }
    if text.starts_with(b"{\\rtf") {
        return Err(format!(
            "{shown} has text styles. In TextEdit, choose Format, Make Plain Text, and save it again."
        ));
    }
    let text = text.strip_prefix("\u{feff}".as_bytes()).unwrap_or(&text);
    serde_json::from_slice(text).map_err(|e| {
        let hint = match String::from_utf8_lossy(text).contains(['\u{201c}', '\u{201d}', '\u{201e}']) {
            true => "; it has curly quotes, but needs straight ones: \"",
            false => "; look for a missing or extra comma, quote or bracket there",
        };
        format!("{shown} is not valid JSON: {e}{hint}")
    })
}

impl Job {
    pub fn load(file: &Path) -> Result<Job, String> {
        let json = read_json(file)?;
        let file = std::path::absolute(file).map_err(|e| crate::cannot_read(file, &e))?;
        Job::check(&json, file.parent().unwrap_or(Path::new("/")))
    }

    fn check(json: &Value, folder: &Path) -> Result<Job, String> {
        let values = json.as_object().ok_or("the job must be a JSON object")?;
        let settings = Settings { values, place: String::new(), folder };
        settings.only(&[
            "demo",
            "width",
            "height",
            "fps",
            PRESET,
            FORMATS,
            "crf",
            "encoder_speed",
            BLUR,
            SOUND,
            LAYERS,
            "clips",
        ])?;
        let formats = settings.formats()?;
        if let Some(key) =
            ["crf", "encoder_speed"].iter().find(|k| !formats.has(outputs::H264) && values.contains_key(**k))
        {
            return Err(format!("{key} is only for the preset h264; {} always has the same quality", formats.names));
        }

        let mut job = Job {
            formats,
            crf: values.contains_key("crf").then(|| settings.integer("crf", 1, 51, None)).transpose()?,
            encoder_speed: values
                .contains_key("encoder_speed")
                .then(|| settings.choice("encoder_speed", ENCODER_SPEEDS))
                .transpose()?,
            width: settings.integer("width", 640, 7680, Some(1280))?,
            height: settings.integer("height", 480, 4320, Some(720))?,
            fps: settings.integer("fps", 24, MOST_FPS, Some(60))?,
            demo: Demo::read(settings.path("demo")?)?,
            clips: Vec::new(),
        };
        let usual_layers = settings.layers()?.unwrap_or_default();
        let (usual_blur, usual_sound) = (settings.blur()?.flatten(), settings.sound()?.unwrap_or(SOUND_CHOICES[0]));
        let clips = values.get("clips").and_then(Value::as_array).filter(|c| !c.is_empty());
        let mut outputs = HashSet::new();
        for (i, clip) in clips.ok_or("clips must be a list with at least one clip")?.iter().enumerate() {
            let place = format!("clip {}: ", i + 1);
            let values = clip.as_object().ok_or_else(|| format!("{place}must be a JSON object"))?;
            let settings = Settings { values, place, folder };
            let mut clip = job.read_clip(i + 1, &settings)?;
            clip.look.layers = settings.layers()?.unwrap_or_else(|| usual_layers.clone());
            if layers::need_player(&clip.look.layers) && !matches!(clip.view, View::Player(_)) {
                let why = "a rule for the player \"clip\" needs a clip with player, not with camera";
                return Err(format!("clip {}: {LAYERS}: {why}", clip.number));
            }
            clip.sound = settings.sound()?.unwrap_or(usual_sound);
            clip.blur = settings.blur()?.unwrap_or(usual_blur);
            if let Some(blur) = clip.blur {
                blur.check(job.fps * clip.slow).map_err(|e| format!("clip {}: {BLUR}: {e}", clip.number))?;
            }
            let files = job.formats.files(&clip.look.layers, clip.sound, &clip.output);
            let files = files.map_err(|e| format!("clip {}: {e}", clip.number))?;
            clip.output.clone_from(&files[0].file);
            if let Some(twice) = files.iter().find(|one| !outputs.insert(same_file(&one.file))) {
                return Err(format!("clip {}: output {} is used twice", clip.number, twice.file.display()));
            }
            job.clips.push(clip);
        }
        Ok(job)
    }

    pub fn outputs_of(&self, clip: &Clip) -> Vec<OutputFile> {
        self.formats.files(&clip.look.layers, clip.sound, &clip.output).unwrap_or_default()
    }

    pub fn files_of(&self, clip: &Clip) -> Vec<PathBuf> {
        self.outputs_of(clip).into_iter().map(|one| one.file).collect()
    }

    pub fn files(&self) -> Vec<PathBuf> {
        self.clips.iter().flat_map(|clip| self.files_of(clip)).collect()
    }

    pub fn check_outputs(self) -> Result<Job, String> {
        for clip in &self.clips {
            if let Some(file) = self.files_of(clip).iter().find(|file| file.exists()) {
                return Err(format!("clip {}: output {} already exists", clip.number, file.display()));
            }
        }
        Ok(self)
    }

    pub fn check_effects(&self, clip: &Clip) -> Result<Vec<String>, String> {
        let place = |problem: &str| format!("clip {}: {LAYERS}, {problem}", clip.number);
        match layers::check_effects(&clip.look.layers, self.width, self.height) {
            Ok(problems) => Ok(problems.iter().map(|problem| place(problem)).collect()),
            Err(problem) => Err(place(&problem)),
        }
    }

    pub fn save(&self, file: &Path) -> Result<(), String> {
        let folder = file.parent().unwrap_or(Path::new("/"));
        let clips = self.clips.iter().map(|c| {
            let mut clip = json!({
                "start": c.start,
                "end": c.end,
                "hud": c.look.hud,
                "output": c.output.strip_prefix(folder).unwrap_or(&c.output),
            });
            match &c.view {
                View::Player(account) => clip["player"] = steam_id(*account).into(),
                View::Path(path) => clip["camera"] = campath::to_json(path),
            }
            if c.slow != 1 {
                clip["slow"] = c.slow.into();
            }
            if let Some(account) = c.look.kills_of {
                clip["killfeed_player"] = steam_id(account).into();
            }
            if c.look.keep_kills {
                clip["killfeed_keep"] = true.into();
            }
            if let Some(account) = c.look.mark_kills_of {
                clip["killfeed_mark"] = steam_id(account).into();
            }
            if let Some(seconds) = c.look.kill_seconds {
                clip["killfeed_seconds"] = seconds.into();
            }
            if let Some(seconds) = c.look.own_kill_seconds {
                clip["killfeed_own_seconds"] = seconds.into();
            }
            if !c.look.kill_rules.is_empty() {
                clip["killfeed_rules"] = c.look.kill_rules.iter().map(killrules::to_json).collect();
            }
            if !c.look.fakes.is_empty() {
                let fakes = c.look.fakes.iter().map(|fake| {
                    let mut kill = killrules::to_json(&fake.kill);
                    kill.insert("tick".into(), fake.tick.into());
                    kill
                });
                clip["killfeed_fakes"] = fakes.collect();
            }
            if !c.look.mute.is_empty() {
                clip["mute"] = json!(c.look.mute);
            }
            if !c.look.mute_sounds.is_empty() {
                clip["mute_sounds"] = json!(c.look.mute_sounds);
            }
            if !c.look.layers.is_empty() {
                clip[LAYERS] = layers::to_json(&c.look.layers);
            }
            if c.blur.is_some() {
                clip[BLUR] = Blur::to_json(c.blur);
            }
            if c.sound != SOUND_CHOICES[0] {
                clip[SOUND] = c.sound.into();
            }
            if !c.look.game_settings.is_empty() {
                let settings = c.look.game_settings.iter().map(|(name, value)| (name.clone(), value.clone().into()));
                clip["game_settings"] = Value::Object(settings.collect());
            }
            clip
        });
        let mut job = json!({
            "demo": self.demo.path,
            "width": self.width,
            "height": self.height,
            "fps": self.fps,
            "preset": self.formats.names_to_json(),
            "clips": clips.collect::<Vec<_>>(),
        });
        if !self.formats.own.is_empty() {
            job[FORMATS] = json!(self.formats.own);
        }
        if let Some(crf) = self.crf {
            job["crf"] = crf.into();
        }
        if let Some(speed) = self.encoder_speed {
            job["encoder_speed"] = speed.into();
        }
        Job::check(&job, folder)?;
        let text = serde_json::to_string_pretty(&job).map_err(|e| e.to_string())? + "\n";
        crate::replace_file(file, &text).map_err(|e| format!("cannot write {}: {e}", file.display()))
    }

    fn read_clip(&self, number: usize, settings: &Settings) -> Result<Clip, String> {
        let place = &settings.place;
        settings.only(&[
            "start",
            "end",
            "player",
            "camera",
            "hud",
            "killfeed_player",
            "killfeed_keep",
            "killfeed_mark",
            "killfeed_seconds",
            "killfeed_own_seconds",
            "killfeed_rules",
            "killfeed_fakes",
            "mute",
            "mute_sounds",
            LAYERS,
            BLUR,
            SOUND,
            "game_settings",
            "slow",
            "output",
        ])?;
        let start = settings.integer("start", earliest_start(self.demo.tickrate), self.demo.ticks, None)?;
        let end = settings.integer("end", 1, self.demo.ticks, None)?;
        if end <= start {
            return Err(format!("{place}end must be after start"));
        }
        let view = match (settings.player("player")?, settings.values.get("camera")) {
            (Some(player), None) => View::Player(player),
            (None, Some(camera)) => {
                let path = match camera {
                    Value::Object(_) => campath::parse(camera.to_string().as_bytes(), campath::LEAST_TO_PLAY, None),
                    _ => campath::load_for_job(&settings.path("camera")?),
                };
                View::Path(path.map_err(|e| format!("{place}camera: {e}"))?)
            }
            _ => return Err(format!("{place}needs either player or camera")),
        };
        let keep_kills = match settings.values.get("killfeed_keep") {
            Some(value) => value.as_bool().ok_or_else(|| format!("{place}killfeed_keep must be true or false"))?,
            None => false,
        };
        let mut fakes = settings.list("killfeed_fakes", |options| {
            let mut options = options.clone();
            let tick =
                options.remove("tick").and_then(|tick| tick.as_i64()).filter(|tick| (start..=end).contains(tick));
            let tick = tick.ok_or("needs a tick between start and end of the clip")?;
            Ok(Fake { tick, kill: killrules::from_json(&options, true)? })
        })?;
        fakes.sort_by_key(|fake| fake.tick);
        let look = Look {
            hud: settings.choice("hud", HUD_CHOICES)?,
            kills_of: settings.player("killfeed_player")?,
            keep_kills,
            mark_kills_of: settings.player("killfeed_mark")?,
            kill_seconds: settings.seconds("killfeed_seconds")?,
            own_kill_seconds: settings.seconds("killfeed_own_seconds")?,
            kill_rules: settings.list("killfeed_rules", |options| killrules::from_json(options, false))?,
            fakes,
            mute: settings.sounds("mute")?,
            mute_sounds: settings.sound_names("mute_sounds")?,
            layers: Vec::new(),
            game_settings: settings.game_settings("game_settings")?,
        };
        if look.clone().fitting() != look {
            return Err(format!("{place}settings that begin with killfeed_ need a hud with a kill feed, not none"));
        }
        let slow = settings.integer("slow", 1, 10, Some(1))?;
        if self.fps * slow > MOST_FPS {
            return Err(format!(
                "{place}slow is too much for {} fps: fps times slow must be at most {MOST_FPS}",
                self.fps
            ));
        }
        let output = settings.path("output")?;
        let ending = self.formats.ending()?;
        if !output.to_string_lossy().ends_with(&ending) {
            let name = self.formats.list().next().unwrap_or_default();
            return Err(format!("{place}output must end in {ending} for preset {name}"));
        }
        let folder = output.parent().unwrap_or(Path::new("/"));
        if !platform::can_write(folder) {
            return Err(format!("{place}cannot write to folder {}", folder.display()));
        }
        Ok(Clip { number, start, end, view, look, slow, blur: None, sound: SOUND_CHOICES[0], output })
    }
}

pub(crate) fn earliest_start(tickrate: f64) -> i64 {
    (PREROLL_SECONDS * tickrate) as i64 + 1
}

fn known(value: &str, choices: &[&'static str]) -> Option<&'static str> {
    choices.iter().find(|c| **c == value).copied()
}

pub fn sound(name: &str) -> Result<&'static str, String> {
    known(name, SOUND_CHOICES).ok_or_else(|| format!("unknown choice for the sound: {name}"))
}

pub(crate) fn hud(name: &str) -> Result<&'static str, String> {
    known(name, HUD_CHOICES).ok_or_else(|| format!("unknown hud: {name}"))
}

pub(crate) fn sounds(names: &[&str]) -> Result<Vec<&'static str>, String> {
    if let Some(wrong) = names.iter().find(|n| !SOUNDS.contains(n)) {
        return Err(format!("unknown sound: {wrong}"));
    }
    Ok(SOUNDS.iter().copied().filter(|s| names.contains(s)).collect())
}

fn game_setting(name: &str, value: &str) -> Result<(String, String), String> {
    let value = value.trim();
    if name.is_empty() || !name.bytes().all(|b| b.is_ascii_alphanumeric() || b == b'_') {
        return Err(format!("\"{name}\" is not the name of a setting"));
    }
    if OWN_SETTINGS.contains(&name.to_lowercase().as_str()) {
        return Err(format!("{name} is set by FragFX itself"));
    }
    if value.len() > LONGEST_VALUE || value.contains(['"', ';']) || value.contains(char::is_control) {
        return Err(format!("the value of {name} must be short and without quotes, semicolons and line breaks"));
    }
    Ok((name.into(), value.into()))
}

pub fn game_settings(text: &str) -> Result<GameSettings, String> {
    let lines = text.lines().enumerate().filter(|(_, line)| !line.trim().is_empty());
    let settings = lines.map(|(at, line)| {
        let (name, value) =
            line.trim().split_once(char::is_whitespace).ok_or((at, "needs a name and a value".to_string()))?;
        let value = value.trim();
        let bare = value.strip_prefix('"').and_then(|v| v.strip_suffix('"')).unwrap_or(value);
        game_setting(name, bare).map_err(|e| (at, e))
    });
    settings.collect::<Result<_, _>>().map_err(|(at, e)| format!("Game settings, line {}: {e}.", at + 1))
}

pub(crate) fn same_file(path: &Path) -> (PathBuf, String) {
    let folder = path.parent().unwrap_or(path);
    let name = path.file_name().unwrap_or_default().to_string_lossy().to_lowercase();
    (folder.canonicalize().unwrap_or(folder.into()), name)
}

pub(crate) fn steam_id(account: u32) -> String {
    (STEAM_ID_BASE + u64::from(account)).to_string()
}

pub(crate) fn account(player: &str) -> Option<u32> {
    let text = Some(player).filter(|p| p.bytes().all(|b| b.is_ascii_digit()))?;
    let account = text.parse::<u64>().ok()?.checked_sub(STEAM_ID_BASE)?;
    u32::try_from(account).ok().filter(|a| *a > 0)
}

#[cfg(test)]
pub(crate) mod tests {
    use super::*;

    pub fn demo(folder: &Path, name: &str, ticks: i32) -> Demo {
        std::fs::write(folder.join(name), crate::demo::samples::Sample::new(ticks).file()).unwrap();
        Demo::read(folder.join(name)).unwrap()
    }

    #[test]
    fn game_settings_are_read_line_by_line() {
        let read = game_settings("viewmodel_fov 68\n\n  cl_crosshairsize   \"2.5\" \n").unwrap();
        let expected = [("viewmodel_fov", "68"), ("cl_crosshairsize", "2.5")];
        assert_eq!(read, expected.map(|(name, value)| (name.to_string(), value.to_string())));
        for (wrong, problem) in [
            ("a 1\n\nviewmodel_fov", "line 3: needs a name and a value"),
            ("say hi; quit", "without quotes, semicolons"),
            ("say \"a\" \"b\"", "without quotes, semicolons"),
            ("+attack 1", "not the name of a setting"),
            ("Host_Framerate 30", "set by FragFX itself"),
        ] {
            let text = game_settings(wrong).unwrap_err();
            assert!(text.contains(problem), "{wrong}: {text}");
        }
    }

    #[test]
    fn a_saved_job_reads_back_the_same() {
        let folder = tempfile::tempdir().unwrap();
        demo(folder.path(), "a.dem", 12800);
        let file = folder.path().join("job.json");
        let clip = json!({
            "start": 1000, "end": 2000, "player": "76561198000000000", "hud": "crosshair", "output": "a.mp4",
            "killfeed_player": "76561198000000001", "killfeed_keep": true, "mute": ["music", "radio", "music"],
            "killfeed_mark": "76561198000000002", "killfeed_seconds": 3, "killfeed_own_seconds": 7.5,
            "killfeed_rules": [{"weapon": "knife*", "show": false}, {"killer": "#3", "killer-name": "The One", "seconds": 4}],
            "killfeed_fakes": [
                {"tick": 1900, "victim": "watched", "weapon": "ak47"},
                {"tick": 1500, "killer": "key:4", "victim": "#5", "weapon": "awp", "headshot": true},
            ],
            "mute_sounds": ["weapons/ak47", "*music*"],
            "layers": ["players", {"kind": "depth", "name": "far away", "far": 5000},
                {"kind": "world", "blur": true, "variables": {"r_drawdecals": 0}, "rules": [{"player": "clip", "tint": "#ff8000"}, {"part": "map", "look": "hide"}]}],
            "game_settings": {"viewmodel_fov": 68, "cl_crosshairsize": "2.5"},
        });
        let blurred = json!({"start": 1000, "end": 2000, "player": "76561198000000000", "output": "c.mp4",
            "blur": {"samples": 32, "shutter": 90}, "sound": "off"});
        let old = json!({"start": 1000, "end": 2000, "player": "76561198000000000", "output": "b.mp4"});
        let json = json!({"demo": "a.dem", "crf": 20, "encoder_speed": "medium", "preset": ["h264", "small"],
            "formats": [{"name": "small", "ending": "mov", "options": "-vcodec prores_ks -profile:v 0"}],
            "blur": {"samples": 8, "trail": 20}, "sound": "both", "clips": [clip, old, blurred]});
        std::fs::write(&file, json.to_string()).unwrap();
        let job = Job::load(&file).unwrap();
        assert_eq!((job.crf, job.encoder_speed), (Some(20), Some("medium")));
        assert_eq!(job.clips[0].look.mute, ["radio", "music"]);
        let look = &job.clips[0].look;
        assert_eq!(
            (look.mark_kills_of, look.kill_seconds, look.own_kill_seconds),
            (Some(39734274), Some(3.0), Some(7.5))
        );
        assert_eq!(killrules::words(&look.kill_rules[1]), "killer=\"#3\" killer-name=\"The One\" seconds=\"4\"");
        assert_eq!(look.fakes.iter().map(|f| f.tick).collect::<Vec<_>>(), [1500, 1900]);
        assert_eq!(look.mute_sounds, ["weapons/ak47", "*music*"]);
        assert_eq!(layers::words(&look.layers[1]), "depth far=\"5000\" name=\"far away\"");
        assert_eq!(job.clips[1].look, Look::default());
        let blur = |clip: &Clip| clip.blur.map(|blur| (blur.samples, blur.shutter, blur.trail));
        let blurs: Vec<_> = job.clips.iter().map(|clip| (blur(clip), clip.sound)).collect();
        assert_eq!(blurs[1..], [(Some((8, 180.0, 20.0)), "both"), (Some((32, 90.0, 0.0)), "off")]);
        let names = |clip: &Clip| -> Vec<_> {
            job.files_of(clip).iter().map(|file| file.file_name().unwrap().to_string_lossy().into_owned()).collect()
        };
        assert_eq!(names(&job.clips[1]), ["b.mp4", "b small.mov", "b.wav"]);
        assert_eq!(names(&job.clips[2]), ["c.mp4", "c small.mov"]);
        job.save(&file).unwrap();
        let again = Job::load(&file).unwrap();
        assert_eq!((again.crf, again.encoder_speed), (job.crf, job.encoder_speed));
        assert!(
            again.clips.iter().zip(&job.clips).all(|(a, b)| a.look == b.look && a.blur == b.blur && a.sound == b.sound)
        );
        assert_eq!((again.files(), again.formats), (job.files(), job.formats));
    }
}

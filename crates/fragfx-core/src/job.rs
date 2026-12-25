//! Job files: reading and checking them before the game starts.
use crate::campath::{self, Point};
use crate::platform;
use serde_json::{Map, Value};
use std::collections::HashSet;
use std::fs::File;
use std::io::Read;
use std::path::{Path, PathBuf};

const STEAM_ID_BASE: u64 = 76561197960265728; // SteamID64 of account 0
const PRESETS: &[(&str, &str)] = &[("h264", ".mp4"), ("prores", ".mov")];
const HUD_CHOICES: &[&str] = &["full", "killfeed", "none"];
const LARGEST_JOB: u64 = 16 << 20; // bytes; so that a video that was opened by mistake is not read into memory
const PREROLL_SECONDS: f64 = 2.0; // the game needs this much of the demo before a clip

#[derive(Clone)]
pub struct Job {
    pub demo: Demo,
    pub width: i64,
    pub height: i64,
    pub fps: i64,
    pub preset: &'static str,
    pub clips: Vec<Clip>,
}

#[derive(Clone)]
pub struct Demo {
    pub path: PathBuf,
    pub map: String,
    pub ticks: i64,
    pub tickrate: f64,
}

#[derive(Clone)]
pub struct Clip {
    pub number: usize,
    pub start: i64,
    pub end: i64,
    pub view: View,
    pub hud: &'static str,
    pub output: PathBuf,
}

/// What a clip shows.
#[derive(Clone)]
pub enum View {
    /// The player with this account number.
    Player(u32),
    Path(Vec<Point>),
}

impl Demo {
    pub fn read(path: PathBuf) -> Result<Demo, String> {
        let shown = path.display();
        let mut header = Vec::new();
        File::open(&path)
            .and_then(|f| f.take(1072).read_to_end(&mut header))
            .map_err(|e| format!("demo: {}", crate::cannot_read(&path, &e)))?;
        if header.starts_with(b"PBDEMS2") {
            return Err(format!("demo: {shown} is a CS2 demo; only CS:GO demos can be rendered"));
        }
        if !header.starts_with(b"HL2DEMO") || header.len() < 1072 {
            return Err(format!("demo: {shown} is not a CS:GO demo"));
        }
        let four = |at: usize| [header[at], header[at + 1], header[at + 2], header[at + 3]];
        let seconds = f64::from(f32::from_le_bytes(four(1056)));
        let ticks = i32::from_le_bytes(four(1060));
        let tickrate = f64::from(ticks) / seconds;
        if !(seconds > 0.0 && seconds < 1e6 && (1.0..=1000.0).contains(&tickrate)) {
            return Err(format!("demo: {shown} is damaged or incomplete: its header has no usable length"));
        }
        let map = header[536..796].split(|&b| b == 0).next().unwrap_or_default();
        let map = String::from_utf8_lossy(map).into_owned();
        Ok(Demo { path, map, ticks: ticks.into(), tickrate })
    }
}

/// The settings of a job or a clip, with the place that problems are reported for.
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
        choices
            .iter()
            .find(|c| Some(**c) == value.as_str())
            .copied()
            .ok_or_else(|| format!("{}{key} must be one of: {}", self.place, choices.join(", ")))
    }

    /// Relative paths start at the folder of the job file.
    fn path(&self, key: &str) -> Result<PathBuf, String> {
        let value = self.values.get(key).and_then(Value::as_str).filter(|v| !v.is_empty());
        let value = value.ok_or_else(|| format!("{}{key} is missing", self.place))?;
        let path = crate::full_path(Path::new(value), self.folder);
        // The game gets this path in a command and in a list with one line for each clip.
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
    let text = text.strip_prefix("\u{feff}".as_bytes()).unwrap_or(&text); // some editors on Windows add this mark
    serde_json::from_slice(text).map_err(|e| {
        let hint = match String::from_utf8_lossy(text).contains(['\u{201c}', '\u{201d}', '\u{201e}']) {
            true => "; it has curly quotes, but needs straight ones: \"",
            false => "; look for a missing or extra comma, quote or bracket there",
        };
        format!("{shown} is not valid JSON: {e}{hint}")
    })
}

impl Job {
    /// Reads a job file and checks everything except whether the videos exist; see `check_outputs`.
    pub fn load(file: &Path) -> Result<Job, String> {
        let json = read_json(file)?;
        let values = json.as_object().ok_or("the job must be a JSON object")?;
        let file = std::path::absolute(file).map_err(|e| crate::cannot_read(file, &e))?;
        let folder = file.parent().unwrap_or(Path::new("/"));
        let settings = Settings { values, place: String::new(), folder };
        settings.only(&["demo", "width", "height", "fps", "preset", "clips"])?;

        let mut job = Job {
            preset: settings.choice("preset", &PRESETS.iter().map(|p| p.0).collect::<Vec<_>>())?,
            width: settings.integer("width", 640, 7680, Some(1280))?,
            height: settings.integer("height", 480, 4320, Some(720))?,
            fps: settings.integer("fps", 24, 2000, Some(60))?,
            demo: Demo::read(settings.path("demo")?)?,
            clips: Vec::new(),
        };
        let clips = values.get("clips").and_then(Value::as_array).filter(|c| !c.is_empty());
        let mut outputs = HashSet::new();
        for (i, clip) in clips.ok_or("clips must be a list with at least one clip")?.iter().enumerate() {
            let place = format!("clip {}: ", i + 1);
            let values = clip.as_object().ok_or_else(|| format!("{place}must be a JSON object"))?;
            let clip = job.read_clip(i + 1, &Settings { values, place, folder })?;
            if !outputs.insert(same_file(&clip.output)) {
                return Err(format!("clip {}: output {} is used twice", clip.number, clip.output.display()));
            }
            job.clips.push(clip);
        }
        Ok(job)
    }

    /// Fails if a clip has been recorded already. Videos are never overwritten.
    pub fn check_outputs(self) -> Result<Job, String> {
        match self.clips.iter().find(|c| c.output.exists()) {
            Some(c) => Err(format!("clip {}: output {} already exists", c.number, c.output.display())),
            None => Ok(self),
        }
    }

    fn read_clip(&self, number: usize, settings: &Settings) -> Result<Clip, String> {
        let place = &settings.place;
        settings.only(&["start", "end", "player", "camera", "hud", "output"])?;
        let earliest = (PREROLL_SECONDS * self.demo.tickrate) as i64 + 1;
        let start = settings.integer("start", earliest, self.demo.ticks, None)?;
        let end = settings.integer("end", 1, self.demo.ticks, None)?;
        if end <= start {
            return Err(format!("{place}end must be after start"));
        }
        let view =
            match (settings.values.get("player"), settings.values.get("camera")) {
                (Some(player), None) => View::Player(account(player).ok_or_else(|| {
                    format!("{place}player must be a SteamID64 in quotes, like \"76561198000000000\"")
                })?),
                (None, Some(_)) => {
                    View::Path(campath::load(&settings.path("camera")?).map_err(|e| format!("{place}camera: {e}"))?)
                }
                _ => return Err(format!("{place}needs either player or camera")),
            };
        let hud = settings.choice("hud", HUD_CHOICES)?;
        let output = settings.path("output")?;
        let extension = PRESETS.iter().find(|p| p.0 == self.preset).map_or("", |p| p.1);
        if !output.to_string_lossy().ends_with(extension) {
            return Err(format!("{place}output must end in {extension} for preset {}", self.preset));
        }
        let folder = output.parent().unwrap_or(Path::new("/"));
        if !platform::can_write(folder) {
            return Err(format!("{place}cannot write to folder {}", folder.display()));
        }
        Ok(Clip { number, start, end, view, hud, output })
    }
}

/// The same for all names of one new file: through links, and with other upper and lower case, which most Macs ignore.
fn same_file(path: &Path) -> (PathBuf, String) {
    let folder = path.parent().unwrap_or(path);
    let name = path.file_name().unwrap_or_default().to_string_lossy().to_lowercase();
    (folder.canonicalize().unwrap_or(folder.into()), name)
}

fn account(player: &Value) -> Option<u32> {
    let text = player.as_str().filter(|p| p.bytes().all(|b| b.is_ascii_digit()))?;
    let account = text.parse::<u64>().ok()?.checked_sub(STEAM_ID_BASE)?;
    u32::try_from(account).ok().filter(|a| *a > 0)
}

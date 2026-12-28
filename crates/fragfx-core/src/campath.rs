use serde::{Deserialize, Serialize, Serializer};
use serde_json::Value;
use std::collections::BTreeMap;
use std::ffi::{c_char, c_void};
use std::path::Path;

#[derive(Serialize, Deserialize, Clone, PartialEq, Debug)]
pub struct Point {
    #[serde(serialize_with = "whole_if_possible")]
    pub tick: f64,
    #[serde(flatten)]
    pub view: CameraView,
    #[serde(default, skip_serializing_if = "std::ops::Not::not")]
    pub selected: bool,
}

#[derive(Serialize, Deserialize, Clone, PartialEq, Debug)]
pub struct CameraView {
    pub position: [f64; 3],
    pub angles: [f64; 3],
    pub fov: f64,
}

#[derive(Serialize, Deserialize, Clone, Copy, Default, PartialEq, Debug)]
#[serde(rename_all = "lowercase")]
pub enum Way {
    #[default]
    Curve,
    Line,
}

#[derive(Serialize, Deserialize, Clone, Default, PartialEq, Debug)]
#[serde(default)]
pub struct Smooth {
    pub position: Way,
    pub angles: Way,
    pub fov: Way,
}

#[derive(Serialize, Deserialize, Clone, PartialEq, Debug)]
#[serde(default)]
pub struct CameraPath {
    pub points: Vec<Point>,
    #[serde(skip_serializing_if = "is_usual")]
    pub smooth: Smooth,
    #[serde(skip_serializing_if = "Clone::clone")]
    pub hold: bool,
    #[serde(skip_serializing_if = "is_usual")]
    pub offset: f64,
}

impl CameraPath {
    pub fn unselected(&self) -> CameraPath {
        let points = self.points.iter().map(|p| Point { selected: false, ..p.clone() }).collect();
        CameraPath { points, ..self.clone() }
    }
}

impl Default for CameraPath {
    fn default() -> CameraPath {
        CameraPath { points: Vec::new(), smooth: Smooth::default(), hold: true, offset: 0.0 }
    }
}

fn is_usual<T: Default + PartialEq>(value: &T) -> bool {
    *value == T::default()
}

#[allow(clippy::cast_possible_truncation, clippy::cast_precision_loss)]
fn whole_if_possible<S: Serializer>(value: &f64, serializer: S) -> Result<S::Ok, S::Error> {
    let whole = *value as i64;
    if whole as f64 == *value { serializer.serialize_i64(whole) } else { serializer.serialize_f64(*value) }
}

#[derive(Clone, Copy, PartialEq, Debug)]
pub struct Clock {
    pub zero: f64,
    pub rate: f64,
}

const NO_CLOCK: Clock = Clock { zero: 0.0, rate: 0.0 };

type Done = extern "C" fn(*mut c_void, bool, *const c_char, usize);
type Converted = Result<String, String>;

unsafe extern "C" {
    fn fragfx_convert_path(
        text: *const c_char,
        size: usize,
        least: usize,
        zero: f64,
        rate: f64,
        xml: bool,
        context: *mut c_void,
        done: Done,
    );
    fn fragfx_convert_views(text: *const c_char, size: usize, xml: bool, context: *mut c_void, done: Done);
    fn fragfx_is_xml(text: *const c_char, size: usize) -> bool;
}

extern "C" fn done(context: *mut c_void, ok: bool, text: *const c_char, size: usize) {
    let (converted, text) =
        unsafe { (&mut *context.cast::<Converted>(), std::slice::from_raw_parts(text.cast::<u8>(), size)) };
    let text = String::from_utf8_lossy(text).into_owned();
    *converted = if ok { Ok(text) } else { Err(text) };
}

fn convert(text: &[u8], least: usize, clock: Option<Clock>, xml: bool) -> Converted {
    let mut converted = Ok(String::new());
    let Clock { zero, rate } = clock.unwrap_or(NO_CLOCK);
    unsafe {
        fragfx_convert_path(
            text.as_ptr().cast(),
            text.len(),
            least,
            zero,
            rate,
            xml,
            (&raw mut converted).cast(),
            done,
        );
    }
    converted
}

fn convert_views(text: &[u8], xml: bool) -> Converted {
    let mut converted = Ok(String::new());
    unsafe { fragfx_convert_views(text.as_ptr().cast(), text.len(), xml, (&raw mut converted).cast(), done) };
    converted
}

pub const LEAST_TO_PLAY: usize = 2;

pub(crate) fn parse(text: &[u8], least: usize, clock: Option<Clock>) -> Result<CameraPath, String> {
    serde_json::from_str(&convert(text, least, clock, false)?).map_err(|e| e.to_string())
}

fn is_xml(text: &[u8]) -> bool {
    unsafe { fragfx_is_xml(text.as_ptr().cast(), text.len()) }
}

pub fn to_json(path: &CameraPath) -> Value {
    serde_json::to_value(path).unwrap_or_default()
}

pub fn load(file: &Path, clock: Option<Clock>) -> Result<CameraPath, String> {
    let text = std::fs::read(file).map_err(|e| crate::cannot_read(file, &e))?;
    parse(&text, LEAST_TO_PLAY, clock).map_err(|problem| format!("{}: {problem}", file.display()))
}

pub(crate) fn load_for_job(file: &Path) -> Result<CameraPath, String> {
    if std::fs::read(file).is_ok_and(|text| is_xml(&text)) {
        return Err(format!(
            "{}: this is a path of HLAE; open it in Studio or with afx_path load, save it as .json, and use that file",
            file.display()
        ));
    }
    load(file, None)
}

fn wants_xml(file: &Path) -> bool {
    file.extension().is_some_and(|ending| ending.eq_ignore_ascii_case("xml"))
}

pub fn save(path: &CameraPath, file: &Path, clock: Option<Clock>) -> Result<(), String> {
    let text = convert(to_json(path).to_string().as_bytes(), LEAST_TO_PLAY, clock, wants_xml(file))?;
    crate::replace_file(file, &text).map_err(|e| cannot_write(file, &e))
}

fn cannot_write(file: &Path, error: &std::io::Error) -> String {
    format!("cannot write {}: {error}", file.display())
}

pub type Views = BTreeMap<String, CameraView>;

#[derive(Serialize, Deserialize)]
struct ViewFile {
    views: Views,
}

pub fn load_views(file: &Path) -> Result<Views, String> {
    let text = std::fs::read(file).map_err(|e| crate::cannot_read(file, &e))?;
    parse_views(&text).map_err(|problem| format!("{}: {problem}", file.display()))
}

pub(crate) fn parse_views(text: &[u8]) -> Result<Views, String> {
    let file: ViewFile = serde_json::from_str(&convert_views(text, false)?).map_err(|e| e.to_string())?;
    Ok(file.views)
}

pub(crate) fn views_to_json(views: &Views) -> Value {
    serde_json::json!({ "views": views })
}

pub fn save_views(views: &Views, file: &Path) -> Result<(), String> {
    let text = convert_views(views_to_json(views).to_string().as_bytes(), wants_xml(file))?;
    crate::replace_file(file, &text).map_err(|e| cannot_write(file, &e))
}

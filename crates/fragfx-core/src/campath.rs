//! Camera path files. The rules are in src/core/campath.cpp, which the game library uses too.
use serde::{Deserialize, Serialize};
use serde_json::{Value, json};
use std::ffi::{c_char, c_int, c_void};
use std::path::Path;

#[derive(Serialize, Deserialize, Clone, PartialEq, Debug)]
pub struct Point {
    pub tick: i32,
    pub position: [f64; 3],
    pub angles: [f64; 3],
    pub fov: f64,
}

unsafe extern "C" {
    fn fragfx_read_path(
        text: *const c_char,
        size: usize,
        least: usize,
        context: *mut c_void,
        add: extern "C" fn(*mut c_void, c_int, *const f64),
        fail: extern "C" fn(*mut c_void, *const c_char, usize),
    );
}

type Parsed = Result<Vec<Point>, String>;

extern "C" fn add(context: *mut c_void, tick: c_int, view: *const f64) {
    // SAFETY: `context` is the `Parsed` in `parse`, and `view` points to seven numbers (campath.cpp).
    let (parsed, view) = unsafe { (&mut *context.cast::<Parsed>(), *view.cast::<[f64; 7]>()) };
    if let Ok(points) = parsed {
        let [x, y, z, pitch, yaw, roll, fov] = view;
        points.push(Point { tick, position: [x, y, z], angles: [pitch, yaw, roll], fov });
    }
}

extern "C" fn fail(context: *mut c_void, problem: *const c_char, size: usize) {
    // SAFETY: as in `add`; `problem` has `size` bytes.
    let (parsed, problem) =
        unsafe { (&mut *context.cast::<Parsed>(), std::slice::from_raw_parts(problem.cast::<u8>(), size)) };
    *parsed = Err(String::from_utf8_lossy(problem).into_owned());
}

/// A path that is being edited can have fewer points than one that is played.
pub const LEAST_TO_PLAY: usize = 2;

pub(crate) fn parse(text: &[u8], least: usize) -> Parsed {
    let mut parsed: Parsed = Ok(Vec::new());
    // SAFETY: the text and `parsed` outlive the call, which does not keep them.
    unsafe { fragfx_read_path(text.as_ptr().cast(), text.len(), least, (&raw mut parsed).cast(), add, fail) };
    parsed
}

pub fn to_json(points: &[Point]) -> Value {
    json!({ "points": points })
}

pub fn load(path: &Path) -> Parsed {
    let text = std::fs::read(path).map_err(|e| crate::cannot_read(path, &e))?;
    parse(&text, LEAST_TO_PLAY).map_err(|problem| format!("{}: {problem}", path.display()))
}

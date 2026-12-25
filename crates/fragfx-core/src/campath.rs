//! Camera path files. The rules are in src/core/campath.cpp, which the game library uses too.
use std::ffi::{c_char, c_int, c_void};
use std::path::Path;

#[derive(Clone)]
pub struct Point {
    pub tick: i32,
    /// Position, angles and field of view.
    pub view: [f64; 7],
}

unsafe extern "C" {
    fn fragfx_read_path(
        text: *const c_char,
        size: usize,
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
        points.push(Point { tick, view });
    }
}

extern "C" fn fail(context: *mut c_void, problem: *const c_char, size: usize) {
    // SAFETY: as in `add`; `problem` has `size` bytes.
    let (parsed, problem) =
        unsafe { (&mut *context.cast::<Parsed>(), std::slice::from_raw_parts(problem.cast::<u8>(), size)) };
    *parsed = Err(String::from_utf8_lossy(problem).into_owned());
}

fn parse(text: &[u8]) -> Parsed {
    let mut parsed: Parsed = Ok(Vec::new());
    // SAFETY: the text and `parsed` outlive the call, which does not keep them.
    unsafe { fragfx_read_path(text.as_ptr().cast(), text.len(), (&raw mut parsed).cast(), add, fail) };
    parsed
}

pub fn load(path: &Path) -> Parsed {
    let text = std::fs::read(path).map_err(|e| crate::cannot_read(path, &e))?;
    parse(&text).map_err(|problem| format!("{}: {problem}", path.display()))
}

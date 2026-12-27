//! Rules for the kill feed, and kills that are made up. What is allowed is in src/core/killrules.cpp, which the game
//! library uses too.
use serde_json::{Map, Value};
use std::ffi::{c_char, c_void};

/// Names and values.
pub type Options = Vec<(String, String)>;

#[derive(Clone, PartialEq, Debug)]
pub struct Fake {
    pub tick: i64,
    pub kill: Options,
}

unsafe extern "C" {
    fn fragfx_read_kill(
        words: *const c_char,
        size: usize,
        fake: bool,
        context: *mut c_void,
        add: extern "C" fn(*mut c_void, *const c_char, usize, *const c_char, usize),
        fail: extern "C" fn(*mut c_void, *const c_char, usize),
    );
    fn fragfx_is_sound_name(text: *const c_char, size: usize) -> bool;
}

type Parsed = Result<Options, String>;

/// # Safety
/// `text` must have `size` bytes.
pub(crate) unsafe fn copy(text: *const c_char, size: usize) -> String {
    // SAFETY: promised by the caller.
    String::from_utf8_lossy(unsafe { std::slice::from_raw_parts(text.cast::<u8>(), size) }).into_owned()
}

extern "C" fn add(context: *mut c_void, name: *const c_char, name_size: usize, value: *const c_char, size: usize) {
    // SAFETY: `context` is the `Parsed` in `read`, and the texts have these sizes (killrules.cpp).
    let (parsed, option) = unsafe { (&mut *context.cast::<Parsed>(), (copy(name, name_size), copy(value, size))) };
    if let Ok(options) = parsed {
        options.push(option);
    }
}

extern "C" fn fail(context: *mut c_void, problem: *const c_char, size: usize) {
    // SAFETY: as in `add`.
    let (parsed, problem) = unsafe { (&mut *context.cast::<Parsed>(), copy(problem, size)) };
    *parsed = Err(problem);
}

fn read(words: &str, fake: bool) -> Parsed {
    let mut parsed: Parsed = Ok(Vec::new());
    // SAFETY: the text and `parsed` outlive the call, which does not keep them.
    unsafe { fragfx_read_kill(words.as_ptr().cast(), words.len(), fake, (&raw mut parsed).cast(), add, fail) };
    parsed
}

/// As the game reads them.
pub(crate) fn words(options: &Options) -> String {
    options.iter().map(|(name, value)| format!("{name}=\"{value}\"")).collect::<Vec<_>>().join(" ")
}

/// The options, if they are a rule or, with `fake`, a made-up kill.
pub(crate) fn checked(options: &Options, fake: bool) -> Parsed {
    if options.iter().any(|(name, value)| name.contains(['"', ' ', '=']) || value.contains('"')) {
        return Err("names and values must not contain quotes".into());
    }
    read(&words(options), fake)
}

pub(crate) fn from_json(values: &Map<String, Value>, fake: bool) -> Parsed {
    let options = values.iter().map(|(name, value)| match value {
        Value::Bool(yes) => Ok((name.clone(), if *yes { "yes" } else { "no" }.into())),
        Value::Number(number) => Ok((name.clone(), number.to_string())),
        Value::String(text) => Ok((name.clone(), text.clone())),
        _ => Err(format!("{name} must be a text in quotes, a number, true or false")),
    });
    checked(&options.collect::<Result<_, _>>()?, fake)
}

pub(crate) fn to_json(options: &Options) -> Map<String, Value> {
    options.iter().map(|(name, value)| (name.clone(), value.clone().into())).collect()
}

pub(crate) fn check_seconds(seconds: f64) -> Result<f64, String> {
    read(&format!("show=yes seconds={seconds}"), false).map(|_| seconds)
}

pub(crate) fn is_sound_name(name: &str) -> bool {
    // SAFETY: the text has this many bytes, and the call does not keep it.
    unsafe { fragfx_is_sound_name(name.as_ptr().cast(), name.len()) }
}

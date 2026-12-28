//! Parts of the picture that get files of their own. What is allowed is in src/core/layers.cpp, which the game library
//! uses too.
use crate::killrules::{self, Options, copy};
use serde::{Deserialize, Serialize};
use serde_json::{Map, Value};
use std::ffi::{CStr, c_char, c_int, c_void};
use std::path::{Path, PathBuf};

const KIND: &str = "kind";
const RULES: &str = "rules";
const VARIABLES: &str = "variables";
/// In rules: the player that the clip is about.
const CLIP: &str = "clip";
/// In rules: the player whose view is shown.
pub(crate) const WATCHED: &str = "watched";

/// A layer as people write it: its kind, and the settings that differ from the usual ones.
#[derive(Clone, PartialEq, Debug, Serialize, Deserialize)]
#[serde(try_from = "Value", into = "Value")]
pub struct Layer {
    pub kind: String,
    /// Also the name, if it has one of its own.
    pub settings: Options,
    /// How things in the picture are drawn. The first that fits counts.
    pub rules: Vec<Options>,
}

#[derive(Clone, PartialEq, Debug, Serialize)]
pub struct LayerFile {
    pub name: String,
    /// A folder, if the layer has a picture for each frame.
    pub file: PathBuf,
}

unsafe extern "C" {
    fn fragfx_read_layers(
        lines: *const c_char,
        size: usize,
        video: *const c_char,
        video_size: usize,
        context: *mut c_void,
        add: extern "C" fn(*mut c_void, *const c_char, usize, *const c_char, usize),
        fail: extern "C" fn(*mut c_void, usize, *const c_char, usize),
    );
    fn fragfx_count_drawings(lines: *const c_char, size: usize) -> c_int;
    fn fragfx_layer_kinds(
        context: *mut c_void,
        add: extern "C" fn(*mut c_void, *const c_char, *const c_char, *const c_char),
    );
}

type Read = Result<Vec<LayerFile>, (usize, String)>;

extern "C" fn add(context: *mut c_void, name: *const c_char, name_size: usize, file: *const c_char, size: usize) {
    // SAFETY: `context` is the `Read` in `read`, and the texts have these sizes (layers.cpp).
    let (read, name, file) = unsafe { (&mut *context.cast::<Read>(), copy(name, name_size), copy(file, size)) };
    if let Ok(files) = read {
        files.push(LayerFile { name, file: file.into() });
    }
}

extern "C" fn fail(context: *mut c_void, line: usize, problem: *const c_char, size: usize) {
    // SAFETY: as in `add`.
    let (read, problem) = unsafe { (&mut *context.cast::<Read>(), copy(problem, size)) };
    *read = Err((line, problem));
}

extern "C" fn add_kind(context: *mut c_void, kind: *const c_char, setting: *const c_char, value: *const c_char) {
    // SAFETY: `context` is the list in `kinds`, and the texts end with a zero (layers.cpp).
    let (kinds, [kind, setting, value]) = unsafe {
        let texts = [kind, setting, value].map(|text| CStr::from_ptr(text).to_string_lossy().into_owned());
        (&mut *context.cast::<Vec<Layer>>(), texts)
    };
    match kinds.last_mut().filter(|last| last.kind == kind) {
        Some(last) => last.settings.push((setting, value)),
        None => kinds.push(Layer { kind, settings: vec![(setting, value)], rules: Vec::new() }),
    }
}

/// Each kind of layer with all its settings as they usually are.
pub fn kinds() -> Vec<Layer> {
    let mut kinds: Vec<Layer> = Vec::new();
    // SAFETY: `kinds` outlives the call, which does not keep it.
    unsafe { fragfx_layer_kinds((&raw mut kinds).cast(), add_kind) };
    kinds
}

/// How many times the game draws each picture while it records these layers.
pub fn drawings(layers: &[Layer]) -> usize {
    let lines = all_words(&for_player(layers, WATCHED), "\n");
    // SAFETY: the text outlives the call, which does not keep it.
    let count = unsafe { fragfx_count_drawings(lines.as_ptr().cast(), lines.len()) };
    usize::try_from(count).unwrap_or(1)
}

fn read(layers: &[Layer], video: &Path) -> Read {
    let settings = layers.iter().enumerate().flat_map(|(i, layer)| layer.settings.iter().map(move |s| (i + 1, s)));
    for (number, (name, value)) in settings {
        if value.contains(['"', '\n', '\r']) {
            return Err((number, format!("{name} must not contain quotes")));
        }
    }
    let lines = all_words(&for_player(layers, WATCHED), "\n");
    let video = video.to_string_lossy();
    let mut read: Read = Ok(Vec::new());
    // SAFETY: the texts and `read` outlive the call, which does not keep them.
    unsafe {
        let context = (&raw mut read).cast();
        fragfx_read_layers(lines.as_ptr().cast(), lines.len(), video.as_ptr().cast(), video.len(), context, add, fail);
    }
    read
}

/// As the game reads them.
pub(crate) fn words(layer: &Layer) -> String {
    let settings = layer.settings.iter().map(|(name, value)| format!(" {name}=\"{value}\""));
    let rules = layer.rules.iter().map(|rule| format!(" [{}]", killrules::words(rule)));
    layer.kind.clone() + &settings.chain(rules).collect::<String>()
}

fn players_of_clip(rule: &Options) -> impl Iterator<Item = &(String, String)> {
    rule.iter().filter(|(name, value)| name == "player" && value == CLIP)
}

/// Whether a rule is for the player that the clip is about.
pub(crate) fn need_player(layers: &[Layer]) -> bool {
    layers.iter().flat_map(|layer| &layer.rules).any(|rule| players_of_clip(rule).next().is_some())
}

/// With this player in the rules that are for the player of the clip.
pub(crate) fn for_player(layers: &[Layer], player: &str) -> Vec<Layer> {
    let mut layers = layers.to_vec();
    for (name, value) in layers.iter_mut().flat_map(|layer| &mut layer.rules).flatten() {
        if name == "player" && value == CLIP {
            *value = player.into();
        }
    }
    layers
}

pub(crate) fn all_words(layers: &[Layer], between: &str) -> String {
    layers.iter().map(words).collect::<Vec<_>>().join(between)
}

/// The video and everything that a recording of these layers makes besides it.
pub(crate) fn all_files(layers: &[Layer], video: &Path) -> Vec<PathBuf> {
    [video.to_path_buf()].into_iter().chain(files(layers, video).into_iter().map(|layer| layer.file)).collect()
}

/// What a recording of these layers makes besides the video.
pub(crate) fn files(layers: &[Layer], video: &Path) -> Vec<LayerFile> {
    let files = read(layers, video).unwrap_or_default();
    files.into_iter().filter(|layer| !layer.file.as_os_str().is_empty()).collect()
}

fn text(name: &str, value: &Value) -> Result<String, String> {
    match value {
        Value::Bool(on) => Ok(if *on { "on" } else { "off" }.to_string()),
        Value::Number(number) => Ok(number.to_string()),
        Value::String(text) => Ok(text.clone()),
        Value::Object(values) if name == VARIABLES => {
            let values = values.iter().map(|(name, value)| Ok(format!("{name}={}", text(name, value)?)));
            let all = values.collect::<Result<Vec<_>, String>>()?.join(",");
            Ok(if all.is_empty() { "none".into() } else { all })
        }
        _ => Err(format!("{name} must be a text in quotes, a number, true or false")),
    }
}

fn is_word(text: &str) -> bool {
    !text.is_empty() && !text.contains(char::is_whitespace) && !text.contains(['"', '=', '[', ']', '|'])
}

fn rules(value: &Value) -> Result<Vec<Options>, String> {
    let list = value.as_array().ok_or("rules must be a list")?;
    let rule = |value: &Value| {
        let options = value.as_object().ok_or("must be options in curly brackets")?;
        let option = |(name, value): (&String, &Value)| {
            let text = text(name, value)?;
            match is_word(name) && !text.contains(['"', '[', ']', '|', '\n', '\r']) {
                true => Ok((name.clone(), text)),
                false => Err(format!("{name} must not contain quotes or brackets")),
            }
        };
        options.iter().map(option).collect::<Result<Options, String>>()
    };
    list.iter().enumerate().map(|(i, value)| rule(value).map_err(|e| format!("rule {}: {e}", i + 1))).collect()
}

fn one(value: &Value) -> Result<Layer, String> {
    let layer = match value {
        Value::String(kind) => Layer { kind: kind.clone(), settings: Vec::new(), rules: Vec::new() },
        Value::Object(values) => {
            let kind = values.get(KIND).and_then(Value::as_str).ok_or("kind is missing")?;
            let settings = values.iter().filter(|(name, _)| *name != KIND && *name != RULES);
            let settings = settings.map(|(name, value)| match is_word(name) {
                true => Ok((name.clone(), text(name, value)?)),
                false => Err(format!("\"{name}\" is not the name of a setting")),
            });
            let rules = values.get(RULES).map(rules).transpose()?.unwrap_or_default();
            Layer { kind: kind.into(), settings: settings.collect::<Result<_, _>>()?, rules }
        }
        _ => return Err("must be a kind in quotes, or a kind and settings in curly brackets".into()),
    };
    match is_word(&layer.kind) {
        true => Ok(layer),
        false => Err(format!("\"{}\" is not a kind of layer", layer.kind)),
    }
}

impl TryFrom<Value> for Layer {
    type Error = String;
    fn try_from(value: Value) -> Result<Layer, String> {
        one(&value)
    }
}

impl From<Layer> for Value {
    fn from(layer: Layer) -> Value {
        let kind = (KIND.to_string(), Value::from(layer.kind));
        let settings = layer.settings.into_iter().map(|(name, value)| (name, value.into()));
        let rules = layer.rules.iter().map(killrules::to_json).collect::<Value>();
        let rules = (!layer.rules.is_empty()).then_some((RULES.to_string(), rules));
        Value::Object([kind].into_iter().chain(settings).chain(rules).collect::<Map<_, _>>())
    }
}

/// Whether these layers can be recorded together.
pub fn check(layers: &[Layer]) -> Result<(), String> {
    read(layers, Path::new("a.mp4")).map(drop).map_err(|(number, problem)| numbered(number, &problem))
}

fn numbered(number: usize, problem: &str) -> String {
    format!("number {number}: {problem}")
}

pub(crate) fn from_json(value: &Value) -> Result<Vec<Layer>, String> {
    let list = value.as_array().ok_or("must be a list, like [\"clean\", \"players\"]")?;
    let layers = list.iter().enumerate().map(|(i, layer)| one(layer).map_err(|e| numbered(i + 1, &e)));
    let layers = layers.collect::<Result<Vec<_>, _>>()?;
    check(&layers)?;
    Ok(layers)
}

pub(crate) fn to_json(layers: &[Layer]) -> Value {
    let layer = |layer: &Layer| match layer.settings.is_empty() && layer.rules.is_empty() {
        true => Value::from(layer.kind.clone()),
        false => Value::from(layer.clone()),
    };
    layers.iter().map(layer).collect()
}

#[cfg(test)]
mod tests {
    use super::*;
    use serde_json::json;

    #[test]
    fn layers_are_read_and_written() {
        let json = json!(["world", { "kind": "depth", "name": "far away", "far": 5000, "as": "exr", "weapon": false }]);
        let layers = from_json(&json).unwrap();
        assert_eq!(words(&layers[0]), "world");
        assert_eq!(from_json(&to_json(&layers)).unwrap(), layers);
        let files = files(&layers, Path::new("/v/a.b.mp4"));
        let names: Vec<_> = files.iter().map(|f| (f.name.as_str(), f.file.to_str().unwrap())).collect();
        assert_eq!(names, [("world", "/v/a.b world.mp4"), ("far away", "/v/a.b far away")]);
    }

    #[test]
    fn kinds_have_their_usual_settings() {
        let kinds = kinds();
        let names: Vec<_> = kinds.iter().map(|k| k.kind.as_str()).collect();
        assert_eq!(names, ["clean", "world", "players", "hud", "mask", "depth", "world-depth", "players-depth"]);
        assert_eq!(words(&kinds[3]), "hud record=\"on\" background=\"clear\" alpha=\"straight\"");
        assert_eq!((check(&kinds), drawings(&kinds), drawings(&[])), (Ok(()), 6, 1));
        assert_eq!(
            kinds[1].settings[..3],
            [("record", "on"), ("hud", "off"), ("bloom", "on")].map(|(a, b)| (a.into(), b.into()))
        );
        assert_eq!(json!(kinds[4]), json!({"kind": "mask", "record": "on", "weapon": "on"}));
    }

    #[test]
    fn looks_are_read_and_written() {
        let json = json!([
            { "kind": "players", "rules": [{ "player": "clip", "tint": "#ff8000" }, { "part": "figures", "look": "cover" }] },
            { "kind": "clean", "blur": true, "variables": { "mat_postprocess_enable": 0, "r_drawdecals": 0.5 } },
        ]);
        let layers = from_json(&json).unwrap();
        assert_eq!(words(&layers[0]), "players [player=\"clip\" tint=\"#ff8000\"] [look=\"cover\" part=\"figures\"]");
        assert_eq!(words(&layers[1]), "clean blur=\"on\" variables=\"mat_postprocess_enable=0,r_drawdecals=0.5\"");
        assert_eq!(from_json(&to_json(&layers)).unwrap(), layers);
        assert_eq!((need_player(&layers), need_player(&layers[1..]), drawings(&layers)), (true, false, 6));
        assert!(words(&for_player(&layers, "76561198000000000")[0]).contains("[player=\"76561198000000000\" tint"));
    }

    #[test]
    fn a_layer_that_is_off_has_no_file() {
        let layers = from_json(&json!(["hud", { "kind": "world", "record": false }])).unwrap();
        let files = files(&layers, Path::new("/v/a.mp4"));
        assert_eq!(files, [LayerFile { name: "hud".into(), file: "/v/a hud.mov".into() }]);
        assert_eq!((drawings(&layers), drawings(&layers[1..])), (3, 1));
    }

    #[test]
    fn mistakes_name_the_layer_and_what_is_possible() {
        for (wrong, problem) in [
            (json!("world"), "must be a list"),
            (json!(["world", "smoke"]), "number 2: unknown kind of layer 'smoke'. There are: clean, world, players"),
            (json!([3]), "number 1: must be a kind in quotes"),
            (json!([{ "far": 3 }]), "number 1: kind is missing"),
            (json!([{ "kind": "hud", "far": 3 }]), "number 1: a hud layer has the settings record, background, alpha"),
            (json!([{ "kind": "depth", "far": [3] }]), "number 1: far must be a text"),
            (
                json!([{ "kind": "clean", "rules": [{ "part": "wall" }] }]),
                "number 1: rule 1: part must be one of: map, sky",
            ),
            (json!([{ "kind": "clean", "rules": [{ "look": "hide" }, {}] }]), "number 1: rule 2: it is empty"),
            (
                json!([{ "kind": "clean", "rules": [{ "material": "a]b" }] }]),
                "number 1: rule 1: material must not contain",
            ),
            (json!([{ "kind": "clean", "rules": "hide" }]), "number 1: rules must be a list"),
            (json!([{ "kind": "hud", "rules": [{ "look": "hide" }] }]), "a hud layer has no rules"),
            (
                json!([{ "kind": "clean", "variables": { "sv_cheats": 1 } }]),
                "'sv_cheats' is not a variable of the picture",
            ),
            (json!([{ "kind": "depth", "far": 5 }]), "number 1: near must be smaller than far"),
            (json!([{ "kind": "depth", "a=b c": 5 }]), "number 1: \"a=b c\" is not the name of a setting"),
            (json!(["depth", "depth"]), "number 2: there is already a layer 'depth'"),
            (json!(["depth hud"]), "number 1: \"depth hud\" is not a kind of layer"),
            (json!([{ "kind": "depth", "name": "a/b" }]), "number 1: 'a/b' cannot be the name"),
            (json!(["hud", { "kind": "depth", "name": "a\"b" }]), "number 2: name must not contain quotes"),
        ] {
            let told = from_json(&wrong).unwrap_err();
            assert!(told.contains(problem), "{wrong}: {told}");
        }
    }
}

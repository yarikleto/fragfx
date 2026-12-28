use crate::killrules::{self, Options, copy};
use serde::{Deserialize, Serialize};
use serde_json::{Map, Value};
use std::ffi::{CStr, c_char, c_int, c_void};
use std::path::{Path, PathBuf};
use std::slice;

const KIND: &str = "kind";
const RULES: &str = "rules";
const VARIABLES: &str = "variables";
const CLIP: &str = "clip";
const EFFECTS: &str = "effects";
const FOLDER: &str = "folder";
const OFF: &str = "off";
const LISTS: [(&str, &str); 2] = [("effect_folders", FOLDER), ("effect_changes", "change")];
pub(crate) const WATCHED: &str = "watched";

#[derive(Clone, PartialEq, Debug, Serialize, Deserialize)]
#[serde(try_from = "Value", into = "Value")]
pub struct Layer {
    pub kind: String,
    pub settings: Options,
    pub rules: Vec<Options>,
}

#[derive(Clone, PartialEq, Debug, Serialize)]
pub struct LayerFile {
    pub name: String,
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
    fn fragfx_check_effects(
        lines: *const c_char,
        size: usize,
        width: c_int,
        height: c_int,
        context: *mut c_void,
        tell: extern "C" fn(*mut c_void, usize, c_int, *const c_char, usize),
    );
}

type Read = Result<Vec<LayerFile>, (usize, String)>;

extern "C" fn add(context: *mut c_void, name: *const c_char, name_size: usize, file: *const c_char, size: usize) {
    let (read, name, file) = unsafe { (&mut *context.cast::<Read>(), copy(name, name_size), copy(file, size)) };
    if let Ok(files) = read {
        files.push(LayerFile { name, file: file.into() });
    }
}

extern "C" fn fail(context: *mut c_void, line: usize, problem: *const c_char, size: usize) {
    let (read, problem) = unsafe { (&mut *context.cast::<Read>(), copy(problem, size)) };
    *read = Err((line, problem));
}

extern "C" fn add_kind(context: *mut c_void, kind: *const c_char, setting: *const c_char, value: *const c_char) {
    let (kinds, [kind, setting, value]) = unsafe {
        let texts = [kind, setting, value].map(|text| CStr::from_ptr(text).to_string_lossy().into_owned());
        (&mut *context.cast::<Vec<Layer>>(), texts)
    };
    match kinds.last_mut().filter(|last| last.kind == kind) {
        Some(last) => last.settings.push((setting, value)),
        None => kinds.push(Layer { kind, settings: vec![(setting, value)], rules: Vec::new() }),
    }
}

struct EffectProblem {
    layer: usize,
    is_missing: bool,
    text: String,
}

extern "C" fn tell(context: *mut c_void, layer: usize, is_missing: c_int, problem: *const c_char, size: usize) {
    let (problems, text) = unsafe { (&mut *context.cast::<Vec<EffectProblem>>(), copy(problem, size)) };
    problems.push(EffectProblem { layer, is_missing: is_missing != 0, text });
}

fn read_effects(layers: &[Layer], width: i64, height: i64) -> Vec<EffectProblem> {
    let lines = all_words(&for_player(layers, WATCHED), "\n");
    let [width, height] = [width, height].map(|size| c_int::try_from(size).unwrap_or(c_int::MAX));
    let mut problems: Vec<EffectProblem> = Vec::new();
    let context = (&raw mut problems).cast();
    unsafe { fragfx_check_effects(lines.as_ptr().cast(), lines.len(), width, height, context, tell) };
    problems
}

pub fn effect_problems(layer: &Layer, width: i64, height: i64) -> Vec<String> {
    read_effects(slice::from_ref(layer), width, height).into_iter().map(|problem| problem.text).collect()
}

pub fn check_effects(layers: &[Layer], width: i64, height: i64) -> Result<Vec<String>, String> {
    let problems = read_effects(layers, width, height);
    match problems.iter().find(|problem| problem.is_missing) {
        Some(missing) => Err(numbered(missing.layer, &missing.text)),
        None => Ok(problems.iter().map(|problem| numbered(problem.layer, &problem.text)).collect()),
    }
}

fn has_effects(layer: &Layer) -> bool {
    layer.settings.iter().any(|(name, value)| name == EFFECTS && value != OFF)
}

pub(crate) fn with_paths_from(layers: Vec<Layer>, folder: &Path) -> Vec<Layer> {
    let full = |mut layer: Layer| {
        for (name, value) in &mut layer.settings {
            if name == FOLDER || (name == EFFECTS && value != OFF) {
                *value = crate::full_path(Path::new(value), folder).to_string_lossy().into_owned();
            }
        }
        layer
    };
    layers.into_iter().map(full).collect()
}

pub fn with_effect_folders(layers: &[Layer], folders: &[String]) -> Vec<Layer> {
    let mut layers = layers.to_vec();
    for layer in layers.iter_mut().filter(|layer| has_effects(layer)) {
        for folder in folders {
            let setting = (FOLDER.to_string(), folder.clone());
            if !layer.settings.contains(&setting) {
                layer.settings.push(setting);
            }
        }
    }
    layers
}

pub(crate) fn are_too_many_folders(folders: &[String]) -> bool {
    let preset = (EFFECTS.to_string(), "/a.ini".to_string());
    let layer = Layer { kind: "clean".into(), settings: vec![preset], rules: Vec::new() };
    check(&with_effect_folders(&[layer], folders)).is_err()
}

pub fn kinds() -> Vec<Layer> {
    let mut kinds: Vec<Layer> = Vec::new();
    unsafe { fragfx_layer_kinds((&raw mut kinds).cast(), add_kind) };
    kinds
}

pub fn drawings(layers: &[Layer]) -> usize {
    let lines = all_words(&for_player(layers, WATCHED), "\n");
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
    unsafe {
        let context = (&raw mut read).cast();
        fragfx_read_layers(lines.as_ptr().cast(), lines.len(), video.as_ptr().cast(), video.len(), context, add, fail);
    }
    read
}

pub(crate) fn words(layer: &Layer) -> String {
    let settings = layer.settings.iter().map(|(name, value)| format!(" {name}=\"{value}\""));
    let rules = layer.rules.iter().map(|rule| format!(" [{}]", killrules::words(rule)));
    layer.kind.clone() + &settings.chain(rules).collect::<String>()
}

fn players_of_clip(rule: &Options) -> impl Iterator<Item = &(String, String)> {
    rule.iter().filter(|(name, value)| name == "player" && value == CLIP)
}

pub(crate) fn need_player(layers: &[Layer]) -> bool {
    layers.iter().flat_map(|layer| &layer.rules).any(|rule| players_of_clip(rule).next().is_some())
}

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

pub(crate) fn all_files(layers: &[Layer], video: &Path) -> Vec<PathBuf> {
    [video.to_path_buf()].into_iter().chain(files(layers, video).into_iter().map(|layer| layer.file)).collect()
}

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

fn texts(name: &str, each: &str, value: &Value) -> Result<Options, String> {
    let list = value.as_array().ok_or_else(|| format!("{name} must be a list of texts in quotes"))?;
    let texts = list.iter().map(|one| match one.as_str() {
        Some(text) if !text.is_empty() => Ok((each.to_string(), text.to_string())),
        _ => Err(format!("{name} must be a list of texts in quotes")),
    });
    texts.collect()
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
            let settings = settings.map(|(name, value)| match LISTS.iter().find(|(list, _)| list == name) {
                Some((_, each)) => texts(name, each, value),
                None if is_word(name) => Ok(vec![(name.clone(), text(name, value)?)]),
                None => Err(format!("\"{name}\" is not the name of a setting")),
            });
            let rules = values.get(RULES).map(rules).transpose()?.unwrap_or_default();
            let settings = settings.collect::<Result<Vec<_>, _>>()?.concat();
            Layer { kind: kind.into(), settings, rules }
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
        let (listed, single): (Options, Options) =
            layer.settings.into_iter().partition(|(name, _)| LISTS.iter().any(|(_, each)| each == name));
        let settings = single.into_iter().map(|(name, value)| (name, value.into()));
        let lists = LISTS.iter().filter_map(|(list, each)| {
            let texts: Vec<_> = listed.iter().filter(|(name, _)| name == each).map(|(_, text)| text.clone()).collect();
            (!texts.is_empty()).then(|| (list.to_string(), Value::from(texts)))
        });
        let rules = layer.rules.iter().map(killrules::to_json).collect::<Value>();
        let rules = (!layer.rules.is_empty()).then_some((RULES.to_string(), rules));
        Value::Object([kind].into_iter().chain(settings).chain(lists).chain(rules).collect::<Map<_, _>>())
    }
}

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
    fn effects_are_read_and_written() {
        let json = json!([{ "kind": "clean", "effects": "film.ini", "effect_folders": ["../shaders", "/a b"],
            "effect_changes": ["Add.fx Amount 0.5", "Half@Add.fx off"] }, { "kind": "world", "effects": "off" }]);
        let layers = from_json(&json).unwrap();
        assert_eq!(from_json(&to_json(&layers)).unwrap(), layers);
        assert_eq!(to_json(&layers)[0]["effect_changes"], json[0]["effect_changes"]);
        let layers = with_effect_folders(&with_paths_from(layers, Path::new("/v/jobs")), &["/a b".into(), "/c".into()]);
        let words_of_first = words(&layers[0]);
        for part in [
            "effects=\"/v/jobs/film.ini\"",
            "change=\"Add.fx Amount 0.5\" change=\"Half@Add.fx off\"",
            "folder=\"/v/shaders\" folder=\"/a b\"",
            "folder=\"/c\"",
        ] {
            assert!(words_of_first.contains(part), "{words_of_first}");
        }
        assert_eq!(words_of_first.matches("folder=").count(), 3);
        assert_eq!(words(&layers[1]), "world effects=\"off\"");
    }

    #[test]
    fn effects_are_checked_without_the_game() {
        let samples = concat!(env!("CARGO_MANIFEST_DIR"), "/../../tests/effects");
        let check = |preset: &str| {
            let layers = from_json(&json!(["world", { "kind": "clean", "effects": format!("{samples}/{preset}") }]));
            check_effects(&layers.unwrap(), 1280, 720)
        };
        assert_eq!(check("film.ini"), Ok(Vec::new()));
        assert!(check("gone.ini").unwrap_err().starts_with("number 2: "));
        let problems = check("problems.ini").unwrap();
        assert_eq!(problems.len(), 6);
        assert!(problems[0].starts_with("number 2: the effect Needs is left out: it needs the file NotThere.fxh"));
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
            (json!([{ "kind": "clean", "effect_folders": "a" }]), "number 1: effect_folders must be a list of texts"),
            (json!([{ "kind": "clean", "effect_changes": ["a"] }]), "number 1: 'a' is not a change of an effect"),
            (
                json!([{ "kind": "clean", "effect_changes": ["a.fx b 1"] }]),
                "number 1: changes of effects need a preset",
            ),
            (json!([{ "kind": "hud", "effects": "a.ini" }]), "a hud layer has the settings record"),
            (json!(["depth hud"]), "number 1: \"depth hud\" is not a kind of layer"),
            (json!([{ "kind": "depth", "name": "a/b" }]), "number 1: 'a/b' cannot be the name"),
            (json!(["hud", { "kind": "depth", "name": "a\"b" }]), "number 2: name must not contain quotes"),
        ] {
            let told = from_json(&wrong).unwrap_err();
            assert!(told.contains(problem), "{wrong}: {told}");
        }
    }
}

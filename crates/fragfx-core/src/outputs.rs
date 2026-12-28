use crate::layers::{self, Layer};
use serde::{Deserialize, Serialize};
use serde_json::{Value, json};
use std::ffi::{CStr, CString, c_char, c_int, c_void};
use std::path::{Path, PathBuf};

pub const SOUND_CHOICES: &[&str] = &["video", "file", "both", "off"];
pub(crate) const H264: &str = "h264";
const VIDEO_ENDINGS: [&str; 3] = [".mp4", ".mov", ".mkv"];
const USUAL_SHUTTER: f64 = 180.0;

#[derive(Serialize, Deserialize, Clone, PartialEq, Debug)]
#[serde(deny_unknown_fields)]
pub struct Format {
    pub name: String,
    pub ending: String,
    pub options: String,
}

#[derive(Serialize, Clone, PartialEq, Debug)]
#[serde(rename_all = "camelCase")]
pub struct KnownFormat {
    #[serde(flatten)]
    pub format: Format,
    pub built_in: bool,
    pub pictures: bool,
    pub transparent: bool,
}

#[derive(Clone, PartialEq, Debug)]
pub struct Formats {
    pub names: String,
    pub own: Vec<Format>,
}

#[derive(Serialize, Deserialize, Clone, Copy, PartialEq, Debug)]
#[serde(deny_unknown_fields)]
pub struct Blur {
    pub samples: i32,
    #[serde(default = "usual_shutter")]
    pub shutter: f64,
    #[serde(default)]
    pub trail: f64,
}

fn usual_shutter() -> f64 {
    USUAL_SHUTTER
}

#[derive(Serialize, Deserialize, Clone, PartialEq, Debug)]
#[serde(default)]
pub struct Choices {
    pub own: Vec<Format>,
    pub blur: Option<Blur>,
    pub sound: String,
}

impl Default for Choices {
    fn default() -> Choices {
        Choices { own: Vec::new(), blur: None, sound: SOUND_CHOICES[0].into() }
    }
}

#[derive(Clone, PartialEq, Debug)]
pub struct OutputFile {
    pub layer: String,
    pub file: PathBuf,
}

type AddFormat = extern "C" fn(*mut c_void, *const c_char, *const c_char, *const c_char, bool, bool, bool);
type AddFile = extern "C" fn(*mut c_void, *const c_char, *const c_char);
type Fail = extern "C" fn(*mut c_void, *const c_char);

unsafe extern "C" {
    fn fragfx_read_formats(lines: *const c_char, context: *mut c_void, add: AddFormat, fail: Fail);
    fn fragfx_list_files(
        video: *const c_char,
        names: *const c_char,
        own: *const c_char,
        sound: *const c_char,
        layers: *const c_char,
        context: *mut c_void,
        add: AddFile,
        fail: Fail,
    );
    fn fragfx_check_blur(
        samples: c_int,
        degrees: f64,
        trail: f64,
        pictures_per_second: c_int,
        context: *mut c_void,
        fail: Fail,
    );
}

type Listed<T> = Result<Vec<T>, String>;

unsafe fn text(text: *const c_char) -> String {
    unsafe { CStr::from_ptr(text) }.to_string_lossy().into_owned()
}

fn list_of<'a, T>(context: *mut c_void) -> &'a mut Listed<T> {
    unsafe { &mut *context.cast() }
}

extern "C" fn add_format(
    context: *mut c_void,
    name: *const c_char,
    ending: *const c_char,
    options: *const c_char,
    built_in: bool,
    pictures: bool,
    transparent: bool,
) {
    let [name, ending, options] = [name, ending, options].map(|one| unsafe { text(one) });
    if let Ok(list) = list_of(context) {
        list.push(KnownFormat { format: Format { name, ending, options }, built_in, pictures, transparent });
    }
}

extern "C" fn add_file(context: *mut c_void, layer: *const c_char, file: *const c_char) {
    let [layer, file] = [layer, file].map(|one| unsafe { text(one) });
    if let Ok(list) = list_of(context) {
        list.push(OutputFile { layer, file: file.into() });
    }
}

extern "C" fn fail<T>(context: *mut c_void, problem: *const c_char) {
    *list_of::<T>(context) = Err(unsafe { text(problem) });
}

fn for_c(text: &str) -> Result<CString, String> {
    CString::new(text).map_err(|_| "a text has a character that is not allowed".into())
}

fn lines(own: &[Format]) -> Result<String, String> {
    let line = |format: &Format| {
        let Format { name, ending, options } = format;
        let is_word = |word: &str| !word.is_empty() && !word.contains(char::is_whitespace);
        match is_word(name) && is_word(ending) && !options.contains(['\n', '\r']) {
            true => Ok(format!("{name} {ending} {options}\n")),
            false => {
                Err(format!("the format {name:?} needs a name and an ending without spaces, and options in one line"))
            }
        }
    };
    own.iter().map(line).collect()
}

pub fn known(own: &[Format]) -> Result<Vec<KnownFormat>, String> {
    let lines = for_c(&lines(own)?)?;
    let mut list: Listed<KnownFormat> = Ok(Vec::new());
    unsafe { fragfx_read_formats(lines.as_ptr(), (&raw mut list).cast(), add_format, fail::<KnownFormat>) };
    list
}

pub fn checked(own: &[Format]) -> Result<Vec<Format>, String> {
    Ok(known(own)?.into_iter().filter(|known| !known.built_in).map(|known| known.format).collect())
}

impl Blur {
    pub fn check(&self, pictures_per_second: i64) -> Result<(), String> {
        let mut problem: Listed<()> = Ok(Vec::new());
        let speed = c_int::try_from(pictures_per_second).unwrap_or(c_int::MAX);
        let context = (&raw mut problem).cast();
        unsafe { fragfx_check_blur(self.samples, self.shutter, self.trail, speed, context, fail::<()>) };
        problem.map(drop)
    }

    pub(crate) fn words(&self) -> String {
        format!("{} {} {}", self.samples, self.shutter, self.trail)
    }

    pub(crate) fn from_json(value: &Value) -> Result<Option<Blur>, String> {
        if value == "off" {
            return Ok(None);
        }
        let example = "must be \"off\", or numbers in curly brackets, like {\"samples\": 16, \"shutter\": 180}";
        Blur::deserialize(value).map(Some).map_err(|_| example.into())
    }

    pub(crate) fn to_json(blur: Option<Blur>) -> Value {
        blur.map_or("off".into(), |blur| json!(blur))
    }
}

impl Formats {
    pub fn list(&self) -> impl Iterator<Item = &str> {
        self.names.split(',')
    }

    pub fn has(&self, name: &str) -> bool {
        self.list().any(|one| one == name)
    }

    pub fn files(&self, layers: &[Layer], sound: &str, video: &Path) -> Result<Vec<OutputFile>, String> {
        let [video, names, own, sound, layers] = [
            for_c(&video.to_string_lossy())?,
            for_c(&self.names)?,
            for_c(&lines(&self.own)?)?,
            for_c(sound)?,
            for_c(&layers::lines(layers))?,
        ];
        let mut list: Listed<OutputFile> = Ok(Vec::new());
        unsafe {
            let context = (&raw mut list).cast();
            let [video, names, own] = [&video, &names, &own].map(|text| text.as_ptr());
            fragfx_list_files(
                video,
                names,
                own,
                sound.as_ptr(),
                layers.as_ptr(),
                context,
                add_file,
                fail::<OutputFile>,
            );
        }
        list
    }

    pub fn video(&self, video: &Path) -> Result<PathBuf, String> {
        Ok(self.files(&[], "off", video)?.swap_remove(0).file)
    }

    pub fn ending(&self) -> Result<String, String> {
        let name = self.list().next().unwrap_or_default();
        let known = known(&self.own)?.into_iter().find(|known| known.format.name == name);
        let video = known.filter(|known| !known.pictures);
        Ok(video.map_or(String::new(), |known| format!(".{}", known.format.ending)))
    }

    pub(crate) fn is_like(&self, other: &Formats) -> bool {
        let own = |formats: &Formats| -> Vec<Format> {
            formats.own.iter().filter(|one| formats.has(&one.name)).cloned().collect()
        };
        self.names == other.names && own(self) == own(other)
    }

    pub fn learn(&mut self, own: &[Format]) -> bool {
        let before = self.own.clone();
        for format in own.iter().filter(|format| !self.list().any(|name| name == format.name)).collect::<Vec<_>>() {
            match self.own.iter_mut().find(|one| one.name == format.name) {
                Some(old) => old.clone_from(format),
                None => self.own.push(format.clone()),
            }
        }
        self.own != before
    }

    pub fn check(&self, layers: &[Layer]) -> Result<(), String> {
        self.files(layers, SOUND_CHOICES[0], Path::new("/a")).map(drop)
    }

    pub(crate) fn names_from_json(value: &Value) -> Option<String> {
        let names = match value {
            Value::Array(list) => list.iter().map(Value::as_str).collect::<Option<Vec<_>>>()?,
            _ => vec![value.as_str()?],
        };
        (!names.is_empty() && !names.iter().any(|name| name.contains(','))).then(|| names.join(","))
    }

    pub(crate) fn names_to_json(&self) -> Value {
        if self.names.contains(',') { self.list().collect() } else { self.names.as_str().into() }
    }
}

pub(crate) fn without_ending(name: &str) -> &str {
    VIDEO_ENDINGS.iter().find_map(|ending| name.strip_suffix(ending)).unwrap_or(name)
}

impl Choices {
    pub(crate) fn line(&self) -> Result<String, String> {
        let blur = self.blur.map_or("off".into(), |blur| blur.words());
        let own = lines(&self.own)?;
        let parts = [self.sound.as_str(), &blur].into_iter().chain(own.lines());
        Ok(parts.collect::<Vec<_>>().join("|"))
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    use serde_json::json;

    fn format(name: &str, ending: &str, options: &str) -> Format {
        Format { name: name.into(), ending: ending.into(), options: options.into() }
    }

    fn names(files: &[OutputFile]) -> Vec<&str> {
        files.iter().map(|one| one.file.to_str().unwrap()).collect()
    }

    #[test]
    fn files_have_the_same_names_as_in_the_game() {
        let own = vec![format("small", "mp4", "-c:v libx264 -crf 26")];
        let formats = Formats { names: "prores,small".into(), own };
        let layers = layers::from_json(&json!(["world", {"kind": "players", "format": "png"}])).unwrap();
        let files = formats.files(&layers, "both", Path::new("/v/a.b.mov")).unwrap();
        assert_eq!(
            names(&files),
            ["/v/a.b.mov", "/v/a.b small.mp4", "/v/a.b world.mov", "/v/a.b players", "/v/a.b.wav"]
        );
        assert_eq!(files.iter().map(|one| one.layer.as_str()).collect::<String>(), "worldplayers");
        assert_eq!(formats.ending().unwrap(), ".mov");
        assert_eq!(formats.video(Path::new("/v/r1. x")).unwrap(), Path::new("/v/r1. x.mov"));
        let pictures = Formats { names: "png".into(), own: Vec::new() };
        assert_eq!(names(&pictures.files(&[], "video", Path::new("/v/a")).unwrap()), ["/v/a", "/v/a.wav"]);
        assert_eq!(pictures.ending().unwrap(), "");
    }

    #[test]
    fn formats_follow_the_rules_of_the_console() {
        let list = known(&[format("small", "mp4", "-vcodec libx264  -crf 26")]).unwrap();
        let built_in: Vec<_> = list.iter().filter(|one| one.built_in).map(|one| one.format.name.as_str()).collect();
        assert_eq!(built_in, ["h264", "prores", "hevc", "prores4444", "lossless", "png"]);
        assert_eq!(list.last().unwrap().format, format("small", "mp4", "-c:v libx264 -crf 26"));
        for (wrong, problem) in [
            (format("small", "mp4", "-c:v libx264 -passlogfile x"), "the format small: "),
            (format("small", "mp4", "-c:v libx264 -passlogfile x"), "-passlogfile"),
            (format("prores", "mov", "-c:v prores_ks"), "built in"),
            (format("a b", "mp4", "-c:v libx264"), "without spaces"),
            (format("a", "mp4", "-c:v libx264\nb mp4 -c:v libx264"), "in one line"),
            (format("a", "mp4", "-c:v libx264\0"), "not allowed"),
        ] {
            let told = checked(std::slice::from_ref(&wrong)).unwrap_err();
            assert!(told.contains(problem), "{wrong:?}: {told}");
        }
        let twelve = Formats { names: "h264,prores,hevc,png".into(), own: Vec::new() };
        let layers: Vec<_> =
            ["clean", "world", "mask"].iter().map(|kind| json!({"kind": kind, "format": "h264,prores,png"})).collect();
        let layers = layers::from_json(&layers.into()).unwrap();
        assert!(twelve.check(&layers[..2]).is_ok());
        assert!(twelve.check(&layers).unwrap_err().contains("at most 12 files"));
    }

    #[test]
    fn blur_is_read_and_checked() {
        let blur = Blur::from_json(&json!({"samples": 16})).unwrap().unwrap();
        assert_eq!((blur, blur.words()), (Blur { samples: 16, shutter: 180.0, trail: 0.0 }, "16 180 0".into()));
        assert_eq!(Blur::from_json(&json!("off")), Ok(None));
        assert_eq!(Blur::from_json(&Blur::to_json(Some(blur))), Ok(Some(blur)));
        for wrong in [json!(16), json!({"samples": 2.5}), json!({"samples": 8, "shuter": 90}), json!({})] {
            assert!(Blur::from_json(&wrong).is_err(), "{wrong}");
        }
        assert_eq!(blur.check(60), Ok(()));
        assert!(blur.check(2000).unwrap_err().contains("samples are possible"));
        assert!(Blur { samples: 1, ..blur }.check(60).unwrap_err().contains("from 2 to 64"));
    }

    #[test]
    fn choices_fit_in_one_line() {
        assert_eq!(Choices::default().line().unwrap(), "video|off");
        let blur = Some(Blur { samples: 8, shutter: 90.5, trail: 10.0 });
        let own = vec![format("small", "mp4", "-c:v libx264"), format("tiny", "mkv", "-c:v ffv1")];
        let line = Choices { own, blur, sound: "both".into() }.line().unwrap();
        assert_eq!(line, "both|8 90.5 10|small mp4 -c:v libx264|tiny mkv -c:v ffv1");
    }
}

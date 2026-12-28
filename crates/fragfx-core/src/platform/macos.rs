use std::env;
use std::ffi::{OsString, c_void};
use std::path::{Path, PathBuf};
use std::process::Command;
use std::ptr;

pub const GAME: &str = "csgo_osx64";
pub const LIBRARY: &str = "libafx.dylib";
pub const FFMPEG_FOLDERS: &[&str] = &["/opt/homebrew/bin", "/usr/local/bin", "/usr/bin"];
pub const INSTALL_FFMPEG: &str = "brew install ffmpeg";

pub fn default_game_dir() -> PathBuf {
    let home = env::home_dir().unwrap_or_default();
    home.join("Library/Application Support/Steam/steamapps/common/csgo legacy")
}

pub fn steam_accounts() -> PathBuf {
    env::home_dir().unwrap_or_default().join("Library/Application Support/Steam/userdata")
}

pub fn settings_dir() -> PathBuf {
    env::home_dir().unwrap_or_default().join("Library/Application Support/FragFX")
}

pub fn control_address() -> PathBuf {
    settings_dir().join("game.socket")
}

pub fn videos_dir() -> PathBuf {
    env::home_dir().unwrap_or_default().join("Movies")
}

pub fn steam_is_running() -> bool {
    super::unix::is_running("steam_osx")
}

pub fn game_is_running() -> bool {
    super::unix::is_running(GAME)
}

pub fn system_check() -> Option<(&'static str, Result<String, String>)> {
    if !cfg!(target_arch = "aarch64") {
        return None;
    }
    let installed = Path::new("/Library/Apple/usr/libexec/oah/libRosettaRuntime").exists();
    let problem = "Rosetta is not installed. Run: softwareupdate --install-rosetta".to_string();
    Some(("Rosetta", if installed { Ok("installed".into()) } else { Err(problem) }))
}

pub fn game_command(game_dir: &Path, libraries: &[OsString]) -> Command {
    let mut command = Command::new(game_dir.join(GAME));
    let folders = [game_dir.join("bin"), game_dir.join("bin/osx64")];
    command
        .env("DYLD_LIBRARY_PATH", folders.map(PathBuf::into_os_string).join(":".as_ref()))
        .env("DYLD_INSERT_LIBRARIES", libraries.join(":".as_ref()));
    super::unix::limit_open_files(&mut command, 2048);
    command
}

pub struct DisplayMode {
    pub width: i64,
    pub height: i64,
    pub pixels: i64,
    pub refresh_rate: i64,
    pub id: i32,
}

type Ref = *const c_void;

#[link(name = "CoreFoundation", kind = "framework")]
unsafe extern "C" {
    static kCFBooleanTrue: Ref;
    static kCFTypeDictionaryKeyCallBacks: c_void;
    static kCFTypeDictionaryValueCallBacks: c_void;
    fn CFDictionaryCreate(a: Ref, keys: *const Ref, values: *const Ref, n: isize, k: Ref, v: Ref) -> Ref;
    fn CFArrayGetCount(array: Ref) -> isize;
    fn CFArrayGetValueAtIndex(array: Ref, at: isize) -> Ref;
    fn CFRelease(object: Ref);
}

#[link(name = "CoreGraphics", kind = "framework")]
unsafe extern "C" {
    static kCGDisplayShowDuplicateLowResolutionModes: Ref;
    fn CGMainDisplayID() -> u32;
    fn CGDisplayCopyDisplayMode(display: u32) -> Ref;
    fn CGDisplayCopyAllDisplayModes(display: u32, options: Ref) -> Ref;
    fn CGDisplayModeGetWidth(mode: Ref) -> usize;
    fn CGDisplayModeGetHeight(mode: Ref) -> usize;
    fn CGDisplayModeGetPixelWidth(mode: Ref) -> usize;
    fn CGDisplayModeGetPixelHeight(mode: Ref) -> usize;
    fn CGDisplayModeGetRefreshRate(mode: Ref) -> f64;
    fn CGDisplayModeGetIODisplayModeID(mode: Ref) -> i32;
    fn CGDisplayModeIsUsableForDesktopGUI(mode: Ref) -> bool;
    fn CGBeginDisplayConfiguration(config: *mut Ref) -> i32;
    fn CGConfigureDisplayWithDisplayMode(config: Ref, display: u32, mode: Ref, options: Ref) -> i32;
    fn CGCompleteDisplayConfiguration(config: Ref, option: u32) -> i32;
    fn CGCancelDisplayConfiguration(config: Ref) -> i32;
    fn CGRestorePermanentDisplayConfiguration();
}

struct Owned(Ref);

impl Owned {
    fn new(object: Ref) -> Option<Owned> {
        (!object.is_null()).then_some(Owned(object))
    }
}

impl Drop for Owned {
    fn drop(&mut self) {
        unsafe { CFRelease(self.0) };
    }
}

unsafe fn describe(mode: Ref) -> DisplayMode {
    unsafe {
        DisplayMode {
            width: CGDisplayModeGetWidth(mode) as i64,
            height: CGDisplayModeGetHeight(mode) as i64,
            pixels: (CGDisplayModeGetPixelWidth(mode) * CGDisplayModeGetPixelHeight(mode)) as i64,
            refresh_rate: CGDisplayModeGetRefreshRate(mode).round() as i64,
            id: CGDisplayModeGetIODisplayModeID(mode),
        }
    }
}

fn all_modes() -> Option<(Owned, Vec<Ref>)> {
    unsafe {
        let (key, value) = (kCGDisplayShowDuplicateLowResolutionModes, kCFBooleanTrue);
        let (keys, values) = (&raw const kCFTypeDictionaryKeyCallBacks, &raw const kCFTypeDictionaryValueCallBacks);
        let options = Owned::new(CFDictionaryCreate(ptr::null(), &key, &value, 1, keys, values))?;
        let list = Owned::new(CGDisplayCopyAllDisplayModes(CGMainDisplayID(), options.0))?;
        let modes = (0..CFArrayGetCount(list.0)).map(|at| CFArrayGetValueAtIndex(list.0, at));
        let modes = modes.filter(|m| CGDisplayModeIsUsableForDesktopGUI(*m)).collect();
        Some((list, modes))
    }
}

pub fn display_modes() -> Option<(DisplayMode, Vec<DisplayMode>)> {
    let (_list, modes) = all_modes()?;
    unsafe {
        let now = Owned::new(CGDisplayCopyDisplayMode(CGMainDisplayID()))?;
        Some((describe(now.0), modes.into_iter().map(|m| describe(m)).collect()))
    }
}

pub struct ChangedDisplay(());

impl Drop for ChangedDisplay {
    fn drop(&mut self) {
        unsafe { CGRestorePermanentDisplayConfiguration() };
    }
}

pub fn change_display(mode: &DisplayMode) -> Option<ChangedDisplay> {
    const FOR_APP_ONLY: u32 = 0;
    let (_list, modes) = all_modes()?;
    unsafe {
        let mode = modes.into_iter().find(|m| CGDisplayModeGetIODisplayModeID(*m) == mode.id)?;
        let mut config = ptr::null();
        if CGBeginDisplayConfiguration(&mut config) != 0 {
            return None;
        }
        if CGConfigureDisplayWithDisplayMode(config, CGMainDisplayID(), mode, ptr::null()) != 0 {
            CGCancelDisplayConfiguration(config);
            return None;
        }
        (CGCompleteDisplayConfiguration(config, FOR_APP_ONLY) == 0).then_some(ChangedDisplay(()))
    }
}

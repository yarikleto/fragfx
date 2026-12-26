use std::env;
use std::ffi::OsString;
use std::path::{Path, PathBuf};
use std::process::Command;

pub const GAME: &str = "csgo_osx64";
pub const LIBRARY: &str = "libafx.dylib";
/// Where ffmpeg is looked for after PATH. Programs started from the Finder have a very short PATH.
pub const FFMPEG_FOLDERS: &[&str] = &["/opt/homebrew/bin", "/usr/local/bin", "/usr/bin"];
pub const INSTALL_FFMPEG: &str = "brew install ffmpeg";

pub fn default_game_dir() -> PathBuf {
    let home = env::home_dir().unwrap_or_default();
    home.join("Library/Application Support/Steam/steamapps/common/csgo legacy")
}

/// Where programs keep their settings.
pub fn settings_dir() -> PathBuf {
    env::home_dir().unwrap_or_default().join("Library/Application Support/FragFX")
}

pub fn control_address() -> PathBuf {
    settings_dir().join("game.socket")
}

/// Where people look for their videos.
pub fn videos_dir() -> PathBuf {
    env::home_dir().unwrap_or_default().join("Movies")
}

pub fn steam_is_running() -> bool {
    super::unix::is_running("steam_osx")
}

pub fn game_is_running() -> bool {
    super::unix::is_running(GAME)
}

/// What this computer needs to run the game's program at all: a name, and the problem if it is missing.
pub fn system_check() -> Option<(&'static str, Result<String, String>)> {
    // The game is x86_64 only. This part of the universal program runs only on Apple Silicon.
    if !cfg!(target_arch = "aarch64") {
        return None;
    }
    let installed = Path::new("/Library/Apple/usr/libexec/oah/libRosettaRuntime").exists();
    let problem = "Rosetta is not installed. Run: softwareupdate --install-rosetta".to_string();
    Some(("Rosetta", if installed { Ok("installed".into()) } else { Err(problem) }))
}

/// A command that starts the game with these libraries loaded into it.
pub fn game_command(game_dir: &Path, libraries: &[OsString]) -> Command {
    let mut command = Command::new(game_dir.join(GAME));
    let folders = [game_dir.join("bin"), game_dir.join("bin/osx64")];
    command
        .env("DYLD_LIBRARY_PATH", folders.map(PathBuf::into_os_string).join(":".as_ref()))
        .env("DYLD_INSERT_LIBRARIES", libraries.join(":".as_ref()));
    super::unix::limit_open_files(&mut command, 2048);
    command
}

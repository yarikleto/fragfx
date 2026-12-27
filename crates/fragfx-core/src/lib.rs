//! Everything FragFX does outside the game. The command and the desktop app only show it.
pub mod campath;
pub mod clips;
pub mod demo;
pub mod display;
pub mod game;
pub mod job;
pub mod killrules;
pub mod layers;
pub mod leftovers;
pub mod matches;
mod platform;
pub mod render;
pub mod settings;
pub mod setup;
pub mod studio;
mod video_settings;

pub use platform::{can_write, interruption};

use std::path::{Component, Path, PathBuf};

pub const VERSION: &str = env!("FRAGFX_VERSION");

/// Relative paths start at `folder`, and `~` is the user's folder. `.` and `..` are removed without looking at the
/// disk, so that two ways to write a path are recognized as one.
fn full_path(path: &Path, folder: &Path) -> PathBuf {
    let path = match (path.strip_prefix("~"), std::env::home_dir()) {
        (Ok(rest), Some(home)) => home.join(rest),
        _ => folder.join(path),
    };
    let mut result = PathBuf::new();
    for part in path.components() {
        match part {
            Component::CurDir => {}
            Component::ParentDir => {
                result.pop();
            }
            other => result.push(other),
        }
    }
    result
}

/// Writes a whole file, so that a crash cannot leave half of it.
fn replace_file(path: &Path, text: &str) -> std::io::Result<()> {
    let mut new = path.as_os_str().to_owned();
    new.push(".new");
    std::fs::write(&new, text)?;
    std::fs::rename(new, path)
}

fn cannot_read(path: &Path, error: &std::io::Error) -> String {
    use std::io::ErrorKind::*;
    let why = match error.kind() {
        NotFound => "no such file".into(),
        PermissionDenied => "permission denied".into(),
        IsADirectory => "it is a folder".into(),
        _ => error.to_string(),
    };
    format!("cannot read {}: {why}", path.display())
}

//! Everything FragFX does outside the game. The command and the desktop app only show it.
mod campath;
pub mod game;
pub mod job;
mod platform;
pub mod render;
pub mod settings;
pub mod setup;

pub use platform::interruption;

pub const VERSION: &str = env!("FRAGFX_VERSION");

fn cannot_read(path: &std::path::Path, error: &std::io::Error) -> String {
    use std::io::ErrorKind::*;
    let why = match error.kind() {
        NotFound => "no such file".into(),
        PermissionDenied => "permission denied".into(),
        IsADirectory => "it is a folder".into(),
        _ => error.to_string(),
    };
    format!("cannot read {}: {why}", path.display())
}

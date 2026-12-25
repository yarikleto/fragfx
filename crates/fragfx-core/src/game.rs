//! The game as a running process.
use crate::platform;
use crate::settings::Settings;
use crate::setup::Setup;
use std::fs::File;
use std::path::Path;
use std::process::{Child, Stdio};
use std::thread::sleep;
use std::time::{Duration, Instant};

/// A game that was started to work in it. It keeps running when this is dropped.
pub struct Game(Child);

impl Game {
    /// Starts the game with the remembered settings. What it prints goes to `log`.
    pub fn start(setup: &Setup, settings: &Settings, log: &Path) -> Result<Game, String> {
        let mut command = setup.game_command()?;
        let output = File::create(log).map_err(|e| format!("cannot write {}: {e}", log.display()))?;
        let errors = output.try_clone().map_err(|e| e.to_string())?;
        command
            .args(window_options(settings.width, settings.height, settings.full_screen))
            .args(split_options(&settings.game_options))
            .stdin(Stdio::null())
            .stdout(output)
            .stderr(errors);
        command.spawn().map(Game).map_err(|e| format!("cannot start CS:GO: {e}"))
    }

    pub fn is_running(&mut self) -> bool {
        matches!(self.0.try_wait(), Ok(None))
    }

    /// Asks the game to end and waits for it. A game that does not react is stopped.
    pub fn close(&mut self) {
        stop(&mut self.0);
    }
}

pub(crate) fn window_options(width: i64, height: i64, full_screen: bool) -> [String; 6] {
    let mode = if full_screen { "-fullscreen" } else { "-windowed" };
    ["-novid".into(), mode.into(), "-w".into(), width.to_string(), "-h".into(), height.to_string()]
}

/// Splits at spaces, except inside double quotes.
fn split_options(text: &str) -> Vec<String> {
    let (mut options, mut quoted) = (vec![None::<String>], false);
    for c in text.chars() {
        let last = options.last_mut().expect("there is always one");
        match c {
            '"' => {
                quoted = !quoted;
                last.get_or_insert_default();
            }
            c if c.is_whitespace() && !quoted => options.push(None),
            c => last.get_or_insert_default().push(c),
        }
    }
    options.into_iter().flatten().collect()
}

/// What the game says before it gives up, for example that it cannot reach Steam.
pub fn fatal_error(output: &str) -> Option<&str> {
    let (_, reason) = output.split_once("FATAL ERROR: ")?;
    reason.lines().next().map(str::trim)
}

/// Whether CS:GO runs, no matter who started it.
pub fn runs() -> bool {
    platform::game_is_running()
}

/// Returns whether the process has ended.
pub(crate) fn wait(process: &mut Child, most: Duration) -> bool {
    let began = Instant::now();
    while matches!(process.try_wait(), Ok(None)) {
        if began.elapsed() > most {
            return false;
        }
        sleep(Duration::from_millis(50));
    }
    true
}

pub(crate) fn stop(process: &mut Child) {
    if matches!(process.try_wait(), Ok(None)) {
        platform::ask_to_end(process);
        if !wait(process, Duration::from_secs(5)) {
            let _ = process.kill();
            let _ = process.wait();
        }
    }
}

#[cfg(test)]
mod tests {
    use super::split_options;

    #[test]
    fn options_keep_quoted_spaces() {
        assert_eq!(split_options(r#"  +exec "my movie.cfg"  -nojoy "" "#), ["+exec", "my movie.cfg", "-nojoy", ""]);
        assert!(split_options("  ").is_empty());
    }
}

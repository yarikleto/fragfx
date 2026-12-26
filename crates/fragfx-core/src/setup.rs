//! What FragFX needs on this computer, and starting the game. `launch`, `render` and `doctor` share these checks.
use crate::settings::Settings;
use crate::{leftovers, platform};
use std::env;
use std::ffi::OsString;
use std::path::{Path, PathBuf};
use std::process::Command;

pub(crate) const STEAM_APP: &str = "4465480";
/// Where the game listens for commands (src/core/control.cpp).
pub(crate) const CONTROL: &str = "AFX_CONTROL";

/// Where things are on this computer.
pub struct Setup {
    pub game_dir: PathBuf,
    /// The library that is loaded into the game. It lies next to the program.
    library: PathBuf,
}

pub struct Check {
    pub name: &'static str,
    /// What was found, or the problem and how to fix it.
    pub result: Result<String, String>,
}

impl Setup {
    /// GAME_DIR comes before the folder that was chosen in the app.
    pub fn find(settings: &Settings) -> Setup {
        let program = env::current_exe().and_then(|p| p.canonicalize()).unwrap_or_default();
        Setup {
            game_dir: match env::var_os("GAME_DIR") {
                Some(dir) if !dir.is_empty() => std::path::absolute(&dir).unwrap_or(dir.into()),
                _ => settings.game_dir.clone().unwrap_or_else(platform::default_game_dir),
            },
            library: program.with_file_name(platform::LIBRARY),
        }
    }

    /// Everything that `doctor` shows.
    pub fn checks(&self) -> Vec<Check> {
        let mut checks = self.start_checks();
        checks.push(Check { name: "ffmpeg", result: find_ffmpeg().map(|p| p.display().to_string()) });
        checks
    }

    /// What the game needs to start, in the order in which problems should be solved.
    fn start_checks(&self) -> Vec<Check> {
        let mut checks = vec![
            Check { name: "CS:GO", result: self.check_game() },
            Check { name: "FragFX library", result: self.check_library() },
        ];
        checks.extend(platform::system_check().map(|(name, result)| Check { name, result }));
        checks.push(Check {
            name: "Steam",
            result: match platform::steam_is_running() {
                true => Ok("running".into()),
                false => Err("Start Steam and sign in first.".into()),
            },
        });
        checks
    }

    fn check_game(&self) -> Result<String, String> {
        let dir = self.game_dir.display();
        if !has_game(&self.game_dir) {
            return Err(format!(
                "CS:GO not found in: {dir}. Choose the folder \"csgo legacy\" in the FragFX app, or set GAME_DIR."
            ));
        }
        Ok(dir.to_string())
    }

    fn check_library(&self) -> Result<String, String> {
        let path = self.library.display();
        if !self.library.is_file() {
            return Err(format!("{path} is missing. Download FragFX again, or run 'make' if you build it yourself."));
        }
        Ok(path.to_string())
    }

    /// A command that starts the game with FragFX, or the reason why it cannot start.
    pub fn game_command(&self) -> Result<Command, String> {
        for check in self.start_checks() {
            check.result?;
        }
        if platform::game_is_running() {
            return Err("CS:GO is already running; close it first.".into());
        }
        let mut libraries = vec![self.library.clone().into_os_string()];
        libraries.extend(env::var_os("AFX_EXTRA_LIBS").filter(|l| !l.is_empty()));
        let mut command = platform::game_command(&self.game_dir, &libraries);
        let recordings = leftovers::notes(&platform::settings_dir());
        let _ = std::fs::create_dir_all(&recordings);
        command.env(CONTROL, platform::control_address()).env("AFX_RECORDINGS", recordings);
        command.current_dir(&self.game_dir).env("SteamAppId", STEAM_APP).env("SteamGameId", STEAM_APP);
        if let Ok(ffmpeg) = find_ffmpeg() {
            command.env("AFX_FFMPEG", ffmpeg); // the library in the game does not search for it
        }
        match env::var_os("AFX_OUTPUT_DIR") {
            // The game runs in its own folder, where a relative path would mean something else.
            Some(folder) if !folder.is_empty() => {
                let here = env::current_dir().unwrap_or_default();
                command.env("AFX_OUTPUT_DIR", crate::full_path(Path::new(&folder), &here));
            }
            _ => {
                command.env_remove("AFX_OUTPUT_DIR");
            }
        }
        // Without -insecure the game could join VAC-secured servers. The library also refuses to load then.
        command.args(["-steam", "-insecure"]);
        Ok(command)
    }

    /// Turns this process into the game. Returns only if that is not possible. `tell`: gets what the user should know
    /// about a recording that was interrupted.
    pub fn launch(&self, options: &[OsString], tell: impl FnMut(String)) -> String {
        leftovers::clean_up(&platform::settings_dir()).into_iter().for_each(tell);
        match self.game_command() {
            Ok(mut command) => {
                command.args(options);
                format!("cannot start CS:GO: {}", platform::run_instead(command))
            }
            Err(problem) => problem,
        }
    }
}

/// Whether this is the folder of CS:GO, which Steam calls "csgo legacy".
pub fn has_game(folder: &Path) -> bool {
    platform::is_program(&folder.join(platform::GAME))
}

/// Recording needs ffmpeg; the game starts without it.
pub fn find_ffmpeg() -> Result<PathBuf, String> {
    if let Some(own) = env::var_os("AFX_FFMPEG").filter(|own| !own.is_empty()) {
        let path = std::path::absolute(Path::new(&own)).unwrap_or_default();
        return match platform::is_program(&path) {
            true => Ok(path),
            false => Err(format!("ffmpeg not found: AFX_FFMPEG is set to {}, which is not a program", own.display())),
        };
    }
    let path = env::var_os("PATH").unwrap_or_default();
    let name = format!("ffmpeg{}", env::consts::EXE_SUFFIX);
    env::split_paths(&path)
        .filter(|folder| folder.is_absolute())
        .chain(platform::FFMPEG_FOLDERS.iter().map(PathBuf::from))
        .map(|folder| folder.join(&name))
        .find(|p| platform::is_program(p))
        .ok_or_else(|| {
            format!("ffmpeg not found: install it ({}) or set AFX_FFMPEG to its path", platform::INSTALL_FFMPEG)
        })
}

//! What the app remembers. The command uses the game folder from here too.
use crate::layers::Layer;
use crate::platform;
use serde::{Deserialize, Serialize};
use serde_json::{Map, Value};
use std::fs;
use std::path::{Path, PathBuf};

#[derive(Serialize, Deserialize, Clone, PartialEq, Debug)]
#[serde(default)]
pub struct Settings {
    /// None: the folder where Steam installs the game.
    pub game_dir: Option<PathBuf>,
    pub width: i64,
    pub height: i64,
    pub full_screen: bool,
    /// More options for the game, as they would be typed.
    pub game_options: String,
    pub look_for_updates: bool,
    /// Clips may change the resolution of the display while they are rendered.
    pub change_display: bool,
    pub clips: ClipSettings,
    /// The newest first.
    pub recent_demos: Vec<RecentDemo>,
    pub studio: StudioWindow,
    /// Lists that the app has made and that still have clips to render.
    pub unfinished: Vec<PathBuf>,
}

/// For clips that are made from a demo.
#[derive(Serialize, Deserialize, Clone, PartialEq, Debug)]
#[serde(default)]
pub struct ClipSettings {
    /// Seconds before the first kill and after the last one.
    pub before: f64,
    pub after: f64,
    pub hud: String,
    /// The kill feed shows only the kills of the player of the clip.
    pub own_kills: bool,
    /// Kills stay until the end of the clip.
    pub keep_kills: bool,
    pub layers: Vec<Layer>,
    pub mute: Vec<String>,
    /// Lines with a name and a value.
    pub game_settings: String,
    pub slow: i64,
    pub preset: String,
    /// For H.264 only.
    pub crf: i64,
    pub fps: i64,
    pub width: i64,
    pub height: i64,
    /// None: a folder in the user's folder for videos.
    pub folder: Option<PathBuf>,
}

impl Default for ClipSettings {
    fn default() -> ClipSettings {
        ClipSettings {
            before: 3.0,
            after: 2.0,
            hud: "killfeed".into(),
            own_kills: true,
            keep_kills: true,
            layers: Vec::new(),
            mute: Vec::new(),
            game_settings: String::new(),
            slow: 1,
            preset: "prores".into(),
            crf: 16,
            fps: 60,
            width: 1920,
            height: 1080,
            folder: None,
        }
    }
}

/// How the window of the app is while it shows Studio.
#[derive(Serialize, Deserialize, Clone, Default, PartialEq, Debug)]
#[serde(default)]
pub struct StudioWindow {
    /// Stays above other windows.
    pub pin: bool,
    pub size: Option<[f64; 2]>,
}

#[derive(Serialize, Deserialize, Clone, PartialEq, Debug)]
pub struct RecentDemo {
    pub file: PathBuf,
    pub map: String,
    pub score: [u32; 2],
}

impl Default for Settings {
    fn default() -> Settings {
        Settings {
            game_dir: None,
            width: 1920,
            height: 1080,
            full_screen: false,
            game_options: String::new(),
            look_for_updates: true,
            change_display: true,
            clips: ClipSettings::default(),
            recent_demos: Vec::new(),
            studio: StudioWindow::default(),
            unfinished: Vec::new(),
        }
    }
}

/// The folder for the settings and the log of the game.
pub fn folder() -> PathBuf {
    platform::settings_dir()
}

impl Settings {
    /// Missing or damaged settings are replaced by the defaults.
    pub fn load() -> Settings {
        Settings::read(&folder())
    }

    pub fn with(&self, changes: Map<String, Value>) -> Result<Settings, String> {
        let mut all = serde_json::to_value(self).map_err(|e| e.to_string())?;
        for (name, change) in changes {
            match (&mut all[&name], change) {
                (Value::Object(old), Value::Object(new)) => old.extend(new),
                (old, new) => *old = new,
            }
        }
        serde_json::from_value(all).map_err(|e| e.to_string())
    }

    pub fn opened(&mut self, demo: RecentDemo) {
        self.recent_demos.retain(|d| d.file != demo.file);
        self.recent_demos.insert(0, demo);
        self.recent_demos.truncate(5);
    }

    pub fn read(folder: &Path) -> Settings {
        fs::read(folder.join("settings.json")).ok().and_then(|t| serde_json::from_slice(&t).ok()).unwrap_or_default()
    }

    pub fn write(&self, folder: &Path) -> std::io::Result<()> {
        fs::create_dir_all(folder)?;
        crate::replace_file(&folder.join("settings.json"), &(serde_json::to_string_pretty(self)? + "\n"))
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn saved_settings_come_back() {
        let folder = tempfile::tempdir().unwrap();
        let settings = Settings { game_dir: Some("/games/csgo".into()), width: 2560, ..Settings::default() };
        settings.write(&folder.path().join("new")).unwrap();
        assert_eq!(Settings::read(&folder.path().join("new")), settings);
    }

    #[test]
    fn a_change_keeps_the_other_settings() {
        let settings = Settings { game_dir: Some("/games/csgo".into()), width: 2560, ..Settings::default() };
        let changes = |text| serde_json::from_str(text).unwrap();
        let changed = settings.with(changes(r#"{"width": 1280, "game_dir": null}"#)).unwrap();
        assert_eq!(changed, Settings { width: 1280, ..Settings::default() });
        assert!(settings.with(changes(r#"{"width": "wide"}"#)).is_err());
        let changed = settings.with(changes(r#"{"clips": {"fps": 30}}"#)).unwrap();
        let changed = changed.with(changes(r#"{"clips": {"slow": 5}}"#)).unwrap();
        assert_eq!(changed.clips, ClipSettings { fps: 30, slow: 5, ..ClipSettings::default() });
        assert_eq!(changed.width, 2560);
    }

    #[test]
    fn the_newest_demos_are_remembered_once() {
        let mut settings = Settings::default();
        for name in ["1", "2", "3", "4", "5", "6", "3"] {
            settings.opened(RecentDemo { file: name.into(), map: "de_nuke".into(), score: [16, 3] });
        }
        assert_eq!(settings.recent_demos.iter().map(|d| d.file.to_str().unwrap()).collect::<String>(), "36542");
    }

    #[test]
    fn damaged_and_old_files_give_defaults() {
        let folder = tempfile::tempdir().unwrap();
        assert_eq!(Settings::read(folder.path()), Settings::default());
        fs::write(folder.path().join("settings.json"), "{\"width\": ").unwrap();
        assert_eq!(Settings::read(folder.path()), Settings::default());
        fs::write(folder.path().join("settings.json"), "{\"height\": 720, \"from the future\": 1}").unwrap();
        assert_eq!(Settings::read(folder.path()), Settings { height: 720, ..Settings::default() });
        fs::write(folder.path().join("settings.json"), "{\"clips\": {\"fps\": 30}}").unwrap();
        assert_eq!(Settings::read(folder.path()).clips, ClipSettings { fps: 30, ..ClipSettings::default() });
    }
}

//! What the app remembers. The command uses the game folder from here too.
use crate::platform;
use serde::{Deserialize, Serialize};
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

    /// These settings with some of them replaced, as the page sends them.
    pub fn with(&self, changes: serde_json::Map<String, serde_json::Value>) -> Result<Settings, String> {
        let mut all = serde_json::to_value(self).map_err(|e| e.to_string())?;
        all.as_object_mut().expect("settings are an object").extend(changes);
        serde_json::from_value(all).map_err(|e| e.to_string())
    }

    pub fn save(&self) -> Result<(), String> {
        self.write(&folder()).map_err(|e| format!("cannot save the settings: {e}"))
    }

    fn read(folder: &Path) -> Settings {
        fs::read(folder.join("settings.json")).ok().and_then(|t| serde_json::from_slice(&t).ok()).unwrap_or_default()
    }

    fn write(&self, folder: &Path) -> std::io::Result<()> {
        fs::create_dir_all(folder)?;
        let new = folder.join("settings.json.new"); // so that a crash cannot leave half a file
        fs::write(&new, serde_json::to_string_pretty(self)? + "\n")?;
        fs::rename(new, folder.join("settings.json"))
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
    }

    #[test]
    fn damaged_and_old_files_give_defaults() {
        let folder = tempfile::tempdir().unwrap();
        assert_eq!(Settings::read(folder.path()), Settings::default());
        fs::write(folder.path().join("settings.json"), "{\"width\": ").unwrap();
        assert_eq!(Settings::read(folder.path()), Settings::default());
        fs::write(folder.path().join("settings.json"), "{\"height\": 720, \"from the future\": 1}").unwrap();
        assert_eq!(Settings::read(folder.path()), Settings { height: 720, ..Settings::default() });
    }
}

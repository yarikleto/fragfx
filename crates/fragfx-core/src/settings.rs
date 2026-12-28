use crate::layers::Layer;
use crate::outputs::Choices;
use crate::platform;
use serde::{Deserialize, Serialize};
use serde_json::{Map, Value};
use std::fs;
use std::path::{Path, PathBuf};

#[derive(Serialize, Deserialize, Clone, PartialEq, Debug)]
#[serde(default)]
pub struct Settings {
    pub game_dir: Option<PathBuf>,
    pub width: i64,
    pub height: i64,
    pub full_screen: bool,
    pub game_options: String,
    pub look_for_updates: bool,
    pub change_display: bool,
    pub clips: ClipSettings,
    pub recent_demos: Vec<RecentDemo>,
    pub studio: StudioWindow,
    pub unfinished: Vec<PathBuf>,
}

#[derive(Serialize, Deserialize, Clone, PartialEq, Debug)]
#[serde(default)]
pub struct ClipSettings {
    pub before: f64,
    pub after: f64,
    pub hud: String,
    pub own_kills: bool,
    pub keep_kills: bool,
    pub layers: Vec<Layer>,
    pub mute: Vec<String>,
    pub game_settings: String,
    pub slow: i64,
    pub preset: String,
    pub crf: i64,
    pub outputs: Choices,
    pub fps: i64,
    pub width: i64,
    pub height: i64,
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
            outputs: Choices::default(),
            fps: 60,
            width: 1920,
            height: 1080,
            folder: None,
        }
    }
}

#[derive(Serialize, Deserialize, Clone, Default, PartialEq, Debug)]
#[serde(default)]
pub struct StudioWindow {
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

pub fn folder() -> PathBuf {
    platform::settings_dir()
}

impl Settings {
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

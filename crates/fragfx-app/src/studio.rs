use crate::state::App;
use fragfx_core::campath::CameraPath;
use fragfx_core::killrules::Options;
use fragfx_core::layers::Layer;
use fragfx_core::settings::StudioWindow;
use fragfx_core::studio::{CameraSetting, Shown};
use serde::Deserialize;
use std::path::PathBuf;
use std::sync::{Arc, Mutex};
use tauri::{AppHandle, LogicalSize, Manager, State, WebviewWindow};
use tauri_plugin_dialog::DialogExt;
use tauri_plugin_opener::OpenerExt;

const SMALLEST: LogicalSize<f64> = LogicalSize::new(920.0, 600.0);
const SMALLEST_IN_STUDIO: LogicalSize<f64> = LogicalSize::new(760.0, 360.0);

#[derive(Deserialize)]
#[serde(tag = "do", rename_all = "camelCase")]
pub enum Action {
    Open { tick: i64 },
    Play { on: bool },
    Jump { tick: i64 },
    Camera { on: bool },
    SetCamera { setting: CameraSetting, value: f64 },
    Hud { choice: String },
    SetLayers { layers: Vec<Layer> },
    ShowLayer { name: String },
    Pick { layer: String, on: bool },
    ComeBack,
    SetVariables { variables: String },
    KillsOf { player: Option<String> },
    KeepKills { on: bool },
    MarkKillsOf { player: Option<String> },
    KillSeconds { own: bool, seconds: Option<f64> },
    KillNumbers { choice: String },
    SetKillRule { position: Option<usize>, rule: Options },
    MoveKillRule { from: usize, to: usize },
    RemoveKillRule { position: Option<usize> },
    ShowFakeKill { kill: Options },
    Mute { sounds: Vec<String> },
    MuteSound { name: String, on: bool },
    Watch { kills: bool, sounds: bool },
    AddPoint,
    SetPath { path: CameraPath, step: u64 },
    PathCommand { words: String },
    CameraCommand { words: String },
    ShowPoint { position: usize },
    PlayPath { on: bool },
    Undo,
    RemoveEffectFolder { folder: String },
    SetRange { range: Option<[i64; 2]> },
    Record,
    UseAsClip { camera_path: bool },
}

#[tauri::command]
pub fn studio_state(app: State<Arc<App>>) -> Shown {
    app.studio.shown()
}

#[tauri::command(async)]
pub fn studio(app: State<Arc<App>>, window: WebviewWindow, action: Action) -> bool {
    let studio = &app.studio;
    let result = match action {
        Action::Open { tick } => studio.open_at(tick),
        Action::Play { on } => studio.play(on),
        Action::Jump { tick } => studio.jump(tick),
        Action::Camera { on } => studio.camera(on),
        Action::SetCamera { setting, value } => studio.set_camera(setting, value),
        Action::Hud { choice } => studio.hud(&choice),
        Action::SetLayers { layers } => studio.set_layers(&layers),
        Action::ShowLayer { name } => studio.show_layer(&name),
        Action::Pick { layer, on } => studio.pick(&layer, on),
        Action::ComeBack => window.set_focus().map_err(|e| e.to_string()),
        Action::SetVariables { variables } => studio.set_variables(&variables),
        Action::KillsOf { player } => studio.kills_of(player.as_deref()),
        Action::KeepKills { on } => studio.keep_kills(on),
        Action::MarkKillsOf { player } => studio.mark_kills_of(player.as_deref()),
        Action::KillSeconds { own, seconds } => studio.kill_seconds(own, seconds),
        Action::KillNumbers { choice } => studio.kill_numbers(&choice),
        Action::SetKillRule { position, rule } => studio.set_kill_rule(position, &rule),
        Action::MoveKillRule { from, to } => studio.move_kill_rule(from, to),
        Action::RemoveKillRule { position } => studio.remove_kill_rule(position),
        Action::ShowFakeKill { kill } => studio.show_fake_kill(&kill),
        Action::Mute { sounds } => studio.mute(&sounds),
        Action::MuteSound { name, on } => studio.mute_sound(&name, on),
        Action::Watch { kills, sounds } => studio.watch(kills, sounds),
        Action::AddPoint => studio.add_point(),
        Action::SetPath { path, step } => studio.set_path(&path, step),
        Action::PathCommand { words } => studio.path_command(&words),
        Action::CameraCommand { words } => studio.camera_command(&words),
        Action::ShowPoint { position } => studio.show_point(position),
        Action::PlayPath { on } => studio.play_path(on),
        Action::Undo => studio.undo(),
        Action::RemoveEffectFolder { folder } => app.change_effect_folders(|all| all.retain(|one| *one != folder)),
        Action::SetRange { range } => {
            studio.set_range(range);
            Ok(())
        }
        Action::Record => app.toggle_recording(),
        Action::UseAsClip { camera_path } => app.use_as_clip(camera_path),
    };
    let worked = result.is_ok();
    app.show_result(result);
    worked
}

#[derive(Deserialize, Clone, Copy)]
#[serde(rename_all = "lowercase")]
pub enum FileKind {
    Path,
    Views,
}

impl FileKind {
    fn name(self) -> &'static str {
        match self {
            FileKind::Path => "Camera path",
            FileKind::Views => "Camera views",
        }
    }
}

#[tauri::command(async)]
pub fn save_camera_file(app: State<Arc<App>>, window: WebviewWindow, kind: FileKind, hlae: bool) {
    let ending = if hlae { "xml" } else { "json" };
    let name = format!("{}.{ending}", kind.name().to_lowercase());
    let dialog = window.dialog().file().set_parent(&window).add_filter(kind.name(), &[ending]);
    if let Some(file) = dialog.set_file_name(name).blocking_save_file().and_then(crate::path) {
        app.show_if_failed(match kind {
            FileKind::Path => app.studio.save_path(&file),
            FileKind::Views => app.studio.save_views(&file),
        });
    }
}

#[tauri::command(async)]
pub fn open_camera_file(app: State<Arc<App>>, window: WebviewWindow, kind: FileKind) {
    let dialog = window.dialog().file().set_parent(&window).add_filter(kind.name(), &["json", "xml"]);
    if let Some(file) = dialog.blocking_pick_file().and_then(crate::path) {
        app.show_if_failed(match kind {
            FileKind::Path => app.studio.open_path(&file),
            FileKind::Views => app.studio.open_views(&file),
        });
    }
}

const PRESET: &str = "Preset for ReShade";

#[tauri::command(async)]
pub fn choose_preset(window: WebviewWindow) -> Option<PathBuf> {
    let dialog = window.dialog().file().set_parent(&window).add_filter(PRESET, &["ini", "txt"]);
    dialog.blocking_pick_file().and_then(crate::path)
}

#[tauri::command(async)]
pub fn save_preset(app: State<Arc<App>>, window: WebviewWindow, layer: String, name: String) -> bool {
    let dialog = window.dialog().file().set_parent(&window).add_filter(PRESET, &["ini"]).set_file_name(name);
    let Some(file) = dialog.blocking_save_file().and_then(crate::path) else { return false };
    let saved = app.studio.save_effects(&layer, &file);
    let worked = saved.is_ok();
    app.show_if_failed(saved);
    worked
}

#[tauri::command(async)]
pub fn add_effect_folder(app: State<Arc<App>>, window: WebviewWindow) {
    let Some(folder) = window.dialog().file().set_parent(&window).blocking_pick_folder().and_then(crate::path) else {
        return;
    };
    let folder = folder.to_string_lossy().into_owned();
    app.show_if_failed(app.change_effect_folders(|all| {
        if !all.contains(&folder) {
            all.push(folder);
        }
    }));
}

#[tauri::command(async)]
pub fn effect_problems(app: State<Arc<App>>, layer: Layer) -> Vec<String> {
    app.effect_problems(layer)
}

#[tauri::command(async)]
pub fn show_recording(app: State<Arc<App>>, handle: AppHandle) {
    if let Some(recorded) = app.studio.shown().recorded {
        app.show_if_failed(handle.opener().reveal_items_in_dir(recorded.files).map_err(|e| e.to_string()));
    }
}

#[derive(Default)]
pub struct WindowBefore(Mutex<Option<LogicalSize<f64>>>);

#[tauri::command(async)]
pub fn studio_window(
    app: State<Arc<App>>,
    before: State<WindowBefore>,
    window: WebviewWindow,
    on: bool,
    pin: bool,
) -> Result<(), String> {
    let mut before = before.0.lock().unwrap_or_else(|broken| broken.into_inner());
    let mut arrange = || -> tauri::Result<()> {
        let size = window.inner_size()?.to_logical(window.scale_factor()?);
        window.set_always_on_top(on && pin)?;
        if on && before.is_none() {
            *before = Some(size);
            window.set_min_size(Some(SMALLEST_IN_STUDIO))?;
            if let Some([width, height]) = app.shown_studio_window().size {
                window.set_size(LogicalSize::new(width, height))?;
            }
        } else if !on && let Some(old) = before.take() {
            app.remember_studio_window(StudioWindow {
                size: Some([size.width, size.height]),
                ..app.shown_studio_window()
            });
            window.set_min_size(Some(SMALLEST))?;
            window.set_size(old)?;
        }
        Ok(())
    };
    arrange().map_err(|e| e.to_string())?;
    if on {
        app.remember_studio_window(StudioWindow { pin, ..app.shown_studio_window() });
    }
    Ok(())
}

pub fn remember_window(handle: &AppHandle) {
    let state = handle.state::<WindowBefore>();
    let in_studio = state.0.lock().unwrap_or_else(|broken| broken.into_inner()).is_some();
    let app = handle.state::<Arc<App>>();
    if let Some(window) = handle.get_webview_window("main").filter(|_| in_studio)
        && let (Ok(size), Ok(scale)) = (window.inner_size(), window.scale_factor())
    {
        let size = size.to_logical::<f64>(scale);
        app.remember_studio_window(StudioWindow { size: Some([size.width, size.height]), ..app.shown_studio_window() });
    }
}

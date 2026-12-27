//! The FragFX app. It shows what fragfx-core does; the rules are there, and the page is in app/.
#![cfg_attr(not(debug_assertions), windows_subsystem = "windows")]
#[cfg(target_os = "macos")]
mod menu;
mod state;
mod studio;

use fragfx_core::clips::Planned;
use fragfx_core::layers::{self, Layer};
use fragfx_core::matches::Match;
use serde_json::{Map, Value};
use state::{App, OpenGame, Shown};
use std::path::PathBuf;
use std::sync::Arc;
use std::sync::atomic::{AtomicBool, Ordering};
use tauri::{AppHandle, DragDropEvent, Emitter, Manager, RunEvent, State, WebviewWindow, WindowEvent};
use tauri_plugin_dialog::{DialogExt, FilePath, MessageDialogButtons};
use tauri_plugin_opener::OpenerExt;

const PROJECT: &str = "https://github.com/yarikleto/fragfx";
const SITE: &str = "https://yarikleto.github.io/fragfx";

type Answer<T = ()> = Result<T, String>;

#[tauri::command]
fn state(app: State<Arc<App>>) -> Shown {
    app.shown()
}

#[tauri::command(async)]
fn check(app: State<Arc<App>>) {
    app.check();
}

#[tauri::command(async)]
fn change_settings(app: State<Arc<App>>, changes: Map<String, Value>) {
    app.change_settings(changes);
}

#[tauri::command(async)]
fn choose_game_folder(app: State<Arc<App>>, window: WebviewWindow) {
    let chosen = window.dialog().file().set_parent(&window).set_directory(app.game_dir()).blocking_pick_folder();
    if let Some(folder) = chosen.and_then(path) {
        app.choose_game_folder(&folder);
    }
}

#[tauri::command(async)]
fn start_game(app: State<Arc<App>>) {
    app.show_if_failed(app.start_game());
}

#[tauri::command(async)]
fn close_game(app: State<Arc<App>>) {
    app.show_if_failed(app.close_game());
}

#[tauri::command(async)]
fn open_jobs(app: State<Arc<App>>, window: WebviewWindow) {
    let dialog = window.dialog().file().set_parent(&window).add_filter("Job files", &["json"]);
    let files: Vec<_> = dialog.blocking_pick_files().unwrap_or_default().into_iter().filter_map(path).collect();
    if !files.is_empty() {
        app.add_jobs(&files);
    }
}

#[tauri::command(async)]
fn open_demo(app: State<Arc<App>>, window: WebviewWindow) {
    let dialog = window.dialog().file().set_parent(&window).add_filter("CS:GO demos", &["dem"]);
    if let Some(file) = dialog.blocking_pick_file().and_then(path) {
        app.open_demo(&file);
    }
}

#[tauri::command(async)]
fn open_recent(app: State<Arc<App>>, position: usize) {
    app.open_recent(position);
}

#[tauri::command]
fn close_demo(app: State<Arc<App>>) {
    app.close_demo();
}

#[tauri::command(async)]
fn match_data(app: State<Arc<App>>) -> Option<Arc<Match>> {
    app.match_data()
}

#[tauri::command(async)]
fn plan_clips(app: State<Arc<App>>, kills: Vec<usize>) -> Vec<Planned> {
    app.plan_clips(&kills)
}

/// How many clips were made; none if there was a problem, which is then shown.
#[tauri::command(async)]
fn make_clips(app: State<Arc<App>>, kills: Vec<usize>) -> usize {
    app.make_clips(&kills).unwrap_or_else(|problem| {
        app.show_problem(Some(problem));
        0
    })
}

#[tauri::command(async)]
fn choose_clip_folder(app: State<Arc<App>>, window: WebviewWindow) {
    if let Some(folder) = window.dialog().file().set_parent(&window).blocking_pick_folder().and_then(path) {
        app.choose_clip_folder(&folder);
    }
}

fn path(file: FilePath) -> Option<PathBuf> {
    file.into_path().ok()
}

#[tauri::command(async)]
fn remove_clip(app: State<Arc<App>>, job: usize, clip: usize) {
    app.remove_clip(job, clip);
}

#[tauri::command(async)]
fn render(app: State<Arc<App>>, window: WebviewWindow) {
    let result = match app.open_game() {
        OpenGame::No => app.render(),
        OpenGame::CannotClose => {
            Err("CS:GO is open, but it was not started with FragFX. Close it in the game, then render.".into())
        }
        OpenGame::CanClose => {
            let question = window
                .dialog()
                .message("The game that is open has to close first. A running recording is completed.")
                .title("Close CS:GO and render?")
                .parent(&window)
                .buttons(MessageDialogButtons::OkCancelCustom("Close and Render".into(), "Keep Working".into()));
            if !question.blocking_show() {
                return;
            }
            app.close_game().and_then(|()| app.render())
        }
    };
    app.show_if_failed(result);
}

#[tauri::command(async)]
fn changes_display(app: State<Arc<App>>) -> bool {
    app.changes_display()
}

#[tauri::command(async)]
fn stop(app: State<Arc<App>>) {
    app.stop();
}

#[tauri::command]
fn close_problem(app: State<Arc<App>>) {
    app.show_problem(None);
}

/// Lets the page play this one video.
#[tauri::command(async)]
fn video(app: State<Arc<App>>, handle: AppHandle, job: usize, clip: usize) -> Answer<PathBuf> {
    let video = app.video(job, clip)?;
    handle.asset_protocol_scope().allow_file(&video).map_err(|e| e.to_string())?;
    Ok(video)
}

#[tauri::command(async)]
fn show_in_folder(app: State<Arc<App>>, handle: AppHandle, job: usize, clip: usize) {
    app.show_if_failed(
        app.files(job, clip).and_then(|f| handle.opener().reveal_items_in_dir(f).map_err(|e| e.to_string())),
    );
}

/// Each kind of layer with its usual settings.
#[tauri::command]
fn layer_kinds() -> Vec<Layer> {
    layers::kinds()
}

/// Hands the video to the program where the user lets go of the mouse. Runs on the main thread.
#[tauri::command]
fn drag(app: State<Arc<App>>, window: WebviewWindow, job: usize, clip: usize) {
    let image = drag::Image::Raw(include_bytes!("../icons/drag.png").to_vec());
    let dragged = app.video(job, clip).and_then(|video| {
        let item = drag::DragItem::Files(vec![video]);
        drag::start_drag(&window, item, image, |_, _| {}, drag::Options::default()).map_err(|e| e.to_string())
    });
    app.show_if_failed(dragged);
}

/// Opens one of a few fixed places; the page cannot open others.
#[tauri::command(async)]
fn open(app: State<Arc<App>>, handle: AppHandle, place: &str) {
    let address = match place {
        "steam" => "steam://open/main".to_string(),
        "guide" => format!("{SITE}/guides/render-jobs"),
        "help" => format!("{SITE}/desktop/#before-you-start"),
        "release" => format!("{PROJECT}/releases/latest"),
        _ => return,
    };
    if let Err(e) = handle.opener().open_url(address, None::<&str>) {
        app.show_problem(Some(e.to_string()));
    }
}

fn quit(handle: &AppHandle) {
    static ASKING: AtomicBool = AtomicBool::new(false);
    if !handle.state::<Arc<App>>().is_rendering() {
        return handle.exit(0);
    }
    if ASKING.swap(true, Ordering::Relaxed) {
        return;
    }
    let mut question = handle
        .dialog()
        .message("CS:GO will be closed. Finished clips stay, and you can render the others later.")
        .title("Stop rendering and quit?")
        .buttons(MessageDialogButtons::OkCancelCustom("Stop and Quit".into(), "Keep Rendering".into()));
    if let Some(window) = handle.get_webview_window("main") {
        question = question.parent(&window);
    }
    let handle = handle.clone();
    question.show(move |yes| {
        ASKING.store(false, Ordering::Relaxed);
        if yes {
            handle.exit(0);
        }
    });
}

fn main() {
    let builder = tauri::Builder::default();
    #[cfg(target_os = "macos")]
    let builder = builder.menu(menu::create).on_menu_event(|handle, event| {
        if event.id() == menu::QUIT {
            quit(handle);
        }
    });
    builder
        .plugin(tauri_plugin_dialog::init())
        .plugin(tauri_plugin_opener::init())
        .setup(|tauri| {
            let handle = tauri.handle().clone();
            let studio_handle = handle.clone();
            let app = App::new(
                fragfx_core::settings::folder(),
                fragfx_core::studio::address(),
                move |shown| drop(handle.emit("state", shown)),
                move |shown| drop(studio_handle.emit("studio", shown)),
            );
            tauri.manage(app.clone());
            tauri.manage(studio::WindowBefore::default());
            std::thread::spawn(move || {
                app.reopen();
                // Files that the app was started with.
                let files: Vec<_> = std::env::args_os().skip(1).map(PathBuf::from).collect();
                if !files.is_empty() {
                    app.open(&files);
                }
            });
            Ok(())
        })
        .on_window_event(|window, event| {
            if let WindowEvent::CloseRequested { api, .. } = event {
                api.prevent_close();
                quit(window.app_handle());
            }
            let WindowEvent::DragDrop(event) = event else { return };
            let over = matches!(event, DragDropEvent::Enter { .. } | DragDropEvent::Over { .. });
            let _ = window.emit("files-over", over);
            if let DragDropEvent::Drop { paths, .. } = event {
                let (app, paths) = (window.state::<Arc<App>>().inner().clone(), paths.clone());
                std::thread::spawn(move || app.open(&paths));
            }
        })
        .invoke_handler(tauri::generate_handler![
            state,
            check,
            change_settings,
            choose_game_folder,
            start_game,
            close_game,
            open_jobs,
            open_demo,
            open_recent,
            close_demo,
            match_data,
            plan_clips,
            make_clips,
            choose_clip_folder,
            remove_clip,
            render,
            changes_display,
            stop,
            close_problem,
            video,
            show_in_folder,
            drag,
            open,
            layer_kinds,
            studio::studio_state,
            studio::studio,
            studio::save_camera_file,
            studio::open_camera_file,
            studio::show_recording,
            studio::studio_window
        ])
        .build(tauri::generate_context!())
        .expect("the app cannot start")
        .run(|handle, event| {
            if let RunEvent::Exit = event {
                studio::remember_window(handle);
                handle.state::<Arc<App>>().finish();
            }
        });
}

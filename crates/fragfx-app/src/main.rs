//! The FragFX app. It shows what fragfx-core does; the rules are there, and the page is in app/.
#![cfg_attr(not(debug_assertions), windows_subsystem = "windows")]
#[cfg(target_os = "macos")]
mod menu;
mod state;

use serde_json::{Map, Value};
use state::{App, Shown};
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
    if let Err(problem) = app.start_game() {
        app.show_problem(Some(problem));
    }
}

#[tauri::command(async)]
fn close_game(app: State<Arc<App>>) {
    app.close_game();
}

#[tauri::command(async)]
fn open_jobs(app: State<Arc<App>>, window: WebviewWindow) {
    let dialog = window.dialog().file().set_parent(&window).add_filter("Job files", &["json"]);
    let files: Vec<_> = dialog.blocking_pick_files().unwrap_or_default().into_iter().filter_map(path).collect();
    if !files.is_empty() {
        app.add_jobs(&files);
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
fn render(app: State<Arc<App>>) {
    if let Err(problem) = app.render() {
        app.show_problem(Some(problem));
    }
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
    let shown = app.video(job, clip).and_then(|v| handle.opener().reveal_item_in_dir(v).map_err(|e| e.to_string()));
    if let Err(problem) = shown {
        app.show_problem(Some(problem));
    }
}

/// Hands the video to the program where the user lets go of the mouse. Runs on the main thread.
#[tauri::command]
fn drag(app: State<Arc<App>>, window: WebviewWindow, job: usize, clip: usize) {
    let image = drag::Image::Raw(include_bytes!("../icons/drag.png").to_vec());
    let dragged = app.video(job, clip).and_then(|video| {
        let item = drag::DragItem::Files(vec![video]);
        drag::start_drag(&window, item, image, |_, _| {}, drag::Options::default()).map_err(|e| e.to_string())
    });
    if let Err(problem) = dragged {
        app.show_problem(Some(problem));
    }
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

/// Ends the app. While clips are rendered it asks first.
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
            let app = App::new(move |shown| {
                let _ = handle.emit("state", shown);
            });
            // Job files that the app was started with.
            app.add_jobs(&std::env::args_os().skip(1).map(PathBuf::from).collect::<Vec<_>>());
            tauri.manage(app);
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
                std::thread::spawn(move || app.add_jobs(&paths));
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
            remove_clip,
            render,
            stop,
            close_problem,
            video,
            show_in_folder,
            drag,
            open
        ])
        .build(tauri::generate_context!())
        .expect("the app cannot start")
        .run(|handle, event| {
            if let RunEvent::Exit = event {
                handle.state::<Arc<App>>().finish();
            }
        });
}

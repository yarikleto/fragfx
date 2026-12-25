//! The menu bar of macOS. It is the usual one, but Quit asks first while clips are rendered.
use tauri::menu::{Menu, MenuItem, PredefinedMenuItem as Usual, Submenu};
use tauri::{AppHandle, Result, Wry};

pub const QUIT: &str = "quit";

pub fn create(handle: &AppHandle) -> Result<Menu<Wry>> {
    let line = || Usual::separator(handle);
    let quit = MenuItem::with_id(handle, QUIT, "Quit FragFX", true, Some("Cmd+Q"))?;
    let app = Submenu::with_items(
        handle,
        "FragFX",
        true,
        &[
            &Usual::about(handle, None, None)?,
            &line()?,
            &Usual::hide(handle, None)?,
            &Usual::hide_others(handle, None)?,
            &Usual::show_all(handle, None)?,
            &line()?,
            &quit,
        ],
    )?;
    // Without this menu, copy and paste do not work in the text fields.
    let edit = Submenu::with_items(
        handle,
        "Edit",
        true,
        &[
            &Usual::undo(handle, None)?,
            &Usual::redo(handle, None)?,
            &line()?,
            &Usual::cut(handle, None)?,
            &Usual::copy(handle, None)?,
            &Usual::paste(handle, None)?,
            &Usual::select_all(handle, None)?,
        ],
    )?;
    let window = Submenu::with_items(
        handle,
        "Window",
        true,
        &[
            &Usual::minimize(handle, None)?,
            &Usual::maximize(handle, None)?,
            &Usual::fullscreen(handle, None)?,
            &line()?,
            &Usual::close_window(handle, None)?,
        ],
    )?;
    Menu::with_items(handle, &[&app, &edit, &window])
}

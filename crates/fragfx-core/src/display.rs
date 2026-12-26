//! Makes room for the window of the game when the display is too small for the size of the video.
use crate::platform::{self, DisplayMode};
use crate::video_settings;

/// The menu bar and the title bar of the window need 81 points in 1920 x 1080.
const BARS: i64 = 100;

/// The display has another mode. It gets the old one back when this is dropped, or when the process ends in any way.
/// The video settings of the game go back only when this is dropped, so the game must have ended by then.
pub struct Changed {
    pub width: i64,
    pub height: i64,
    _mode: platform::ChangedDisplay,
    _settings: video_settings::Kept,
}

/// Changes the display if a window with this content does not fit now, but does in another mode.
pub fn fit(width: i64, height: i64) -> Option<Changed> {
    let (now, modes) = platform::display_modes()?;
    let mode = &modes[choose(&now, &modes, width, height)?];
    let settings = video_settings::keep(&platform::steam_accounts());
    let changed = platform::change_display(mode)?;
    Some(Changed { width: mode.width, height: mode.height, _mode: changed, _settings: settings })
}

pub fn would_change(width: i64, height: i64) -> bool {
    platform::display_modes().is_some_and(|(now, modes)| choose(&now, &modes, width, height).is_some())
}

/// The smallest mode that is large enough, if possible with the shape of the present one.
fn choose(now: &DisplayMode, modes: &[DisplayMode], width: i64, height: i64) -> Option<usize> {
    let fits = |m: &DisplayMode| m.width >= width && m.height >= height + BARS;
    if fits(now) {
        return None;
    }
    let shape = |m: &DisplayMode| m.width as f64 / m.height as f64;
    let rank = |m: &DisplayMode| {
        let other_shape = (shape(m) / shape(now) - 1.0).abs() > 0.01;
        (other_shape, m.width * m.height, m.refresh_rate != now.refresh_rate, -m.pixels)
    };
    (0..modes.len()).filter(|at| fits(&modes[*at])).min_by_key(|at| rank(&modes[*at]))
}

#[cfg(test)]
mod tests {
    use super::*;

    fn mode(width: i64, height: i64, scale: i64) -> DisplayMode {
        DisplayMode { width, height, pixels: width * scale * height * scale, refresh_rate: 60, id: 0 }
    }

    /// Of the MacBook that FragFX is developed on.
    fn macbook() -> Vec<DisplayMode> {
        let sizes =
            [(1920, 1200, 1), (1920, 1200, 2), (2560, 1656, 1), (1920, 1243, 2), (1710, 1107, 2), (2048, 1326, 1)];
        sizes.map(|(w, h, scale)| mode(w, h, scale)).into()
    }

    fn chosen(now: DisplayMode, modes: &[DisplayMode], width: i64, height: i64) -> Option<(i64, i64, i64)> {
        choose(&now, modes, width, height).map(|at| {
            let m = &modes[at];
            (m.width, m.height, m.pixels / (m.width * m.height))
        })
    }

    #[test]
    fn the_smallest_mode_that_is_large_enough() {
        let now = || mode(1710, 1107, 2);
        assert_eq!(chosen(now(), &macbook(), 1920, 1080), Some((1920, 1243, 4)));
        assert_eq!(chosen(now(), &macbook(), 2048, 1152), Some((2048, 1326, 1)));
        assert_eq!(chosen(now(), &macbook(), 2560, 1440), Some((2560, 1656, 1)));
        assert_eq!(chosen(now(), &macbook()[..3], 1920, 1080), Some((2560, 1656, 1)));
        assert_eq!(chosen(now(), &macbook()[..2], 1920, 1080), Some((1920, 1200, 4)));
    }

    #[test]
    fn nothing_changes_without_need_or_use() {
        assert_eq!(chosen(mode(1710, 1107, 2), &macbook(), 1280, 720), None);
        assert_eq!(chosen(mode(2560, 1440, 1), &macbook(), 1920, 1080), None);
        assert_eq!(chosen(mode(1710, 1107, 2), &macbook(), 3840, 2160), None);
    }

    #[test]
    fn the_refresh_rate_stays_if_possible() {
        let slow = DisplayMode { refresh_rate: 50, ..mode(1920, 1243, 2) };
        let modes = [slow, mode(1920, 1243, 2)];
        assert_eq!(choose(&mode(1710, 1107, 2), &modes, 1920, 1080), Some(1));
    }
}

//! Cleans up after a game that ended during a recording, and keeps the picture that it had recorded. The game notes
//! which files it creates (src/core/note.cpp) and locks this note as long as it runs.
use crate::setup;
use std::fs::{self, File};
use std::io::{ErrorKind, Read};
use std::path::{Path, PathBuf};
use std::process::Command;
use std::thread::sleep;
use std::time::Duration;

/// After a crash of the game, ffmpeg still completes its file.
const COMPLETING: Duration = Duration::from_secs(10);

/// Where the game puts its notes.
pub(crate) fn notes(settings: &Path) -> PathBuf {
    settings.join("recordings")
}

/// Returns what the user should know. Recordings that still run are left alone.
pub fn clean_up(settings: &Path) -> Vec<String> {
    clean_up_with(&notes(settings), &setup::find_ffmpeg(), COMPLETING)
}

fn clean_up_with(notes: &Path, ffmpeg: &Result<PathBuf, String>, patience: Duration) -> Vec<String> {
    let files = fs::read_dir(notes).into_iter().flatten().flatten();
    let notes = files.filter(|f| f.file_name().to_string_lossy().starts_with("recording-"));
    notes.filter_map(|note| end_recording(&note.path(), ffmpeg, patience)).collect()
}

#[derive(Default)]
struct Note {
    /// None: an unfinished recording is of no use.
    video: Option<PathBuf>,
    picture: PathBuf,
    muxed: PathBuf,
    others: Vec<PathBuf>,
}

impl Note {
    fn parse(text: &str) -> Note {
        let mut note = Note::default();
        for (kind, file) in text.lines().filter_map(|line| line.split_once(' ')) {
            match kind {
                "video" => note.video = Some(file.into()),
                "picture" => note.picture = file.into(),
                "muxed" => note.muxed = file.into(),
                _ => note.others.push(file.into()),
            }
        }
        note
    }
}

enum Picture {
    Saved(PathBuf),
    Lost,
    /// It is good, but cannot be saved now.
    Stays(String),
}

fn end_recording(path: &Path, ffmpeg: &Result<PathBuf, String>, patience: Duration) -> Option<String> {
    let mut file = File::options().read(true).write(true).open(path).ok()?;
    file.try_lock().ok()?;
    let mut text = String::new();
    file.read_to_string(&mut text).ok()?;
    let note = Note::parse(&text);

    let picture = note.video.as_ref().map(|video| (video, save(&note, video, ffmpeg, patience)));
    for file in note.others.iter().chain([&note.muxed]) {
        let _ = fs::remove_file(file);
    }
    let message = picture.as_ref().map(|(video, picture)| match picture {
        Picture::Saved(saved) => format!(
            "CS:GO ended during a recording. What it had recorded until then is in {}, without sound.",
            saved.display()
        ),
        Picture::Lost => format!("CS:GO ended during a recording, and {} is lost.", video.display()),
        Picture::Stays(why) => format!(
            "CS:GO ended during a recording. What it had recorded is still in {}, but FragFX cannot make a video of it: \
             {why}. It tries again the next time.",
            note.picture.display()
        ),
    });
    if !matches!(picture, Some((_, Picture::Stays(_)))) {
        let _ = fs::remove_file(&note.picture);
        let _ = file.set_len(0); // for a cleanup that has opened the note already and waits to lock it
        let _ = fs::remove_file(path);
    }
    // Closing is not enough: a program that was started meanwhile may hold the same lock for a moment.
    let _ = file.unlock();
    message
}

fn save(note: &Note, video: &Path, ffmpeg: &Result<PathBuf, String>, patience: Duration) -> Picture {
    match File::open(&note.picture) {
        Err(e) if e.kind() == ErrorKind::NotFound => return Picture::Lost,
        Err(e) => return Picture::Stays(e.to_string()),
        Ok(_) => {}
    }
    let ffmpeg = match ffmpeg {
        Ok(ffmpeg) => ffmpeg,
        Err(problem) => return Picture::Stays(problem.clone()),
    };
    // A picture is lost only if ffmpeg itself works.
    if let Err(problem) = run(Command::new(ffmpeg).arg("-version")) {
        return Picture::Stays(problem);
    }
    if !is_complete(&note.picture, ffmpeg, patience) {
        return Picture::Lost;
    }
    let format: &[&str] = match video.extension() {
        Some(end) if end.eq_ignore_ascii_case("mov") => &["-f", "mov"],
        _ => &["-movflags", "+faststart", "-f", "mp4"],
    };
    let copied = run(Command::new(ffmpeg)
        .args(["-loglevel", "error", "-nostdin", "-y", "-i"])
        .arg(&note.picture)
        .args(["-c", "copy"])
        .args(format)
        .arg(&note.muxed));
    let saved = free_name(video);
    match copied.and_then(|()| fs::rename(&note.muxed, &saved).map_err(|e| e.to_string())) {
        Ok(()) => Picture::Saved(saved),
        Err(problem) => Picture::Stays(problem),
    }
}

/// Waits as long as ffmpeg still writes.
fn is_complete(picture: &Path, ffmpeg: &Path, patience: Duration) -> bool {
    let unchanged = || {
        let changed = fs::metadata(picture).and_then(|m| m.modified()).ok();
        changed.and_then(|at| at.elapsed().ok()).unwrap_or(patience)
    };
    loop {
        let quiet = unchanged();
        let mut probe = Command::new(ffmpeg);
        probe.args(["-loglevel", "error", "-nostdin", "-i"]).arg(picture).args(["-frames:v", "1", "-f", "null", "-"]);
        // The list of frames at the end of the file is written in one go.
        if quiet >= Duration::from_secs(1) && run(&mut probe).is_ok() {
            return true;
        }
        if quiet >= patience {
            return false;
        }
        sleep(Duration::from_millis(250));
    }
}

fn run(command: &mut Command) -> Result<(), String> {
    let output = command.output().map_err(|e| format!("ffmpeg does not start: {e}"))?;
    if output.status.success() {
        return Ok(());
    }
    let text = String::from_utf8_lossy(&output.stderr);
    let last = text.lines().map(str::trim).rfind(|line| !line.is_empty());
    Err(last.map_or_else(|| format!("ffmpeg failed ({})", output.status), Into::into))
}

fn free_name(video: &Path) -> PathBuf {
    let name = video.file_stem().unwrap_or_default().to_string_lossy();
    let end = video.extension().unwrap_or_default().to_string_lossy();
    let named = |more: String| video.with_file_name(format!("{name} (recovered{more}).{end}"));
    let more = (2..).map(|n| named(format!(" {n}")));
    [named(String::new())].into_iter().chain(more).find(|file| !file.exists()).expect("there is always another number")
}

#[cfg(test)]
mod tests {
    use super::*;

    const NOTHING: &[String] = &[];

    struct Crash {
        folder: tempfile::TempDir,
    }

    impl Crash {
        /// `video`: the name of the recording. An empty one belongs to a job.
        fn new(video: &str) -> Crash {
            let crash = Crash { folder: tempfile::tempdir().unwrap() };
            fs::create_dir(crash.path("notes")).unwrap();
            let line = |kind: &str, name: &str| format!("{kind} {}\n", crash.path(name).display());
            let mut note = if video.is_empty() { String::new() } else { line("video", video) };
            note += &(line("picture", "a.part-video") + &line("muxed", "a.part"));
            for other in ["a.part-log", "a.part-sound", "afx_rec_1.WAV"] {
                note += &line("other", other);
                fs::write(crash.path(other), "x").unwrap();
            }
            fs::write(crash.path("notes/recording-1"), note).unwrap();
            fs::write(crash.path("mine.part"), "x").unwrap();
            crash
        }

        fn path(&self, name: &str) -> PathBuf {
            self.folder.path().join(name)
        }

        fn record(self, codec: &[&str]) -> Crash {
            let mut ffmpeg = Command::new(setup::find_ffmpeg().unwrap());
            ffmpeg.args(["-loglevel", "error", "-f", "lavfi", "-i", "testsrc=s=64x64:r=60:d=0.5"]);
            run(ffmpeg.args(codec).args(["-f", "mov"]).arg(self.path("a.part-video"))).unwrap();
            self
        }

        fn clean_up(&self, ffmpeg: &Result<PathBuf, String>) -> Vec<String> {
            clean_up_with(&self.path("notes"), ffmpeg, Duration::from_secs(2))
        }

        fn files(&self) -> Vec<String> {
            let names = |folder| fs::read_dir(folder).unwrap().map(|f| f.unwrap().file_name().into_string().unwrap());
            let mut names: Vec<_> = names(self.path(".")).chain(names(self.path("notes"))).collect();
            names.sort();
            names.retain(|name| name != "notes");
            names
        }
    }

    fn frames(video: &Path) -> String {
        let ffprobe = setup::find_ffmpeg().unwrap().with_file_name("ffprobe");
        let mut command = Command::new(ffprobe);
        command.args(["-v", "error", "-count_frames", "-show_entries", "stream=nb_read_frames", "-of", "csv=p=0"]);
        String::from_utf8(command.arg(video).output().unwrap().stdout).unwrap().trim().into()
    }

    #[test]
    fn the_picture_is_kept_as_a_video() {
        let h264 = ["-c:v", "libx264", "-pix_fmt", "yuv420p"].as_slice();
        for (name, saved, codec) in [
            ("a clip.mp4", "a clip (recovered).mp4", h264),
            ("edit.mov", "edit (recovered).mov", &["-c:v", "prores_ks"]),
        ] {
            let crash = Crash::new(name).record(codec);
            let told = crash.clean_up(&setup::find_ffmpeg());
            assert!(told.len() == 1 && told[0].contains(saved), "{told:?}");
            assert_eq!(crash.files(), [saved, "mine.part"]);
            assert_eq!(frames(&crash.path(saved)), "30");
            assert_eq!(crash.clean_up(&setup::find_ffmpeg()), NOTHING);
        }
    }

    #[test]
    fn a_recovered_video_replaces_nothing() {
        let crash = Crash::new("a.mp4").record(&["-c:v", "libx264"]);
        fs::write(crash.path("a (recovered).mp4"), "old").unwrap();
        assert!(crash.clean_up(&setup::find_ffmpeg())[0].contains("a (recovered 2).mp4"));
        assert_eq!(fs::read(crash.path("a (recovered).mp4")).unwrap(), b"old");
    }

    #[test]
    fn a_damaged_picture_is_lost() {
        let crash = Crash::new("a.mp4");
        fs::write(crash.path("a.part-video"), "no video").unwrap();
        let told = crash.clean_up(&setup::find_ffmpeg());
        assert!(told.len() == 1 && told[0].contains("a.mp4 is lost"), "{told:?}");
        assert_eq!(crash.files(), ["mine.part"]);
    }

    #[test]
    fn a_picture_that_cannot_be_saved_stays() {
        let crash = Crash::new("a.mp4").record(&["-c:v", "libx264"]);
        let broken = [Err("ffmpeg not found".to_string()), Ok("/usr/bin/false".into())];
        for ffmpeg in broken {
            let told = crash.clean_up(&ffmpeg);
            assert!(told.len() == 1 && told[0].contains("tries again"), "{told:?}");
            assert_eq!(crash.files(), ["a.part-video", "mine.part", "recording-1"]);
        }
        fs::create_dir(crash.path("a.part")).unwrap(); // ffmpeg cannot write there
        assert!(crash.clean_up(&setup::find_ffmpeg())[0].contains("tries again"));
        fs::remove_dir(crash.path("a.part")).unwrap();
        assert!(crash.clean_up(&setup::find_ffmpeg())[0].contains("a (recovered).mp4"));
        assert_eq!(crash.files(), ["a (recovered).mp4", "mine.part"]);
    }

    #[test]
    fn half_a_clip_of_a_job_is_removed_silently() {
        let crash = Crash::new("").record(&["-c:v", "libx264"]);
        assert_eq!(crash.clean_up(&setup::find_ffmpeg()), NOTHING);
        assert_eq!(crash.files(), ["mine.part"]);
    }

    #[test]
    fn a_running_recording_is_left_alone() {
        let crash = Crash::new("a.mp4");
        fs::write(crash.path("notes/new-recording-2"), "vid").unwrap();
        let before = crash.files();
        let game = File::open(crash.path("notes/recording-1")).unwrap();
        game.lock().unwrap();
        assert_eq!(crash.clean_up(&setup::find_ffmpeg()), NOTHING);
        assert_eq!(crash.files(), before);
    }
}

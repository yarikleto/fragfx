//! Cleans up after a game that ended during a recording, and keeps the picture that it had recorded. The game notes
//! which files it creates (src/core/note.cpp) and locks this note as long as it runs.
use crate::setup;
use std::fs::{self, File};
use std::io::{ErrorKind, Read, Seek, Write};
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

/// The usual video of a recording, or a layer.
struct Part {
    /// None: an unfinished recording is of no use.
    video: Option<PathBuf>,
    /// A file, or a folder with one for each frame.
    picture: PathBuf,
    muxed: PathBuf,
}

impl Part {
    /// Where the picture is. The game removes the first file when it has completed the second.
    fn kept(&self) -> &PathBuf {
        if self.picture.exists() || !self.muxed.exists() { &self.picture } else { &self.muxed }
    }
}

#[derive(Default)]
struct Note {
    parts: Vec<Part>,
    others: Vec<PathBuf>,
}

impl Note {
    fn parse(text: &str) -> Note {
        let mut note = Note::default();
        let mut video = None;
        for (kind, file) in text.lines().filter_map(|line| line.split_once(' ')) {
            match (kind, note.parts.last_mut()) {
                ("video", _) => video = Some(file.into()),
                ("picture", _) => {
                    note.parts.push(Part { video: video.take(), picture: file.into(), muxed: PathBuf::new() });
                }
                ("muxed", Some(part)) => part.muxed = file.into(),
                _ => note.others.push(file.into()),
            }
        }
        note
    }
}

enum Picture {
    Saved(PathBuf),
    /// The game had completed it, with its sound.
    Complete(PathBuf),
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

    let pictures = note.parts.iter().map(|part| part.video.as_ref().map(|video| save(part, video, ffmpeg, patience)));
    let pictures: Vec<_> = note.parts.iter().zip(pictures.collect::<Vec<_>>()).collect();
    let stays: Vec<&Part> = pictures
        .iter()
        .filter(|(_, picture)| matches!(picture, Some(Picture::Stays(_))))
        .map(|(part, _)| *part)
        .collect();
    for part in &note.parts {
        let kept = stays.iter().any(|kept| kept.picture == part.picture).then(|| part.kept());
        [&part.picture, &part.muxed].into_iter().filter(|file| Some(*file) != kept).for_each(|file| remove(file));
    }
    note.others.iter().for_each(|other| remove(other));
    let _ = file.set_len(0); // for a cleanup that has opened the note already and waits to lock it
    if stays.is_empty() {
        let _ = fs::remove_file(path);
    } else {
        let lines = stays.iter().map(|part| {
            let [video, picture, muxed] =
                [part.video.as_deref().unwrap_or(Path::new("")), &part.picture, &part.muxed].map(Path::display);
            format!("video {video}\npicture {picture}\nmuxed {muxed}\n")
        });
        let _ = file.rewind().and_then(|()| file.write_all(lines.collect::<String>().as_bytes()));
    }
    // Closing is not enough: a program that was started meanwhile may hold the same lock for a moment.
    let _ = file.unlock();
    tell(&pictures)
}

fn tell(pictures: &[(&Part, Option<Picture>)]) -> Option<String> {
    let (mut saved, mut complete, mut lost, mut stays) = (Vec::new(), Vec::new(), Vec::new(), Vec::new());
    let mut problem = None;
    for (part, picture) in pictures {
        match picture {
            None => {}
            Some(Picture::Saved(file)) => saved.push(file.display().to_string()),
            Some(Picture::Complete(file)) => complete.push(file.display().to_string()),
            Some(Picture::Lost) => lost.push(part.video.as_deref().unwrap_or(&part.picture).display().to_string()),
            Some(Picture::Stays(why)) => {
                stays.push(part.kept().display().to_string());
                problem.get_or_insert(why);
            }
        }
    }
    let mut told = Vec::new();
    if !saved.is_empty() {
        told.push(format!("What it had recorded until then is in {}, without sound.", saved.join(", ")));
    }
    if !complete.is_empty() {
        let is = if complete.len() == 1 { "is" } else { "are" };
        told.push(format!("{} {is} complete.", complete.join(", ")));
    }
    if !lost.is_empty() {
        let is = if lost.len() == 1 { "is" } else { "are" };
        told.push(format!("{} {is} lost.", lost.join(", ")));
    }
    if let Some(why) = problem {
        told.push(format!(
            "What it had recorded is still in {}, but FragFX cannot make a video of it: {why}. It tries again the next time.",
            stays.join(", ")
        ));
    }
    (!told.is_empty()).then(|| format!("CS:GO ended during a recording. {}", told.join(" ")))
}

/// Of a folder only the pictures, so that nothing else can be lost.
fn remove(path: &Path) {
    if !path.is_dir() {
        let _ = fs::remove_file(path);
        return;
    }
    for file in fs::read_dir(path).into_iter().flatten().flatten().map(|file| file.path()) {
        if file.extension().is_some_and(|end| end == "exr") {
            let _ = fs::remove_file(file);
        }
    }
    let _ = fs::remove_dir(path);
}

fn save_folder(folder: &Path, wanted: &Path) -> Picture {
    let changed = || fs::metadata(folder).and_then(|m| m.modified()).ok().and_then(|at| at.elapsed().ok());
    while changed().is_some_and(|ago| ago < Duration::from_secs(1)) {
        sleep(Duration::from_millis(250)); // ffmpeg still writes
    }
    if fs::read_dir(folder).is_ok_and(|mut files| files.next().is_none()) {
        return Picture::Lost;
    }
    let name = wanted.file_name().unwrap_or_default().to_string_lossy().into_owned();
    let saved = free_name(wanted, &name, "");
    match fs::rename(folder, &saved) {
        Ok(()) => Picture::Saved(saved),
        Err(e) => Picture::Stays(e.to_string()),
    }
}

fn save(part: &Part, video: &Path, ffmpeg: &Result<PathBuf, String>, patience: Duration) -> Picture {
    if part.picture.is_dir() {
        return save_folder(&part.picture, video);
    }
    let free = || {
        let [name, end] = [video.file_stem(), video.extension()].map(|part| part.unwrap_or_default().to_string_lossy());
        free_name(video, &name, &format!(".{end}"))
    };
    match File::open(&part.picture) {
        Err(e) if e.kind() == ErrorKind::NotFound && part.muxed.exists() => {
            let saved = free();
            return match fs::rename(&part.muxed, &saved) {
                Ok(()) => Picture::Complete(saved),
                Err(e) => Picture::Stays(e.to_string()),
            };
        }
        // A recording never begins with a file that exists, so this one is from it.
        Err(e) if e.kind() == ErrorKind::NotFound && video.exists() => return Picture::Complete(video.into()),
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
    if !is_complete(&part.picture, ffmpeg, patience) {
        return Picture::Lost;
    }
    let format: &[&str] = match video.extension() {
        Some(end) if end.eq_ignore_ascii_case("mov") => &["-f", "mov"],
        _ => &["-movflags", "+faststart", "-f", "mp4"],
    };
    let copied = run(Command::new(ffmpeg)
        .args(["-loglevel", "error", "-nostdin", "-y", "-i"])
        .arg(&part.picture)
        .args(["-c", "copy"])
        .args(format)
        .arg(&part.muxed));
    let saved = free();
    match copied.and_then(|()| fs::rename(&part.muxed, &saved).map_err(|e| e.to_string())) {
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

fn free_name(wanted: &Path, name: &str, end: &str) -> PathBuf {
    let named = |more: String| wanted.with_file_name(format!("{name} (recovered{more}){end}"));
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

    /// Adds a layer to the note.
    fn add_layer(crash: &Crash, video: Option<&str>, name: &str) {
        let note = crash.path("notes/recording-1");
        let line = |kind: &str, name: &str| format!("{kind} {}\n", crash.path(name).display());
        let video = video.map_or(String::new(), |video| line("video", video));
        let part = line("picture", &format!("{name}.part-video")) + &line("muxed", &format!("{name}.part"));
        fs::write(&note, fs::read_to_string(&note).unwrap() + &video + &part).unwrap();
    }

    fn add_pictures(crash: &Crash, folder: &str) {
        fs::create_dir(crash.path(folder)).unwrap();
        for picture in ["000001.exr", "000002.exr"] {
            fs::write(crash.path(folder).join(picture), "x").unwrap();
        }
    }

    #[test]
    fn layers_are_kept_beside_the_video() {
        let crash = Crash::new("a.mp4").record(&["-c:v", "libx264"]);
        fs::copy(crash.path("a.part-video"), crash.path("a hud.mov.part-video")).unwrap();
        add_layer(&crash, Some("a hud.mov"), "a hud.mov");
        add_pictures(&crash, "a v1.2.part-video");
        add_layer(&crash, Some("a v1.2"), "a v1.2");
        let told = crash.clean_up(&setup::find_ffmpeg());
        assert_eq!(told.len(), 1);
        for saved in ["a (recovered).mp4", "a hud (recovered).mov", "a v1.2 (recovered)"] {
            assert!(told[0].contains(saved), "{told:?}");
        }
        assert_eq!(crash.files(), ["a (recovered).mp4", "a hud (recovered).mov", "a v1.2 (recovered)", "mine.part"]);
        assert_eq!(frames(&crash.path("a hud (recovered).mov")), "30");
        assert_eq!(fs::read_dir(crash.path("a v1.2 (recovered)")).unwrap().count(), 2);
    }

    #[test]
    fn what_the_game_had_completed_is_kept_as_it_is() {
        let crash = Crash::new("a.mp4");
        fs::write(crash.path("a.part"), "with sound").unwrap();
        for (layer, file) in [("a hud.mov", "a hud.mov"), ("a far", "a far.part-video")] {
            add_layer(&crash, Some(layer), layer);
            if layer == "a far" {
                add_pictures(&crash, file)
            } else {
                fs::write(crash.path(file), "published").unwrap()
            }
        }
        add_pictures(&crash, "a near");
        add_layer(&crash, Some("a near"), "a near");
        let told = crash.clean_up(&Err("ffmpeg not found".to_string()));
        assert!(told[0].contains("a far (recovered), without sound") && !told[0].contains("lost"), "{told:?}");
        for complete in ["a (recovered).mp4", "a hud.mov", "a near are complete"] {
            assert!(told[0].contains(complete), "{told:?}");
        }
        assert_eq!(crash.files(), ["a (recovered).mp4", "a far (recovered)", "a hud.mov", "a near", "mine.part"]);
        assert_eq!(fs::read(crash.path("a (recovered).mp4")).unwrap(), b"with sound");
        assert_eq!(fs::read_dir(crash.path("a near")).unwrap().count(), 2);
    }

    #[test]
    fn only_what_could_not_be_saved_is_tried_again() {
        let crash = Crash::new("a.mp4").record(&["-c:v", "libx264"]);
        add_pictures(&crash, "a far.part-video");
        add_layer(&crash, Some("a far"), "a far");
        let told = crash.clean_up(&Err("ffmpeg not found".to_string()));
        assert!(told[0].contains("a far (recovered), without") && told[0].contains("tries again"), "{told:?}");
        let told = crash.clean_up(&setup::find_ffmpeg());
        assert!(told[0].contains("a (recovered).mp4") && !told[0].contains("far"), "{told:?}");
        assert_eq!(crash.files(), ["a (recovered).mp4", "a far (recovered)", "mine.part"]);
    }

    #[test]
    fn no_layer_of_half_a_clip_stays() {
        let crash = Crash::new("").record(&["-c:v", "libx264"]);
        add_pictures(&crash, "a far.part-video");
        add_layer(&crash, None, "a far");
        assert_eq!(crash.clean_up(&setup::find_ffmpeg()), NOTHING);
        assert_eq!(crash.files(), ["mine.part"]);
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
        fs::write(crash.path("a.part/mine"), "x").unwrap();
        assert!(crash.clean_up(&setup::find_ffmpeg())[0].contains("tries again"));
        fs::remove_file(crash.path("a.part/mine")).unwrap();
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

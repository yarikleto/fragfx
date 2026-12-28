use crate::demo::Demo;
use crate::job::{self, Clip, Job, Look, View};
use crate::layers::{self, Layer};
use crate::matches::{Kill, Match};
use crate::outputs::{self, Choices, Formats};
use crate::platform;
use crate::settings::ClipSettings;
use serde::Serialize;
use std::path::{Path, PathBuf};

const SHORTEST_GAP: f64 = 4.0;

#[derive(Serialize, Clone, PartialEq, Debug)]
#[serde(rename_all = "camelCase")]
pub struct Planned {
    pub name: String,
    pub start: i64,
    pub end: i64,
    pub kills: usize,
    pub seconds: f64,
    pub dead: Option<f64>,
    #[serde(skip)]
    account: u32,
}

pub fn plan(m: &Match, kills: &[usize], settings: &ClipSettings) -> Vec<Planned> {
    let ticks = |seconds: f64| (seconds * m.tickrate).round() as i64;
    let (before, after) = (ticks(settings.before.clamp(0.0, 60.0)), ticks(settings.after.clamp(0.0, 60.0)));
    let mut kills: Vec<_> = kills.iter().filter_map(|k| m.kills.get(*k)).collect();
    kills.sort_by_key(|k| (k.killer, k.tick));
    kills.dedup_by_key(|k| (k.killer, k.victim, k.tick));

    let mut parts: Vec<(&Kill, i64, i64, usize)> = Vec::new();
    for kill in kills {
        let round = &m.rounds[kill.round];
        let start = (kill.tick - before).max(round.start).max(job::earliest_start(m.tickrate));
        let end = (kill.tick + after).min(round.until).min(m.ticks);
        match parts.last_mut() {
            Some((last, _, last_end, count))
                if (last.killer, last.round) == (kill.killer, kill.round)
                    && start - *last_end < ticks(SHORTEST_GAP) =>
            {
                (*last, *last_end, *count) = (kill, end, *count + 1);
            }
            _ => parts.push((kill, start, end, 1)),
        }
    }
    parts.sort_by_key(|p| p.1);

    let slow = settings.slow as f64;
    let clips = parts.into_iter().filter(|p| p.1 < p.2).filter_map(|(kill, start, end, kills)| {
        let player = &m.players[kill.killer];
        let steam_id = player.steam_id.as_deref()?;
        let death = kill.killer_death.filter(|d| *d < end);
        Some(Planned {
            name: format!("r{:02}_{}_{kills}k", m.rounds[kill.round].number, in_file_name(&player.name, steam_id)),
            start,
            end,
            kills,
            seconds: (end - start) as f64 / m.tickrate * slow,
            dead: death.map(|d| (end - d.max(start)) as f64 / m.tickrate * slow),
            account: job::account(steam_id)?,
        })
    });
    clips.collect()
}

fn in_file_name(name: &str, otherwise: &str) -> String {
    let allowed = |c: &char| !c.is_control() && !r#"/\:*?"<>|"#.contains(*c);
    let name: String = name.chars().filter(allowed).take(40).collect();
    let name = name.trim_matches([' ', '.']);
    if name.is_empty() { otherwise.into() } else { name.into() }
}

fn free(name: &str, files: impl Fn(&str) -> Files, taken: impl Fn(&PathBuf) -> bool) -> Result<PathBuf, String> {
    let names = (1..).map(|n| if n == 1 { name.to_string() } else { format!("{name} {n}") });
    let mut all = names.map(|name| files(&name));
    let free = all.find(|files| !files.as_ref().is_ok_and(|files| files.iter().any(&taken)));
    Ok(free.expect("there is always another number")?.swap_remove(0))
}

fn files_for(folder: &Path, name: &str, formats: &Formats, layers: &[Layer], sound: &str) -> Files {
    let files = formats.files(layers, sound, &folder.join(name))?;
    Ok(files.into_iter().map(|one| one.file).collect())
}

type Files = Result<Vec<PathBuf>, String>;

fn folder(demo: &Demo, settings: &ClipSettings) -> PathBuf {
    let name = demo.path.file_stem().unwrap_or_default().to_string_lossy();
    settings.folder().join(in_file_name(&name, "demo"))
}

fn in_a_sentence(problem: String) -> String {
    let mut letters = problem.chars();
    let first = letters.next().map(|first| first.to_uppercase().collect::<String>()).unwrap_or_default();
    format!("{first}{}.", letters.as_str())
}

impl ClipSettings {
    pub fn folder(&self) -> PathBuf {
        self.folder.clone().unwrap_or_else(|| platform::videos_dir().join("FragFX"))
    }

    pub fn quality(&self) -> Option<i64> {
        self.formats().has(outputs::H264).then_some(self.crf)
    }

    pub fn formats(&self) -> Formats {
        Formats { names: self.preset.clone(), own: self.outputs.own.clone() }
    }

    pub fn check_outputs(&self) -> Result<(), String> {
        let Choices { own, blur, sound } = &self.outputs;
        outputs::checked(own).map_err(in_a_sentence)?;
        self.formats().check(&self.layers).map_err(in_a_sentence)?;
        job::sound(sound)?;
        blur.map_or(Ok(()), |blur| blur.check(self.fps * self.slow)).map_err(in_a_sentence)
    }

    pub fn look(&self, view: &View) -> Result<Look, String> {
        let mut look = Look { hud: job::hud(&self.hud)?, mute: self.sounds()?, ..Look::default() };
        look.game_settings = job::game_settings(&self.game_settings)?;
        layers::check(&self.layers).map_err(|e| format!("Layers, {e}."))?;
        self.check_outputs()?;
        look.layers = self.layers.clone();
        self.choose_kills(&mut look, view);
        Ok(look)
    }

    pub fn update(&self, before: &ClipSettings, look: &mut Look, view: &View) -> Result<(), String> {
        if (self.own_kills, self.keep_kills) != (before.own_kills, before.keep_kills) {
            self.choose_kills(look, view);
        }
        if self.mute != before.mute {
            look.mute = self.sounds()?;
        }
        if self.game_settings != before.game_settings {
            look.game_settings = job::game_settings(&self.game_settings)?;
        }
        Ok(())
    }

    fn choose_kills(&self, look: &mut Look, view: &View) {
        if let View::Player(account) = view {
            let feed = look.hud != "none";
            look.kills_of = (feed && self.own_kills).then_some(*account);
            look.keep_kills = feed && self.keep_kills;
        }
    }

    fn sounds(&self) -> Result<Vec<&'static str>, String> {
        job::sounds(&self.mute.iter().map(String::as_str).collect::<Vec<_>>())
    }
}

pub struct Part {
    pub start: i64,
    pub end: i64,
    pub view: View,
    pub look: Look,
}

pub fn view_of(player: &str) -> Option<View> {
    job::account(player).map(View::Player)
}

fn name_of_part(m: &Match, tick: i64, view: &View) -> String {
    let round = m.rounds.iter().rfind(|r| r.start <= tick).or(m.rounds.first()).map_or(0, |r| r.number);
    let what = match view {
        View::Path(_) => "camera".to_string(),
        View::Player(account) => {
            let id = job::steam_id(*account);
            let player = m.players.iter().find(|p| p.steam_id.as_ref() == Some(&id));
            in_file_name(player.map_or("", |p| &p.name), &id)
        }
    };
    format!("r{round:02}_{what}")
}

pub fn recording(
    m: &Match,
    demo: &Demo,
    tick: i64,
    view: &View,
    layers: &[Layer],
    settings: &ClipSettings,
    known: &[PathBuf],
) -> Result<PathBuf, String> {
    let folder = made_folder(demo, settings)?;
    let files = |name: &str| files_for(&folder, name, &settings.formats(), layers, &settings.outputs.sound);
    free(&name_of_part(m, tick, view), files, |file| file.exists() || known.contains(file)).map_err(in_a_sentence)
}

fn made_folder(demo: &Demo, settings: &ClipSettings) -> Result<PathBuf, String> {
    let folder = folder(demo, settings);
    std::fs::create_dir_all(&folder).map_err(|e| format!("cannot use the folder {}: {e}", folder.display()))?;
    Ok(folder)
}

#[derive(Clone)]
pub struct Made {
    pub job: Job,
    pub file: PathBuf,
}

impl Made {
    pub fn new(demo: &Demo, settings: &ClipSettings) -> Result<Made, String> {
        let folder = made_folder(demo, settings)?;
        let name = folder.file_name().unwrap_or_default().to_string_lossy().into_owned();
        let job = Job {
            demo: demo.clone(),
            width: settings.width,
            height: settings.height,
            fps: settings.fps,
            formats: settings.formats(),
            crf: settings.quality(),
            encoder_speed: None,
            clips: Vec::new(),
        };
        let file = free(&name, |name| Ok(vec![folder.join(format!("{name}.json"))]), |file| file.exists())?;
        Ok(Made { job, file })
    }

    pub fn fits(&self, demo: &Demo, settings: &ClipSettings) -> bool {
        let job = &self.job;
        job.demo.path == demo.path
            && self.file.parent() == Some(&folder(demo, settings))
            && (job.width, job.height, job.fps) == (settings.width, settings.height, settings.fps)
            && job.formats.is_like(&settings.formats())
            && job.crf == settings.quality()
    }

    pub fn add(&mut self, clips: &[Planned], settings: &ClipSettings) -> Result<(), String> {
        for c in clips {
            let view = View::Player(c.account);
            let clip = Clip {
                number: 0,
                start: c.start,
                end: c.end,
                look: settings.look(&view)?,
                view,
                slow: settings.slow,
                blur: settings.outputs.blur,
                sound: job::sound(&settings.outputs.sound)?,
                output: PathBuf::from(&c.name),
            };
            self.take(clip)?;
        }
        Ok(())
    }

    pub fn add_part(&mut self, m: &Match, part: Part, settings: &ClipSettings) -> Result<(), String> {
        let start = part.start.max(job::earliest_start(m.tickrate));
        let end = part.end.min(m.ticks);
        if start >= end {
            return Err("The start of the clip must be before its end.".into());
        }
        self.take(Clip {
            number: 0,
            start,
            end,
            output: name_of_part(m, start, &part.view).into(),
            view: part.view,
            look: part.look,
            slow: settings.slow,
            blur: settings.outputs.blur,
            sound: job::sound(&settings.outputs.sound)?,
        })
    }

    pub fn take(&mut self, mut clip: Clip) -> Result<(), String> {
        let folder = self.file.parent().unwrap_or(Path::new("/"));
        let name = clip.output.file_name().unwrap_or_default().to_string_lossy().into_owned();
        let name = outputs::without_ending(&name);
        let known: Vec<_> = self.job.files().iter().map(|file| job::same_file(file)).collect();
        let taken = |file: &PathBuf| file.exists() || known.contains(&job::same_file(file));
        let files = |name: &str| files_for(folder, name, &self.job.formats, &clip.look.layers, clip.sound);
        clip.output = free(name, files, taken).map_err(in_a_sentence)?;
        clip.number = self.job.clips.iter().map(|c| c.number).max().unwrap_or(0) + 1;
        self.job.clips.push(clip);
        Ok(())
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    use crate::campath::{CameraPath, CameraView, Point, Smooth, Way};
    use crate::matches::{Player, Round, Side};

    const RATE: i64 = 128;

    fn sample(kills: &[(usize, i64, Option<i64>)]) -> Match {
        let player = |name: &str, id: Option<&str>| Player {
            name: name.into(),
            steam_id: id.map(Into::into),
            team: Some(Side::T),
            kills: 0,
        };
        let round = |number, start: i64| Round {
            number,
            start: start * RATE,
            end: (start + 90) * RATE,
            until: (start + 100) * RATE,
            winner: None,
            score: [0, 0],
        };
        let kill = |&(killer, second, death): &(usize, i64, Option<i64>)| Kill {
            round: usize::from(second >= 110),
            tick: second * RATE,
            killer,
            victim: 9,
            killer_side: None,
            victim_side: None,
            weapon: "AWP".into(),
            headshot: false,
            killer_death: death.map(|d| d * RATE),
        };
        Match {
            map: "de_dust2".into(),
            ticks: 205 * RATE,
            tickrate: RATE as f64,
            complete: true,
            players: vec![
                player("kolt", Some("76561198000000001")),
                player("w/ \"Том.\" ?", Some("76561198000000002")),
                player("BOT Kyle", None),
                player("///", Some("76561198000000003")),
            ],
            rounds: vec![round(1, 10), round(2, 110)],
            kills: kills.iter().map(kill).collect(),
            moments: Vec::new(),
        }
    }

    fn settings(before: f64, after: f64) -> ClipSettings {
        ClipSettings { before, after, slow: 1, ..ClipSettings::default() }
    }

    fn times(m: &Match, settings: &ClipSettings) -> Vec<(i64, i64, usize)> {
        let all: Vec<_> = (0..m.kills.len()).collect();
        plan(m, &all, settings).iter().map(|c| (c.start / RATE, c.end / RATE, c.kills)).collect()
    }

    #[test]
    fn kills_close_together_share_a_clip() {
        let m = sample(&[(0, 50, None), (0, 58, None), (0, 67, None)]);
        assert_eq!(times(&m, &settings(3.0, 2.0)), [(47, 60, 2), (64, 69, 1)]);
    }

    #[test]
    fn each_player_and_each_round_has_its_own_clips() {
        let m = sample(&[(0, 108, None), (1, 108, None), (0, 112, None)]);
        assert_eq!(times(&m, &settings(3.0, 2.0)), [(105, 110, 1), (105, 110, 1), (110, 114, 1)]);
        assert_eq!(plan(&m, &[2, 2, 77], &settings(3.0, 2.0)).len(), 1);
    }

    #[test]
    fn clips_stay_inside_the_demo() {
        assert_eq!(
            times(&sample(&[(0, 11, None), (0, 204, None)]), &settings(10.0, 10.0)),
            [(10, 21, 1), (194, 205, 1)]
        );
        let mut m = sample(&[(0, 5, None), (0, 1, None)]);
        m.rounds[0].start = 0;
        let clips = plan(&m, &[0], &settings(10.0, 1.0));
        assert_eq!(clips[0].start, job::earliest_start(128.0));
        assert_eq!(plan(&m, &[1], &settings(10.0, 1.0)), []);
    }

    #[test]
    fn names_say_what_is_in_the_clip() {
        let m = sample(&[(0, 50, None), (0, 51, None), (1, 60, None), (2, 70, None), (3, 80, None)]);
        let clips = plan(&m, &[0, 1, 2, 3, 4], &settings(1.0, 1.0));
        let names: Vec<_> = clips.iter().map(|c| c.name.as_str()).collect();
        assert_eq!(names, ["r01_kolt_2k", "r01_w Том_1k", "r01_76561198000000003_1k"]);
    }

    #[test]
    fn it_is_said_when_the_player_dies() {
        let m = sample(&[(0, 50, Some(51)), (0, 80, Some(90))]);
        let clips = plan(&m, &[0, 1], &ClipSettings { slow: 5, ..settings(3.0, 2.0) });
        assert_eq!(clips.iter().map(|c| (c.seconds, c.dead)).collect::<Vec<_>>(), [(25.0, Some(5.0)), (25.0, None)]);
    }

    #[test]
    fn made_lists_are_normal_job_files() {
        let folder = tempfile::tempdir().unwrap();
        let demo = crate::job::tests::demo(folder.path(), "my demo.dem", 205 * RATE as i32);
        let m = sample(&[(0, 50, None), (0, 150, None)]);
        let chosen = ClipSettings { folder: Some(folder.path().join("new/videos")), ..settings(3.0, 2.0) };
        let mut made = Made::new(&demo, &chosen).unwrap();
        assert_eq!(made.file, folder.path().join("new/videos/my demo/my demo.json"));

        made.add(&plan(&m, &[0], &chosen), &chosen).unwrap();
        std::fs::write(made.file.with_file_name("r02_kolt_1k.mov"), "video").unwrap();
        made.add(&plan(&m, &[0, 1], &chosen), &ClipSettings { slow: 5, hud: "none".into(), ..chosen.clone() }).unwrap();
        made.job.save(&made.file).unwrap();
        let job = Job::load(&made.file).unwrap().check_outputs().unwrap();
        let name = |c: &Clip| c.output.file_name().unwrap().to_string_lossy().into_owned();
        let clips: Vec<_> =
            job.clips.iter().map(|c| (c.number, name(c), c.start / RATE, c.end / RATE, c.look.hud, c.slow)).collect();
        assert_eq!(
            clips,
            [
                (1, "r01_kolt_1k.mov".into(), 47, 52, "killfeed", 1),
                (2, "r01_kolt_1k 2.mov".into(), 47, 52, "none", 5),
                (3, "r02_kolt_1k 2.mov".into(), 147, 152, "none", 5),
            ]
        );
        assert!(matches!(job.clips[0].view, View::Player(39734273)));
        assert_eq!((&*job.formats.names, job.fps, job.width, job.height), ("prores", 60, 1920, 1080));
        assert_eq!(job.demo.path, demo.path);

        assert_eq!((job.clips[0].look.kills_of, job.clips[0].look.keep_kills), (Some(39734273), true));
        assert_eq!((job.clips[1].look.kills_of, job.clips[1].look.keep_kills), (None, false));

        assert!(made.fits(&demo, &chosen));
        assert!(!made.fits(&demo, &ClipSettings { fps: 30, ..chosen.clone() }));
        let smaller = ClipSettings { preset: "h264".into(), ..chosen.clone() };
        let mut other = Made::new(&demo, &smaller).unwrap();
        assert_eq!((made.job.crf, other.job.crf), (None, Some(16)));
        assert!(!other.fits(&demo, &ClipSettings { crf: 23, ..smaller }));
        assert_eq!(other.file, made.file.with_file_name("my demo 2.json"));
        job.clips.iter().for_each(|c| other.take(c.clone()).unwrap());
        assert_eq!(name(&other.job.clips[1]), "r01_kolt_1k 2.mp4");
        other.job.save(&other.file).unwrap();

        other.job.fps = 5;
        assert!(other.job.save(&other.file).unwrap_err().contains("fps must be"));
        assert_eq!(Job::load(&other.file).unwrap().fps, 60);
        assert_eq!(std::fs::read_dir(other.file.parent().unwrap()).unwrap().count(), 3);
    }

    #[test]
    fn a_change_leaves_the_other_choices_of_a_clip() {
        let before = ClipSettings::default();
        let player = View::Player(7);
        let mut look = Look { kills_of: Some(9), ..before.look(&player).unwrap() };
        let quiet = ClipSettings { mute: vec!["music".into(), "radio".into()], ..before.clone() };
        quiet.update(&before, &mut look, &player).unwrap();
        assert_eq!((look.kills_of, look.keep_kills, &look.mute[..]), (Some(9), true, &["radio", "music"][..]));
        let everybody = ClipSettings { own_kills: false, ..quiet.clone() };
        everybody.update(&quiet, &mut look, &player).unwrap();
        assert_eq!((look.kills_of, look.keep_kills, look.mute.len()), (None, true, 2));

        let mut camera = before.look(&View::Path(CameraPath::default())).unwrap();
        assert_eq!((camera.kills_of, camera.keep_kills), (None, false));
        let wrong = ClipSettings { game_settings: "r_drawviewmodel 0\nfov".into(), ..before.clone() };
        assert!(wrong.update(&before, &mut camera, &player).unwrap_err().contains("line 2"));
    }

    #[test]
    fn a_part_keeps_its_camera_path_exactly() {
        let folder = tempfile::tempdir().unwrap();
        let demo = crate::job::tests::demo(folder.path(), "my demo.dem", 205 * RATE as i32);
        let m = sample(&[]);
        let chosen = ClipSettings { folder: Some(folder.path().into()), slow: 2, ..ClipSettings::default() };
        let point = |tick, x| Point {
            tick,
            view: CameraView { position: [x, 1.0 / 3.0, -1e-7], angles: [0.1, 359.99999999999994, -12.0], fov: 45.3 },
            selected: false,
        };
        let points = CameraPath {
            points: vec![point(6000.1 + 0.2, 0.1 + 0.2), point(7000.0, 1234.5678901234567)],
            smooth: Smooth { angles: Way::Line, ..Smooth::default() },
            hold: false,
            offset: -0.3,
        };
        let part = |view| Part { start: 0, end: 7000, view, look: Look { hud: "none", ..Look::default() } };

        let mut made = Made::new(&demo, &chosen).unwrap();
        made.add_part(&m, part(View::Path(points.clone())), &chosen).unwrap();
        made.add_part(&m, part(View::Player(39734273)), &chosen).unwrap();
        assert!(made.add_part(&m, Part { start: 7000, ..part(View::Player(1)) }, &chosen).is_err());
        made.job.save(&made.file).unwrap();
        let job = Job::load(&made.file).unwrap();
        assert!(matches!(&job.clips[0].view, View::Path(read) if *read == points));
        assert_eq!(
            (job.clips[0].start, job.clips[0].look.hud, job.clips[0].slow),
            (job::earliest_start(128.0), "none", 2)
        );
        let names: Vec<_> = job.clips.iter().map(|c| c.output.file_name().unwrap().to_str().unwrap()).collect();
        assert_eq!(names, ["r01_camera.mov", "r01_kolt.mov"]);

        let path = View::Path(points);
        let video = recording(&m, &demo, 115 * RATE, &path, &[], &chosen, &[]).unwrap();
        assert_eq!(video, folder.path().join("my demo/r02_camera.mov"));
        std::fs::write(&video, "").unwrap();
        let waiting = [folder.path().join("my demo/r02_camera 2.mov")];
        let next = |clips| recording(&m, &demo, 115 * RATE, &path, &[], &chosen, clips).unwrap();
        assert!(next(&[]).ends_with("r02_camera 2.mov") && next(&waiting).ends_with("r02_camera 3.mov"));

        let hud = Layer { kind: "hud".into(), settings: Vec::new(), rules: Vec::new() };
        std::fs::write(folder.path().join("my demo/r02_camera 2 hud.mov"), "").unwrap();
        let next = recording(&m, &demo, 115 * RATE, &path, std::slice::from_ref(&hud), &chosen, &[]).unwrap();
        assert!(next.ends_with("r02_camera 3.mov"));
        let with_hud = || Part { look: Look { layers: vec![hud.clone()], ..Look::default() }, ..part(path.clone()) };
        std::fs::write(folder.path().join("my demo/r01_camera 2 hud.mov"), "").unwrap();
        made.add_part(&m, with_hud(), &chosen).unwrap();
        made.add_part(&m, with_hud(), &chosen).unwrap();
        let names: Vec<_> = made.job.clips.iter().map(|c| c.output.file_name().unwrap().to_str().unwrap()).collect();
        assert_eq!(names[2..], ["r01_camera 3.mov", "r01_camera 4.mov"]);
    }
}

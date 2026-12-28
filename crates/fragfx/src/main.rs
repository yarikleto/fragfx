use clap::{ArgAction, Parser, Subcommand};
use fragfx_core::game;
use fragfx_core::job::Job;
use fragfx_core::render::{self, ClipReport, Event, Status};
use fragfx_core::settings::Settings;
use fragfx_core::setup::{self, Setup};
use std::ffi::OsString;
use std::io::Write as _;
use std::path::{Path, PathBuf};
use std::process::ExitCode;
use std::time::Duration;

macro_rules! say {
    ($($text:tt)*) => {{ let _ = writeln!(std::io::stdout(), $($text)*); }};
}
macro_rules! warn {
    ($($text:tt)*) => {{ let _ = writeln!(std::io::stderr(), $($text)*); }};
}

#[derive(Parser)]
#[command(name = "fragfx", version = fragfx_core::VERSION, about = "Makes movies from CS:GO demos.")]
struct Cli {
    #[command(subcommand)]
    command: Action,
}

#[derive(Subcommand)]
enum Action {
    #[command(about = "Start CS:GO with FragFX, always with -insecure", disable_help_flag = true)]
    Launch {
        #[arg(
            help = "Options for the game, for example: -windowed -w 1920 -h 1080",
            trailing_var_arg = true,
            allow_hyphen_values = true,
            value_name = "GAME OPTIONS"
        )]
        options: Vec<OsString>,
    },
    #[command(about = "Render the clips of a job file")]
    Render {
        #[arg(help = "Job file (JSON)")]
        job: PathBuf,
        #[arg(help = "Only check the job file", long, action = ArgAction::SetTrue)]
        check: bool,
        #[arg(help = "Result file [default: <JOB>.result.json]", long, value_name = "FILE")]
        result: Option<PathBuf>,
        #[arg(
            help = "Seconds without progress before giving up",
            long,
            value_name = "SECONDS",
            default_value = "120",
            value_parser = seconds
        )]
        timeout: Duration,
        #[arg(
            help = "Never change the resolution of the display, even if the video is larger",
            long,
            action = ArgAction::SetTrue
        )]
        keep_display: bool,
    },
    #[command(about = "Check that everything FragFX needs is there")]
    Doctor,
}

fn seconds(text: &str) -> Result<Duration, String> {
    let seconds: f64 = text.parse().map_err(|_| "not a number".to_string())?;
    if seconds < 1.0 {
        return Err("must be at least 1".into());
    }
    Duration::try_from_secs_f64(seconds).map_err(|e| e.to_string())
}

fn main() -> ExitCode {
    let setup = Setup::find(&Settings::load());
    match Cli::parse().command {
        Action::Launch { options } => {
            warn!("{}", setup.launch(&options, |text| warn!("{text}")));
            ExitCode::FAILURE
        }
        Action::Render { job, check, result, timeout, keep_display } => {
            render(&setup, &job, check, result, timeout, keep_display)
        }
        Action::Doctor => doctor(&setup),
    }
}

fn doctor(setup: &Setup) -> ExitCode {
    let mut code = ExitCode::SUCCESS;
    for check in setup.checks() {
        let (mark, text) = match check.result {
            Ok(found) => ("ok", found),
            Err(problem) => {
                code = ExitCode::FAILURE;
                ("PROBLEM", problem)
            }
        };
        say!("{mark:<9}{:<16}{text}", check.name);
    }
    code
}

fn beside(job: &Path, end: &str) -> PathBuf {
    let mut path = job.as_os_str().to_owned();
    path.push(end);
    path.into()
}

fn render(
    setup: &Setup,
    file: &Path,
    check: bool,
    result: Option<PathBuf>,
    timeout: Duration,
    keep_display: bool,
) -> ExitCode {
    let job = match Job::load(file).and_then(Job::check_outputs) {
        Ok(job) => job,
        Err(problem) => {
            warn!("Invalid job: {problem}");
            return ExitCode::from(2);
        }
    };
    let checked: Result<Vec<_>, _> = job.clips.iter().map(|clip| job.check_effects(clip)).collect();
    let left_out = match checked {
        Ok(problems) => problems.concat(),
        Err(problem) => {
            warn!("Invalid job: {problem}");
            return ExitCode::from(2);
        }
    };
    let demo = &job.demo;
    say!("{}, {} ticks, {:.0} per second, {} clip(s)", demo.map, demo.ticks, demo.tickrate, job.clips.len());
    for problem in left_out {
        warn!("{problem}");
    }
    let result = result.unwrap_or_else(|| beside(file, ".result.json"));
    let folder = result.parent().filter(|f| !f.as_os_str().is_empty()).unwrap_or(Path::new("."));
    if !fragfx_core::can_write(folder) {
        warn!("Cannot write the result to {}; choose another file with --result", result.display());
        return ExitCode::from(2);
    }
    if check {
        return ExitCode::SUCCESS;
    }
    if let Err(problem) = setup::find_ffmpeg() {
        warn!("Cannot render: {problem}");
        return ExitCode::FAILURE;
    }
    if game::runs() {
        warn!("Cannot render: CS:GO is already running; close it first.");
        return ExitCode::FAILURE;
    }

    let game_log = beside(file, ".game.log");
    let options =
        render::Options { timeout, game_log: &game_log, cancelled: fragfx_core::interruption(), keep_display };
    let report = render::render(setup, &job, &options, &mut |event| match event {
        Event::Progress { .. } => {}
        Event::Clip { number, error: None } => say!("clip {number}: finished"),
        Event::Clip { number, error: Some(_) } => say!("clip {number}: failed"),
        Event::Interrupted { text } => say!("{text}"),
        Event::Display { width, height } => {
            say!("the display shows {width} x {height} points until the job is done, so that the game fits")
        }
        Event::Problem { text, again: true } => say!("{text}; trying the unfinished clips again"),
        Event::Problem { text, again: false } => say!("{text}"),
    });
    let report = match report {
        Ok(report) => report,
        Err(e) => {
            warn!("Cannot render: {e}");
            return ExitCode::FAILURE;
        }
    };
    for clip in &report.clips {
        say!("clip {}: {}", clip.clip, describe(clip));
    }
    let json = serde_json::to_string_pretty(&report).expect("a report is always valid JSON");
    if let Err(e) = std::fs::write(&result, json + "\n") {
        warn!("Cannot write {}: {e}", result.display());
        return ExitCode::FAILURE;
    }
    if report.status == Status::Finished { ExitCode::SUCCESS } else { ExitCode::FAILURE }
}

fn describe(clip: &ClipReport) -> String {
    let mut text = match &clip.video {
        Some(video) => format!("{} ({:?} s)", clip.output.display(), video.duration),
        None => clip.error.clone().unwrap_or_default(),
    };
    match clip.files.len().saturating_sub(1) {
        0 => {}
        1 => text += " and 1 more file",
        more => text += &format!(" and {more} more files"),
    }
    if let Some(warning) = &clip.warning {
        text += &format!(" [warning: {warning}]");
    }
    text
}

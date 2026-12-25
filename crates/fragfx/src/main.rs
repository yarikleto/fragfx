//! The `fragfx` command. Everything it does is in fragfx-core; this file only reads options and prints results.
use clap::{ArgAction, Parser, Subcommand};
use fragfx_core::job::Job;
use fragfx_core::render::{self, ClipReport, Event, Status};
use fragfx_core::setup::{self, Setup};
use std::ffi::OsString;
use std::path::{Path, PathBuf};
use std::process::ExitCode;
use std::sync::atomic::{AtomicBool, Ordering};
use std::time::Duration;

#[derive(Parser)]
#[command(name = "fragfx", version = fragfx_core::VERSION, about = "Makes movies from CS:GO demos.")]
struct Cli {
    #[command(subcommand)]
    command: Action,
}

#[derive(Subcommand)]
enum Action {
    /// Start CS:GO with FragFX, always with -insecure
    #[command(disable_help_flag = true)] // -h is the game's option for the height
    Launch {
        /// Options for the game, for example: -windowed -w 1920 -h 1080
        #[arg(trailing_var_arg = true, allow_hyphen_values = true, value_name = "GAME OPTIONS")]
        options: Vec<OsString>,
    },
    /// Render the clips of a job file
    Render {
        /// Job file (JSON)
        job: PathBuf,
        /// Only check the job file
        #[arg(long, action = ArgAction::SetTrue)]
        check: bool,
        /// Result file [default: <JOB>.result.json]
        #[arg(long, value_name = "FILE")]
        result: Option<PathBuf>,
        /// Seconds without progress before giving up
        #[arg(long, value_name = "SECONDS", default_value = "120", value_parser = seconds)]
        timeout: Duration,
    },
    /// Check that everything FragFX needs is there
    Doctor,
}

fn seconds(text: &str) -> Result<Duration, String> {
    let seconds = text.parse().map_err(|_| "not a number".to_string())?;
    Duration::try_from_secs_f64(seconds).map_err(|e| e.to_string())
}

fn main() -> ExitCode {
    let setup = Setup::from_env();
    match Cli::parse().command {
        Action::Launch { options } => {
            eprintln!("{}", setup.launch(&options));
            ExitCode::FAILURE
        }
        Action::Render { job, check, result, timeout } => render(&setup, &job, check, result, timeout),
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
        println!("{mark:<9}{:<16}{text}", check.name);
    }
    code
}

/// The job file's path with something added to its name.
fn beside(job: &Path, end: &str) -> PathBuf {
    let mut path = job.as_os_str().to_owned();
    path.push(end);
    path.into()
}

fn render(setup: &Setup, file: &Path, check: bool, result: Option<PathBuf>, timeout: Duration) -> ExitCode {
    let job = match Job::load(file).and_then(|job| setup::find_ffmpeg().map(|_| job)) {
        Ok(job) => job,
        Err(problem) => {
            eprintln!("Invalid job: {problem}");
            return ExitCode::from(2);
        }
    };
    let demo = &job.demo;
    println!("{}, {} ticks, {:.0} per second, {} clip(s)", demo.map, demo.ticks, demo.tickrate, job.clips.len());
    if check {
        return ExitCode::SUCCESS;
    }

    static CANCELLED: AtomicBool = AtomicBool::new(false);
    if let Err(e) = ctrlc::set_handler(|| CANCELLED.store(true, Ordering::Relaxed)) {
        eprintln!("Stopping with Ctrl+C will not close the game: {e}");
    }
    let game_log = beside(file, ".game.log");
    let options = render::Options { timeout, game_log: &game_log, cancelled: &CANCELLED };
    let report = render::render(setup, &job, &options, &mut |event| match event {
        Event::Clip { number, status: Status::Finished } => println!("clip {number}: finished"),
        Event::Clip { number, status: Status::Failed } => println!("clip {number}: failed"),
        Event::Problem { text, again: true } => println!("{text}; trying the unfinished clips again"),
        Event::Problem { text, again: false } => println!("{text}"),
    });
    let report = match report {
        Ok(report) => report,
        Err(e) => {
            eprintln!("Cannot render: {e}");
            return ExitCode::FAILURE;
        }
    };
    for clip in &report.clips {
        println!("clip {}: {}", clip.clip, describe(clip));
    }
    let result = result.unwrap_or_else(|| beside(file, ".result.json"));
    let json = serde_json::to_string_pretty(&report).expect("a report is always valid JSON");
    if let Err(e) = std::fs::write(&result, json + "\n") {
        eprintln!("Cannot write {}: {e}", result.display());
        return ExitCode::FAILURE;
    }
    if report.status == Status::Finished { ExitCode::SUCCESS } else { ExitCode::FAILURE }
}

fn describe(clip: &ClipReport) -> String {
    let mut text = match &clip.video {
        Some(video) => format!("{} ({:?} s)", clip.output.display(), video.duration),
        None => clip.error.clone().unwrap_or_default(),
    };
    if let Some(warning) = &clip.warning {
        text += &format!(" [warning: {warning}]");
    }
    text
}
